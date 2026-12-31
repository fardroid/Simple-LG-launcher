// The banners at the top of the screen, over whatever screen is open: the cards' glass with a round icon, a title and a line under
// it; each goes by itself after a while. Several at once stand one under another, the newest at the top: a new one
// pushes the others down, and when one goes the ones under it move up.
#pragma once

#include "data/config.h"
#include "gfx/gfx.h"
#include "ui/anim.h"
#include "ui/plates.h"

#include <deque>
#include <string>
#include <vector>

class Wallpaper;

enum class NoticeKind {
	info,        // blue "i": something is going on, or a hint
	done,        // green tick: it is done
	error,       // red "!": it did not work
	download,    // blue arrow: something comes down in the background
	update,      // green arrow: a new version of the launcher
	restart,     // red circle arrow: the TV needs a restart
};

/** A round icon of colour with a white picture in it (the banners, and the line over the app row). */
void round_icon (Rect r, Color c, const char *glyph);
/** The colour and the picture of a kind's icon. */
Color notice_color (NoticeKind k);
const char *notice_glyph (NoticeKind k);

class Notices {
public:
	/** A banner; `text` (may be empty) is the dimmer line under the title. The same title and text while it is up: its time
	 *  starts again instead. `hold`: how long it stays, ms (0: as its kind). */
	void show (NoticeKind kind, const std::string &title, const std::string &text, double now, double hold = 0);
	/** The banner of this title goes now (nothing when it is not up). */
	void drop (const std::string &title, double now);
	/** The same, but the banner of this title that says `instead`, if it is up, goes at once and this one comes in after it, in
	 *  its place: "Closing app…" and "App closed" are not two banners at once. */
	void show_instead (NoticeKind kind, const std::string &title, const std::string &text, const std::string &instead, double now);
	/** true while a banner comes in, goes or moves. */
	bool animating (double now) const;
	/** ms until a banner starts to go, or -1: the screen is still meanwhile. */
	double next_event (double now) const;
	/** Drawn last, over the screen: their glass is of what is under them (set_under_glass) and their colour chosen for how
	 *  bright that is, so a banner over the dark Settings is not as light as one over a bright wallpaper. The wallpaper's glass
	 *  and the plates' colour (as the cards on the home screen) where there is none. `dim`: how dark an open dialog has made
	 *  the screen. */
	void draw (double now, const Wallpaper *wp, const UserConfig &cfg, const PlateLook &look, const PlateLook &old_look, float dim = 0);
	/** Any of them is on the screen, or comes with the next frame. */
	bool showing () const { return !items_.empty() || !waiting_.empty(); }

private:
	struct Item {
		NoticeKind kind;
		std::string title, text;
		double at = 0, hold = 0;      // when it came (may be yet to come), how long it stays (between coming in and going)
		double out;                   // how long it takes to go
		bool replaced = false;        // going for another, which has its place
		Item ();
		Tween y;                      // its place, moving when the ones above it come or go
		float h = 0;
		std::vector<std::string> title_lines, text_lines;
		float w = 0;
	};
	std::vector<Item> items_;         // the newest first
	std::deque<Item> waiting_;        // more than fit at once: shown as others go
	void measure (Item &it) const;
	void settle (double now);         // drops the ones gone, takes in the waiting ones, moves each to its place
	double gone_at (const Item &it) const;
	/** Where it is now and how far it has come in (0-1; 0: not shown). */
	Rect place (const Item &it, double now, float &k) const;
};
