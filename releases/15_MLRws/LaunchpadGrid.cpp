/**
 * LaunchpadGrid.cpp — Novation Launchpad backend for MLRws.
 *
 * USB side: usb_midi_host (rppicomidi, MIT) as a TinyUSB application driver.
 * Device side: Launchpad Mini MK3, X and Pro MK3 in Programmer mode, and the
 * Launchpad MK2 in its Session layout.  Message formats follow Novation's
 * Programmer's Reference Manuals.
 *
 * The Mini MK3 and X expose two MIDI ports; port 2 (cable 1) is the standard
 * MIDI port that accepts Programmer-mode SysEx.  If only one cable is reported
 * we fall back to cable 0.  The Pro MK3 has three, and MIDI comes first.
 */

#include "LaunchpadGrid.h"

#include "tusb.h"
#include "host/usbh.h"
#include "usb_midi_host.h"

#include "pico/stdlib.h"
#include "hardware/sync.h"

/* Core 1 only (USB host callbacks and LED sending), so these run from flash to
 * save RAM. Never use it on anything core 0 calls, such as poll(): core 0 must
 * not touch flash while core 1 is erasing or writing it. */
#define LP_CORE1_FLASH __in_flash("launchpad") __attribute__((noinline))

namespace {

constexpr uint8_t kEventQueueMask = 31;

/* 16 semantic colours, encoded in the high nibble of frame_ with the
 * brightness in the low nibble. Values are 0..127, as required by the
 * Launchpad's RGB SysEx message. */
constexpr uint8_t kPalette[16][3] = {
	{ 127, 127, 127 },  /* White */
	{  45,  45,  52 },  /* Grey */
	{  18,  28,  55 },  /* Inactive */
	{ 127,  12,  10 },  /* Red */
	{ 127,  55,   0 },  /* Orange */
	{ 127, 100,   0 },  /* Amber */
	{   0, 115,  35 },  /* Green */
	{   0, 110,  85 },  /* Teal */
	{   0,  95, 127 },  /* Cyan */
	{  15,  40, 127 },  /* Blue */
	{  55,  25, 127 },  /* Indigo */
	{  90,  30, 127 },  /* Violet */
	{ 127,  15,  85 },  /* Magenta */
	{ 127,  55,  80 },  /* Pink */
	{  85, 127,  10 },  /* Lime */
	{ 127, 127, 127 },  /* Spare */
};

inline uint8_t encode_led(GridColor color, uint8_t level)
{
	return (uint8_t)(((uint8_t)color << 4) | (level & 0x0F));
}

inline uint8_t color_rgb(GridColor color, uint8_t channel, uint8_t level)
{
	uint8_t c = (uint8_t)color;
	if (c >= 16) c = 0;
	if (level == 0) return 0;
	return (uint8_t)(((uint16_t)kPalette[c][channel] * (uint16_t)level) / 15u);
}

} // namespace

struct LaunchpadModel {
	uint16_t pid;           /* first of 16: the user can set a device ID of 1-16 */
	uint8_t  sysex_id;      /* model byte in F0 00 20 29 02 xx */
	uint8_t  cable;         /* port that carries pads and LEDs */
	bool     follow_cable;  /* two-port models: use the port the pads arrive on */
	bool     mk2;           /* older LED message, layout command and top-row CCs */
	bool     brightness;    /* documents the global brightness message */
};

/* Any other Novation product (keyboards, older Launchpads) is ignored. */
static constexpr LaunchpadModel kModels[] = {
	{ 0x0113, 0x0D, 1, true,  false, true  },  /* Mini MK3 */
	{ 0x0103, 0x0C, 1, true,  false, true  },  /* X */
	{ 0x0123, 0x0E, 0, false, false, false },  /* Pro MK3: port 2 is its DIN socket */
	{ 0x0069, 0x18, 0, false, true,  false },  /* MK2 */
};

static const LaunchpadModel * LP_CORE1_FLASH find_model(uint16_t vid, uint16_t pid)
{
	if (vid != 0x1235) return nullptr;
	for (const LaunchpadModel &m : kModels)
		if (pid >= m.pid && pid < m.pid + 16u) return &m;
	return nullptr;
}

/* The USB host callbacks are C symbols; there is one Launchpad at a time. */
static LaunchpadGrid *g_launchpad = nullptr;

void LaunchpadGrid::init()
{
	g_launchpad = this;
	initialized_ = true;

	/* Must be called before tusb_init().  Small buffers: an LED frame is at
	 * most 32 RGB entries (168 bytes), and a Mini MK3 has two cables. */
	tuh_midih_define_limits(64, 256, 2);

	reset_state();
}

void LaunchpadGrid::reset_state()
{
	ev_w_ = 0;
	ev_r_ = 0;
	key_down_this_sample_ = false;
	key_up_this_sample_ = false;
	last_event_x_ = 0;
	last_event_y_ = 0;
	any_key_held_count_ = 0;
	memset(held_row_mask_, 0, sizeof(held_row_mask_));
	memset(held_col_mask_, 0, sizeof(held_col_mask_));
	memset(frame_, 0, sizeof(frame_));
	memset(side_frame_, 0, sizeof(side_frame_));
	side_down_this_sample_ = false;
	side_up_this_sample_ = false;
	side_last_x_ = 0;
	side_held_mask_ = 0;
	memset(sent_, 0xFF, sizeof(sent_));
	frame_dirty_ = false;
	ready_ = false;
	dev_addr_ = 0;
	tx_cable_ = 0;
	tx_cables_ = 1;
	cable_confirmed_ = false;
	reset_pending_ = false;
	config_pending_ = false;
}

void LP_CORE1_FLASH LaunchpadGrid::on_mount(uint8_t dev_addr, uint16_t pid, uint16_t tx_cables)
{
	if (dev_addr_ != 0) return;  /* one Launchpad at a time */
	model_ = find_model(0x1235, pid);
	if (!model_) return;

	dev_addr_ = dev_addr;
	tx_cables_ = (tx_cables > 0) ? (uint8_t)tx_cables : 1;
	tx_cable_ = (model_->cable < tx_cables_) ? model_->cable : 0;
	cable_confirmed_ = false;
	reset_pending_ = true;
	ready_ = false;
	config_pending_ = true;
	memset(sent_, 0xFF, sizeof(sent_));
	__dmb();
}

void LP_CORE1_FLASH LaunchpadGrid::on_unmount(uint8_t dev_addr)
{
	if (dev_addr_ != dev_addr) return;

	/* Release every held pad so MLR cannot leave a CV gate stuck on.
	 * The masks are cleared on core 0 in poll(), after these events. */
	for (uint8_t y = 0; y < ROWS; y++) {
		for (uint8_t x = 0; x < COLS; x++) {
			if ((held_row_mask_[y] >> x) & 1u)
				push_event(x, y, 0);
		}
	}
	reset_pending_ = true;

	ready_ = false;
	config_pending_ = false;
	dev_addr_ = 0;
	tx_cable_ = 0;
	tx_cables_ = 1;
	cable_confirmed_ = false;
	memset(sent_, 0xFF, sizeof(sent_));
	__dmb();
}

void LaunchpadGrid::push_event(uint8_t x, uint8_t y, uint8_t z)
{
	uint8_t w = ev_w_;
	uint8_t next = (uint8_t)((w + 1u) & kEventQueueMask);
	if (next == ev_r_) return;  /* queue full: drop the newest */
	events_[w].x = x;
	events_[w].y = y;
	events_[w].z = z;
	__dmb();
	ev_w_ = next;
}

void LP_CORE1_FLASH LaunchpadGrid::handle_note(uint8_t note, bool down)
{
	uint8_t row = (uint8_t)(note / 10u);
	uint8_t col = (uint8_t)(note % 10u);
	if (row < 1 || row > 8 || col < 1) return;
	if (col == 9) {
		/* On a MK2 the right-hand column sends notes instead of CCs. */
		if (model_->mk2) push_event((uint8_t)(row - 1u), 8, down ? 1u : 0u);
		return;
	}

	/* MLR's origin is the top-left; the Launchpad's is bottom-left. */
	push_event((uint8_t)(col - 1u), (uint8_t)(8u - row), down ? 1u : 0u);
}

void LP_CORE1_FLASH LaunchpadGrid::handle_cc(uint8_t cc, bool down)
{
	/* Top row of round buttons, left to right.  Mirror MLR row 0. */
	uint8_t top = model_->mk2 ? 104 : 91;
	if (cc >= top && cc < top + 8) {
		push_event((uint8_t)(cc - top), 0, down ? 1u : 0u);
		return;
	}

	/* Right-hand column: 19,29,...,89 bottom to top. Independent control. */
	if (cc >= 19 && cc <= 89 && (cc % 10u) == 9u) {
		push_event((uint8_t)(cc / 10u - 1u), 8, down ? 1u : 0u);
	}
}

void LP_CORE1_FLASH LaunchpadGrid::on_rx()
{
	if (dev_addr_ == 0) return;

	uint8_t packet[4];
	while (tuh_midi_packet_read(dev_addr_, packet)) {
		uint8_t cable = (uint8_t)(packet[0] >> 4);
		uint8_t cin = (uint8_t)(packet[0] & 0x0Fu);
		uint8_t status = (uint8_t)(packet[1] & 0xF0u);
		uint8_t d1 = (uint8_t)(packet[2] & 0x7Fu);
		uint8_t d2 = (uint8_t)(packet[3] & 0x7Fu);

		/* A Pro MK3 forwards its DIN input on another cable: not pads. */
		if (!model_->follow_cable && cable != tx_cable_) continue;

		/* Follow the cable the Launchpad actually talks on.  The first
		 * real key/CC message tells us which of the two ports is live;
		 * ignore SysEx acknowledgements for this. */
		if ((status == 0x90 || status == 0x80 || status == 0xB0) &&
		    !cable_confirmed_ && cable < tx_cables_) {
			tx_cable_ = cable;
			cable_confirmed_ = true;
		}

		if (status == 0x90) {
			handle_note(d1, d2 != 0);
		} else if (status == 0x80) {
			handle_note(d1, false);
		} else if (status == 0xB0) {
			handle_cc(d1, d2 != 0);
		} else {
			/* Ignore aftertouch, pitch bend, SysEx replies, etc. */
			(void)cin;
		}
	}
}

bool LP_CORE1_FLASH LaunchpadGrid::send_sysex_cable(uint8_t cable, const uint8_t *data, uint16_t len)
{
	if (dev_addr_ == 0) return false;

	/* Do not start a message that will not fit: a partial SysEx would
	 * leave the stream state and the Launchpad out of sync. */
	uint16_t need = (uint16_t)(4u * ((len + 2u) / 3u) + 8u);
	if (tuh_midi_get_tx_free(dev_addr_) < need) return false;

	uint32_t n = tuh_midi_stream_write(dev_addr_, cable, data, len);
	tuh_midi_stream_flush(dev_addr_);
	return n == len;
}

bool LP_CORE1_FLASH LaunchpadGrid::send_sysex(const uint8_t *data, uint16_t len)
{
	return send_sysex_cable(tx_cable_, data, len);
}

bool LP_CORE1_FLASH LaunchpadGrid::send_config()
{
	/* Programmer mode: F0 00 20 29 02 <model> 0E 01 F7.
	 * MK2: Session layout, F0 00 20 29 02 18 22 00 F7. */
	const uint8_t mode[] = {
		0xF0, 0x00, 0x20, 0x29, 0x02, model_->sysex_id,
		(uint8_t)(model_->mk2 ? 0x22 : 0x0E), (uint8_t)(model_->mk2 ? 0x00 : 0x01), 0xF7
	};
	/* Global LED brightness, 0..127. */
	const uint8_t brightness[] = {
		0xF0, 0x00, 0x20, 0x29, 0x02, model_->sysex_id, 0x08, 0x7F, 0xF7
	};

	/* The Mini MK3 and X expose a DAW port and a standard MIDI port.  Send the
	 * mode switch on both, so it does not matter which one enumerated
	 * first; the first incoming key then confirms the port for the LEDs. */
	uint8_t first = model_->follow_cable ? 0 : tx_cable_;
	uint8_t last = (model_->follow_cable && tx_cables_ > 1) ? 1 : first;
	for (uint8_t c = first; c <= last; c++) {
		if (!send_sysex_cable(c, mode, sizeof(mode))) return false;
		if (model_->brightness &&
		    !send_sysex_cable(c, brightness, sizeof(brightness))) return false;
	}

	memset(sent_, 0xFF, sizeof(sent_));
	frame_dirty_ = true;
	return true;
}

bool LP_CORE1_FLASH LaunchpadGrid::send_frame_chunk()
{
	if (dev_addr_ == 0 || !ready_) return false;

	uint8_t ids[32];
	uint8_t levels[32];
	uint8_t count = 0;
	bool more = false;

	auto add = [&](uint8_t id, uint8_t level) {
		if (sent_[id] == level) return;
		if (count >= 32) {
			more = true;
			return;
		}
		ids[count] = id;
		levels[count] = level;
		count++;
	};

	/* 8x8 pads.  Launchpad note id = (row + 1) * 10 + (col + 1), with
	 * row 0 at the bottom.  MLR's y = 0 is the top row. */
	for (uint8_t y = 0; y < ROWS; y++) {
		for (uint8_t x = 0; x < COLS; x++) {
			uint8_t id = (uint8_t)(((8u - y) * 10u) + x + 1u);
			add(id, frame_[y * COLS + x]);
		}
	}

	/* Top row mirrors MLR row 0 (page/pattern/ALT). */
	for (uint8_t x = 0; x < COLS; x++)
		add((uint8_t)(91u + x), frame_[0 * COLS + x]);

	/* Right column: independent master fader. */
	for (uint8_t x = 0; x < COLS; x++)
		add((uint8_t)((x + 1u) * 10u + 9u), side_frame_[x]);

	/* Logo: lit while the Launchpad is ready. */
	if (!model_->mk2) add(99, 3);

	if (count == 0) return !more;

	uint8_t buf[7 + 32 * 5 + 1];
	uint16_t n = 0;
	buf[n++] = 0xF0;
	buf[n++] = 0x00;
	buf[n++] = 0x20;
	buf[n++] = 0x29;
	buf[n++] = 0x02;
	buf[n++] = model_->sysex_id;
	buf[n++] = model_->mk2 ? 0x0B : 0x03;  /* light LEDs */

	for (uint8_t i = 0; i < count; i++) {
		uint8_t value = levels[i];
		GridColor color = (GridColor)(value >> 4);
		uint8_t lvl = (uint8_t)(value & 0x0F);
		uint8_t id = ids[i];
		uint8_t shift = 0;
		if (model_->mk2) {
			if (id >= 91) id = (uint8_t)(id + 13u);  /* top row is 104..111 */
			shift = 1;                               /* RGB is 0..63 */
		} else {
			buf[n++] = 0x03;   /* static RGB */
		}
		buf[n++] = id;
		buf[n++] = (uint8_t)(color_rgb(color, 0, lvl) >> shift);
		buf[n++] = (uint8_t)(color_rgb(color, 1, lvl) >> shift);
		buf[n++] = (uint8_t)(color_rgb(color, 2, lvl) >> shift);
	}
	buf[n++] = 0xF7;

	if (!send_sysex(buf, n)) return false;

	for (uint8_t i = 0; i < count; i++)
		sent_[ids[i]] = levels[i];

	return !more;
}

void LP_CORE1_FLASH LaunchpadGrid::task()
{
	if (!initialized_) return;

	if (dev_addr_ != 0 && config_pending_) {
		if (!send_config()) return;
		config_pending_ = false;
		ready_ = true;
		__dmb();
	}

	if (ready_ && frame_dirty_) {
		if (send_frame_chunk())
			frame_dirty_ = false;
	}
}

void LaunchpadGrid::poll(uint8_t max_events)
{
	key_down_this_sample_ = false;
	key_up_this_sample_ = false;
	side_down_this_sample_ = false;
	side_up_this_sample_ = false;

	uint8_t processed = 0;
	while ((max_events == 0 || processed < max_events) && ev_r_ != ev_w_) {
		uint8_t r = ev_r_;
		Event ev = events_[r];
		__dmb();
		ev_r_ = (uint8_t)((r + 1u) & kEventQueueMask);
		processed++;

		if (ev.x >= COLS) continue;
		if (ev.y == 8) {
			side_last_x_ = ev.x;
			if (ev.z) {
				side_down_this_sample_ = true;
				side_held_mask_ |= (uint16_t)(1u << ev.x);
			} else {
				side_up_this_sample_ = true;
				side_held_mask_ &= (uint16_t)~(1u << ev.x);
			}
			continue;
		}
		if (ev.y >= ROWS) continue;
		last_event_x_ = ev.x;
		last_event_y_ = ev.y;

		if (ev.z) {
			key_down_this_sample_ = true;
			any_key_held_count_++;
			held_row_mask_[ev.y] |= (uint16_t)(1u << ev.x);
			held_col_mask_[ev.x] |= (uint16_t)(1u << ev.y);
		} else {
			key_up_this_sample_ = true;
			if (any_key_held_count_ > 0) any_key_held_count_--;
			held_row_mask_[ev.y] &= (uint16_t)~(1u << ev.x);
			held_col_mask_[ev.x] &= (uint16_t)~(1u << ev.y);
		}
	}

	if (reset_pending_) {
		memset(held_row_mask_, 0, sizeof(held_row_mask_));
		memset(held_col_mask_, 0, sizeof(held_col_mask_));
		any_key_held_count_ = 0;
		side_held_mask_ = 0;
		reset_pending_ = false;
	}
}

bool LaunchpadGrid::held(uint8_t x, uint8_t y) const
{
	if (x >= COLS || y >= ROWS) return false;
	return (held_row_mask_[y] >> x) & 1u;
}

uint16_t LaunchpadGrid::heldRowMask(uint8_t y) const
{
	if (y >= ROWS) return 0;
	return held_row_mask_[y];
}

uint16_t LaunchpadGrid::heldColMask(uint8_t x) const
{
	if (x >= COLS) return 0;
	return held_col_mask_[x];
}

bool LaunchpadGrid::sideHeld(uint8_t x) const
{
	if (x >= COLS) return false;
	return (side_held_mask_ >> x) & 1u;
}

void LaunchpadGrid::led(uint8_t x, uint8_t y, uint8_t level)
{
	if (x >= COLS || y >= ROWS) return;
	if (level > 15) level = 15;
	frame_[y * COLS + x] = level;
	frame_dirty_ = true;
}

void LaunchpadGrid::ledToggle(uint8_t x, uint8_t y)
{
	if (x >= COLS || y >= ROWS) return;
	led(x, y, (frame_[y * COLS + x] & 0x0F) ? 0 : 15);
}

void LaunchpadGrid::all(uint8_t level)
{
	if (level > 15) level = 15;
	memset(frame_, level, sizeof(frame_));
	frame_dirty_ = true;
}

void LaunchpadGrid::fill(uint8_t x0, uint8_t y0, uint8_t x1, uint8_t y1, uint8_t level)
{
	if (level > 15) level = 15;
	for (uint8_t y = y0; y <= y1 && y < ROWS; y++)
		for (uint8_t x = x0; x <= x1 && x < COLS; x++)
			frame_[y * COLS + x] = level;
	frame_dirty_ = true;
}

void LaunchpadGrid::row(uint8_t y, uint8_t level)
{
	if (y >= ROWS) return;
	fill(0, y, COLS - 1, y, level);
}

void LaunchpadGrid::col(uint8_t x, uint8_t level)
{
	if (x >= COLS) return;
	fill(x, 0, x, ROWS - 1, level);
}

void LaunchpadGrid::intensity(uint8_t level)
{
	if (!model_ || !model_->brightness) return;
	if (level > 15) level = 15;
	uint8_t v = (uint8_t)(((uint16_t)level * 127u + 7u) / 15u);
	uint8_t msg[] = {0xF0, 0x00, 0x20, 0x29, 0x02, model_->sysex_id, 0x08, v, 0xF7};
	send_sysex(msg, sizeof(msg));
}

void LaunchpadGrid::showHeld(uint8_t level)
{
	if (level > 15) level = 15;
	for (uint8_t y = 0; y < ROWS; y++) {
		uint16_t m = held_row_mask_[y];
		while (m) {
			uint8_t x = (uint8_t)__builtin_ctz(m);
			frame_[y * COLS + x] = level;
			m &= (uint16_t)(m - 1u);
		}
	}
	frame_dirty_ = true;
}

uint8_t LaunchpadGrid::ledGet(uint8_t x, uint8_t y) const
{
	if (x >= COLS || y >= ROWS) return 0;
	return (uint8_t)(frame_[y * COLS + x] & 0x0F);
}

void LaunchpadGrid::frameLed(int x, int y, uint8_t level)
{
	frameLedUnchecked(x, y, level);
}

void LaunchpadGrid::frameLedUnchecked(int x, int y, uint8_t level)
{
	if (x < 0 || y < 0 || x >= COLS || y >= ROWS) return;
	if (level > 15) level = 15;
	frame_[y * COLS + x] = (uint8_t)(level & 0x0F);
}

void LaunchpadGrid::frameLedColor(int x, int y, GridColor color, uint8_t level)
{
	frameLedColorUnchecked(x, y, color, level);
}

void LaunchpadGrid::frameLedColorUnchecked(int x, int y, GridColor color, uint8_t level)
{
	if (x < 0 || y < 0 || x >= COLS || y >= ROWS) return;
	if (level > 15) level = 15;
	frame_[y * COLS + x] = encode_led(color, level);
}

void LaunchpadGrid::sideClear()
{
	memset(side_frame_, 0, sizeof(side_frame_));
	frame_dirty_ = true;
}

void LaunchpadGrid::sideLedColor(uint8_t x, GridColor color, uint8_t level)
{
	if (x >= COLS) return;
	if (level > 15) level = 15;
	side_frame_[x] = encode_led(color, level);
	frame_dirty_ = true;
}

/* ------------------------------------------------------------------ */
/* TinyUSB / usb_midi_host callbacks                                  */
/* ------------------------------------------------------------------ */

extern "C" {

void LP_CORE1_FLASH tuh_midi_mount_cb(uint8_t dev_addr, uint8_t in_ep, uint8_t out_ep,
                       uint8_t num_cables_rx, uint16_t num_cables_tx)
{
	(void)in_ep;
	(void)out_ep;
	(void)num_cables_rx;

	if (!g_launchpad) return;

	uint16_t vid = 0, pid = 0;
	if (!tuh_vid_pid_get(dev_addr, &vid, &pid)) return;
	if (!find_model(vid, pid)) return;

	g_launchpad->on_mount(dev_addr, pid, num_cables_tx);
}

/* Asked by the MIDI host driver before it claims a device. */
bool LP_CORE1_FLASH usb_midi_host_accept_device(uint16_t vid, uint16_t pid)
{
	return find_model(vid, pid) != nullptr;
}

void LP_CORE1_FLASH tuh_midi_umount_cb(uint8_t dev_addr, uint8_t instance)
{
	(void)instance;
	if (g_launchpad) g_launchpad->on_unmount(dev_addr);
}

void LP_CORE1_FLASH tuh_midi_rx_cb(uint8_t dev_addr, uint32_t num_packets)
{
	(void)dev_addr;
	(void)num_packets;
	if (g_launchpad) g_launchpad->on_rx();
}

void tuh_midi_tx_cb(uint8_t dev_addr)
{
	(void)dev_addr;
}

} // extern "C"
