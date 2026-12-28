/**
 * LaunchpadGrid.h — Novation Launchpad backend for MLRws.
 *
 * Supports the Launchpad Mini MK3, X, Pro MK3 and MK2 (see kModels).
 *
 * Presents the Launchpad's 8x8 grid as an 8x8 monome-style grid:
 *   - pads 11..88, bottom-left to top-right
 *   - the top row of round buttons mirrors virtual row 0 (page/pattern controls)
 *   - the right column mirrors virtual row 7 (master volume)
 *   - the logo LED lights while the Launchpad is ready
 *
 * The Launchpad is put into Programmer mode (Session layout on a MK2), so every pad is a note, every
 * button is a CC and every LED is ours.  LED frames are RGB SysEx and only
 * changed LEDs are sent.
 */

#ifndef LAUNCHPAD_GRID_H
#define LAUNCHPAD_GRID_H

#include <stdint.h>
#include <string.h>

#include "GridColor.h"

struct LaunchpadModel;

class LaunchpadGrid
{
public:
	static constexpr uint8_t COLS = 8;
	static constexpr uint8_t ROWS = 8;

	LaunchpadGrid() { reset_state(); }

	void init();
	void task();

	/* ---- lifecycle ---- */
	bool ready() const { return ready_ && dev_addr_ != 0; }
	bool connected() const { return dev_addr_ != 0; }
	uint8_t cols() const { return ready() ? COLS : 0; }
	uint8_t rows() const { return ready() ? ROWS : 0; }
	bool supportsLevels() const { return true; }

	/* ---- host callbacks (core 1) ---- */
	void on_mount(uint8_t dev_addr, uint16_t pid, uint16_t tx_cables);
	void on_unmount(uint8_t dev_addr);
	void on_rx();

	/* ---- events (drained on core 0) ---- */
	void poll(uint8_t max_events = 0);
	bool keyDown() const { return key_down_this_sample_; }
	bool keyUp() const { return key_up_this_sample_; }
	uint8_t lastX() const { return last_event_x_; }
	uint8_t lastY() const { return last_event_y_; }
	bool held(uint8_t x, uint8_t y) const;
	uint16_t heldRowMask(uint8_t y) const;
	uint16_t heldColMask(uint8_t x) const;

	/* ---- independent right-hand column buttons ---- */
	bool sideKeyDown() const { return side_down_this_sample_; }
	bool sideKeyUp() const { return side_up_this_sample_; }
	uint8_t sideLastX() const { return side_last_x_; }
	bool sideHeld(uint8_t x) const;

	/* ---- LEDs ---- */
	void led(uint8_t x, uint8_t y, uint8_t level);
	void ledOn(uint8_t x, uint8_t y) { led(x, y, 15); }
	void ledOff(uint8_t x, uint8_t y) { led(x, y, 0); }
	void ledToggle(uint8_t x, uint8_t y);
	void ledSet(uint8_t x, uint8_t y, bool on) { led(x, y, on ? 15 : 0); }
	void all(uint8_t level);
	void clear() { all(0); }
	void fill(uint8_t x0, uint8_t y0, uint8_t x1, uint8_t y1, uint8_t level);
	void row(uint8_t y, uint8_t level);
	void col(uint8_t x, uint8_t level);
	void intensity(uint8_t level);
	void showHeld(uint8_t level = 15);
	uint8_t ledGet(uint8_t x, uint8_t y) const;

	/* ---- batched frame writes ---- */
	void frameClear() { memset(frame_, 0, sizeof(frame_)); }
	void frameLed(int x, int y, uint8_t level);
	void frameLedUnchecked(int x, int y, uint8_t level);
	void frameLedColor(int x, int y, GridColor color, uint8_t level);
	void frameLedColorUnchecked(int x, int y, GridColor color, uint8_t level);
	void submitFrame() { frame_dirty_ = true; }
	uint8_t *ledBuffer() { return frame_; }
	void markDirty() { frame_dirty_ = true; }

	/* Right-hand column LEDs (independent of row 7). */
	void sideClear();
	void sideLedColor(uint8_t x, GridColor color, uint8_t level);

private:
	struct Event {
		uint8_t x, y, z;
	};

	void reset_state();
	void push_event(uint8_t x, uint8_t y, uint8_t z);
	void handle_note(uint8_t note, bool down);
	void handle_cc(uint8_t cc, bool down);
	bool send_sysex_cable(uint8_t cable, const uint8_t *data, uint16_t len);
	bool send_sysex(const uint8_t *data, uint16_t len);
	bool send_config();
	bool send_frame_chunk();

	volatile uint8_t ev_w_ = 0;
	volatile uint8_t ev_r_ = 0;
	Event events_[32] = {};

	bool key_down_this_sample_ = false;
	bool key_up_this_sample_ = false;
	uint8_t last_event_x_ = 0;
	uint8_t last_event_y_ = 0;
	uint8_t any_key_held_count_ = 0;
	uint16_t held_row_mask_[ROWS] = {};
	uint16_t held_col_mask_[COLS] = {};

	/* Right-column buttons report separately from virtual row 7. */
	bool side_down_this_sample_ = false;
	bool side_up_this_sample_ = false;
	uint8_t side_last_x_ = 0;
	uint16_t side_held_mask_ = 0;

	uint8_t frame_[COLS * ROWS] = {};  /* high nibble GridColor, low nibble level */
	uint8_t side_frame_[ROWS] = {};    /* same encoding, right-hand column */
	uint8_t sent_[100];             /* indexed by Launchpad LED id; 0xFF = unknown */
	bool frame_dirty_ = false;

	volatile bool ready_ = false;
	volatile uint8_t dev_addr_ = 0;
	const LaunchpadModel *model_ = nullptr;
	uint8_t tx_cable_ = 0;
	uint8_t tx_cables_ = 1;
	bool cable_confirmed_ = false;
	volatile bool reset_pending_ = false;
	bool config_pending_ = false;
	bool initialized_ = false;
};

#endif /* LAUNCHPAD_GRID_H */
