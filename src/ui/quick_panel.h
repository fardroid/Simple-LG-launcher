// Quick settings (Down from the row of apps): a strip of tiles over the bottom of the home screen. ← → choose a tile, ↑ or Back
// close the strip. OK on a setting opens the list of its values above the tile (↑ ↓ choose, OK takes one, Back closes it); OK on
// the others does what the tile says.
#pragma once

#include "data/config.h"
#include "data/quick.h"

#include "ui/anim.h"
#include "ui/theme.h"

#include <functional>
#include <map>
#include <string>
#include <vector>

class QuickPanel {
public:
	std::function<void(const std::string &id)> on_activate;                          // screen off, the TV's settings
	std::function<void(const std::string &id, const std::string &value)> on_choose;  // a value picked from a list
	std::function<void()> on_close;

	QuickPanel ();
	void open (double now);
	void close (double now);
	bool is_open () const { return open_; }
	/** What the TV says a setting is now (empty: not known), and the values it has. */
	void set_value (const std::string &id, const std::string &value) { values_[id] = value; }
	void set_options (const std::string &id, const std::vector<std::string> &values) { options_[id] = values; }
	/** The sleep timer's tile: `there` when the TV has one, and the minutes left (0: off). */
	void set_sleep (bool there, int minutes);
	/** What the tile of switching off when idle says. */
	void set_idle_off (const std::string &text) { idle_off_ = text; }
	bool key_down (int scancode, bool repeat, double now);
	bool key_up (int scancode, double now);
	bool animating (double now) const;
	/** The frame drawn for `now` is on the screen since `shown`: its motion goes on in even steps. */
	void presented (double now, double shown) { const double d = frame_lag(now, shown); for (Tween *t : {&shown_, &focus_, &list_shown_, &list_focus_}) t->delay(d, now); }
	/** Its tiles or their background change (not the focus in a list alone). */
	bool tiles_moving (double now) const { return shown_.moving(now) || focus_.moving(now) || list_shown_.moving(now); }
	/** The tiles. */
	void draw (const std::string &theme, double now);
	/** The list over a setting, after them. `cfg`: the cards' look, for its glass; none: a plain box (drawn off the screen). */
	void draw_list (const std::string &theme, double now, const UserConfig *cfg = nullptr);
	/** A list of values is (still) showing over a setting. */
	bool list_showing (double now) const { return list_shown_.at(now) > 0; }

	/** Where the focus is, as text: compared before and after a key, to know whether it moved (the navigation sound). */
	std::string focus_mark () const { return std::to_string(open_) + ' ' + std::to_string(index_) + ' ' + std::to_string(list_open_) + ' ' + std::to_string(list_index_); }

private:
	std::vector<QuickSetting> tiles_;            // what stands in the strip
	int sleep_ = 0;
	std::string idle_off_;
	bool open_ = false, ok_armed_ = false;
	int index_ = 0;
	Tween shown_, focus_;
	int focus_from_ = -1;
	std::map<std::string, std::string> values_;
	std::map<std::string, std::vector<std::string>> options_;
	// the list of values over a tile
	bool list_open_ = false;
	int list_index_ = 0, list_tile_ = 0;
	Tween list_shown_, list_focus_;
	int list_from_ = -1;

	std::vector<std::string> options_of (const std::string &id) const;
	void open_list (double now);
	void close_list (double now);
	void move_tile (int to, double now);
};
