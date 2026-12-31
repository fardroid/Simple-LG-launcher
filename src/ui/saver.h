// The screen saver: after a while without a key, on the home screen the app row sinks 60 px and fades, the widgets fade where
// they are a beat later (any other screen of the launcher, Settings too, fades whole), and the wallpaper stays alone (but for a small
// plate with the time: ui/saver_plate.h), slowly zooming and drifting (Ken Burns), so that on an OLED no point of it stands still. Any key brings back what was there: the
// wallpaper goes back to its place, and as it gets there the widgets and the row fade in (their glass is of the wallpaper as it
// stands: over one still moving it did not match). It is the launcher's own: LG's screen saver is not
// touched (when the TV starts its own over the launcher, this one ends at once, under it).
// On a TV too slow for the zoom (SlowFrames) the wallpaper comes to a stop, and only moves with the plate, by the pixel shift.
#pragma once

#include <random>

/** Whether the frames of something that moves come too late, and not for a moment: seconds in a row. */
class SlowFrames {
public:
	static constexpr double SECOND = 1000, LATE_MS = 67;      // a frame every LATE_MS on average, or slower: a late second. The zoom goes some 5 px a second: at 15 frames a third of a px each
	static constexpr int SECONDS = 5;
	/** A frame was shown at `now`. `counts`: false while something else is going on (a new picture): that time is left out. True
	 *  once it is too slow. */
	bool frame (double now, bool counts);
private:
	double from_ = -1;
	int frames_ = 0, late_ = 0;
};

class Saver {
public:
	static constexpr double ENTER_MS = 1000, EXIT_MS = 500;
	static constexpr double BACK_AFTER_MS = 300, BACK_MS = 320;      // what is over the wallpaper, on a key: when and how long
	static constexpr double STEP_MS = 30000;     // each drift of the view (and the slideshow's picture under the saver)
	static constexpr double HOLD_MS = 3000;      // how long the zoom takes to stop (hold)
	static constexpr float HELD_SIZE = 1.025f;   // and the wallpaper's size then, with the pixel shift: room to move 32 px left and 24 up
	static constexpr float ROW_SINK = 60;        // px the app row goes down while it fades

	/** Starts coming on (from wherever it is, when it was going away). */
	void start (double now);
	/** A key: goes away (from wherever it is). */
	void wake (double now);
	/** Gone at once, with no way back (the launcher went to the back). */
	void stop ();
	/** It is on or coming on (a key now wakes it). */
	bool on () const { return target_ == 1; }
	/** Any of it is on the screen (on, coming on or going away). */
	bool showing (double now) const { return on() || progress(now) > 0 || row(now) > 0 || cards(now) > 0; }
	/** Coming on or going away. */
	bool animating (double now) const;
	/** The wallpaper's way: 0 as on the home screen, 1 the saver's. */
	float progress (double now) const;
	/** How far the app row has gone (0-1: down ROW_SINK px and faded). */
	float row (double now) const { return row_.at(now); }
	/** How far the widgets have faded (0-1): they start a beat after the row. */
	float cards (double now) const { return cards_.at(now); }
	/** How far the plate is moved from its corner by the pixel shift now (px, left and up); `on`: the shift is on. */
	struct Shift { bool on = false; float left = 0, up = 0; };
	/** The wallpaper's slow zoom: it grows by k round cx, cy (k 1 on the home screen). */
	void view (double now, float &cx, float &cy, float &k, const Shift &shift);
	/** The zoom comes to a stop, for as long as the launcher runs: the wallpaper stands as on the home screen or, with the pixel
	 *  shift, a little larger, and moves with the plate. */
	void hold (double now) { if (!held_) { held_ = true; hold_at_ = now; } }
	bool held () const { return held_; }
	/** Nothing of it moves by itself (the zoom is held, and it is neither coming nor going). */
	bool still (double now) const { return held_ && now - hold_at_ >= HOLD_MS && !animating(now); }
	/** How much the wallpaper is to be drawn the way for a zoom (gfx::smooth_image), 0-1: not where it stands as on the home screen. */
	float smooth (double now, const Shift &shift) const { return progress(now) * (shift.on ? 1 : 1 - stopped(now)); }

private:
	struct View { float s = 1, x = 960, y = 540; };
	/** One part's way there or back, from where it was. `lag`: the first part of it (0-1) in which nothing happens yet. */
	struct Seg {
		float from = 0, to = 0;
		double t0 = 0, dur = 1;
		bool in = true;
		float lag = 0;
		float at (double now) const;
		bool moving (double now) const { return from != to && now - t0 < dur; }
	};
	int target_ = 0;
	Seg view_, row_, cards_;
	View from_, to_;
	bool held_ = false;
	double hold_at_ = 0;
	float stopped (double now) const;      // how far the zoom has come to its stop (0-1)
	double drift_at_ = 0;
	bool zoom_in_ = true;
	std::mt19937 rng_{std::random_device{}()};
	View pick ();
	View drift (double now) const;
};
