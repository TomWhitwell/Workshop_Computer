/**
 * Grid.h — one grid interface for MLRws.
 *
 * Wraps the existing monome driver and the new Launchpad Mini MK3 backend
 * behind the small API main.cpp already uses.  The monome driver is the
 * default and every monome grid, 8x8 included, keeps its usual REC and CUT
 * pages.  isLaunchpad() selects the separate Launchpad UI.
 */

#ifndef MLR_GRID_H
#define MLR_GRID_H

#include "MonomeGrid.h"
#include "LaunchpadGrid.h"
#include "GridColor.h"

class Grid
{
public:
	/* ---- lifecycle ---- */
	void init_host()
	{
		mono_.begin_host();
		lp_.init();
		lp_enabled_ = true;
	}

	void init_device(uint8_t cdc_itf = 0) { mono_.begin_device(cdc_itf); }
	void connect_device(int cdc_idx) { mono_.connect_device(cdc_idx); }
	void feed_device(const uint8_t *data, size_t len) { mono_.feed_device(data, len); }

	/** Pump USB.  Host mode also pumps TinyUSB through the monome driver. */
	void task()
	{
		mono_.task();
		if (lp_enabled_) lp_.task();
	}

	/** True only when a Launchpad (USB MIDI) is the active controller. An 8x8
	 *  monome grid is never reported as a Launchpad. */
	bool isLaunchpad() const { return active() == Active::Launchpad; }

	bool ready() const { return mono_.ready() || (lp_enabled_ && lp_.ready()); }
	bool connected() const { return mono_.connected() || (lp_enabled_ && lp_.connected()); }

	uint8_t cols() const
	{
		switch (active()) {
		case Active::Monome:    return mono_.cols();
		case Active::Launchpad: return lp_.cols();
		default:                return 0;
		}
	}

	uint8_t rows() const
	{
		switch (active()) {
		case Active::Monome:    return mono_.rows();
		case Active::Launchpad: return lp_.rows();
		default:                return 0;
		}
	}

	bool supportsLevels() const
	{
		switch (active()) {
		case Active::Monome:    return mono_.supportsLevels();
		case Active::Launchpad: return lp_.supportsLevels();
		default:                return false;
		}
	}

	monome_ws_protocol_t protocol() const
	{
		return active() == Active::Monome ? mono_.protocol() : MONOME_WS_PROTOCOL_UNKNOWN;
	}

	/* ---- events ---- */
	void poll(uint8_t max_events = 0)
	{
		mono_.poll(max_events);
		if (lp_enabled_) lp_.poll(max_events);
	}

	bool keyDown() const
	{
		switch (active()) {
		case Active::Monome:    return mono_.keyDown();
		case Active::Launchpad: return lp_.keyDown();
		default:                return false;
		}
	}

	bool keyUp() const
	{
		switch (active()) {
		case Active::Monome:    return mono_.keyUp();
		case Active::Launchpad: return lp_.keyUp();
		default:                return false;
		}
	}

	uint8_t lastX() const
	{
		switch (active()) {
		case Active::Monome:    return mono_.lastX();
		case Active::Launchpad: return lp_.lastX();
		default:                return 0;
		}
	}

	uint8_t lastY() const
	{
		switch (active()) {
		case Active::Monome:    return mono_.lastY();
		case Active::Launchpad: return lp_.lastY();
		default:                return 0;
		}
	}

	bool held(uint8_t x, uint8_t y) const
	{
		switch (active()) {
		case Active::Monome:    return mono_.held(x, y);
		case Active::Launchpad: return lp_.held(x, y);
		default:                return false;
		}
	}

	/* ---- independent right-hand column (Launchpad only) ---- */
	bool sideKeyDown() const { return active() == Active::Launchpad && lp_.sideKeyDown(); }
	bool sideKeyUp() const { return active() == Active::Launchpad && lp_.sideKeyUp(); }
	uint8_t sideLastX() const { return active() == Active::Launchpad ? lp_.sideLastX() : 0; }
	bool sideHeld(uint8_t x) const { return active() == Active::Launchpad && lp_.sideHeld(x); }
	void sideClear() { if (active() == Active::Launchpad) lp_.sideClear(); }
	void sideLedColor(uint8_t x, GridColor color, uint8_t level)
	{
		if (active() == Active::Launchpad) lp_.sideLedColor(x, color, level);
	}

	uint16_t heldRowMask(uint8_t y) const
	{
		switch (active()) {
		case Active::Monome:    return mono_.heldRowMask(y);
		case Active::Launchpad: return lp_.heldRowMask(y);
		default:                return 0;
		}
	}

	uint16_t heldColMask(uint8_t x) const
	{
		switch (active()) {
		case Active::Monome:    return mono_.heldColMask(x);
		case Active::Launchpad: return lp_.heldColMask(x);
		default:                return 0;
		}
	}

	/* ---- LEDs ---- */
	void led(uint8_t x, uint8_t y, uint8_t level)
	{
		if (active() == Active::Launchpad) lp_.led(x, y, level);
		else mono_.led(x, y, level);
	}

	void ledOn(uint8_t x, uint8_t y) { led(x, y, 15); }
	void ledOff(uint8_t x, uint8_t y) { led(x, y, 0); }
	void ledToggle(uint8_t x, uint8_t y)
	{
		if (active() == Active::Launchpad) lp_.ledToggle(x, y);
		else mono_.ledToggle(x, y);
	}
	void ledSet(uint8_t x, uint8_t y, bool on) { led(x, y, on ? 15 : 0); }

	void all(uint8_t level)
	{
		if (active() == Active::Launchpad) lp_.all(level);
		else mono_.all(level);
	}

	void clear() { all(0); }

	void fill(uint8_t x0, uint8_t y0, uint8_t x1, uint8_t y1, uint8_t level)
	{
		if (active() == Active::Launchpad) lp_.fill(x0, y0, x1, y1, level);
		else mono_.fill(x0, y0, x1, y1, level);
	}

	void row(uint8_t y, uint8_t level)
	{
		if (active() == Active::Launchpad) lp_.row(y, level);
		else mono_.row(y, level);
	}

	void col(uint8_t x, uint8_t level)
	{
		if (active() == Active::Launchpad) lp_.col(x, level);
		else mono_.col(x, level);
	}

	void intensity(uint8_t level)
	{
		if (active() == Active::Launchpad) lp_.intensity(level);
		else mono_.intensity(level);
	}

	void showHeld(uint8_t level = 15)
	{
		if (active() == Active::Launchpad) lp_.showHeld(level);
		else mono_.showHeld(level);
	}

	uint8_t ledGet(uint8_t x, uint8_t y) const
	{
		switch (active()) {
		case Active::Monome:    return mono_.ledGet(x, y);
		case Active::Launchpad: return lp_.ledGet(x, y);
		default:                return 0;
		}
	}

	/* ---- batched frame writes ---- */
	void frameClear()
	{
		if (active() == Active::Launchpad) lp_.frameClear();
		else mono_.frameClear();
	}

	void frameLed(int x, int y, uint8_t level)
	{
		if (active() == Active::Launchpad) lp_.frameLed(x, y, level);
		else mono_.frameLed(x, y, level);
	}

	void frameLedUnchecked(int x, int y, uint8_t level)
	{
		if (active() == Active::Launchpad) lp_.frameLedUnchecked(x, y, level);
		else mono_.frameLedUnchecked(x, y, level);
	}

	/** Semantic colour. Monochrome grids keep the brightness only. */
	void frameLedColorUnchecked(int x, int y, GridColor color, uint8_t level)
	{
		if (active() == Active::Launchpad) lp_.frameLedColorUnchecked(x, y, color, level);
		else mono_.frameLedUnchecked(x, y, level);
	}

	void frameLedColor(int x, int y, GridColor color, uint8_t level)
	{
		if (active() == Active::Launchpad) lp_.frameLedColor(x, y, color, level);
		else mono_.frameLedUnchecked(x, y, level);
	}

	void submitFrame()
	{
		if (active() == Active::Launchpad) lp_.submitFrame();
		else mono_.submitFrame();
	}

	uint8_t *ledBuffer()
	{
		return active() == Active::Launchpad ? lp_.ledBuffer() : mono_.ledBuffer();
	}

	void markDirty() { submitFrame(); }

private:
	enum class Active { Monome, Launchpad };

	Active active() const
	{
		/* The monome driver is the default, so with no Launchpad attached
		 * every call goes straight to it, ready or not. */
		if (lp_enabled_ && lp_.ready() && !mono_.ready()) return Active::Launchpad;
		return Active::Monome;
	}

	MonomeGrid mono_;
	LaunchpadGrid lp_;
	bool lp_enabled_ = false;
};

#endif /* MLR_GRID_H */
