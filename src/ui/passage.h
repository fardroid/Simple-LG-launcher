// The way out of the launcher and back into it. Opening an app: the launch is sent with the press, and until the app covers the
// launcher its tile grows a little and stays bright while the rest dims. Coming back, as on a phone: the app's screen goes back
// into its tile (Home::draw_open). With no tile of that app in sight the home screen fades in from black instead.
//
// What the window hears from SDL-webOS (its webos_shell_handle_state; seen in the log on webOS 10.3.2): MINIMIZED when the
// launcher really goes to the back and RESTORED when it is on the screen again; HIDDEN is not sent for either. The keyboard
// focus comes and goes on its own: a window over the launcher (the TV's settings) takes it while the launcher stays in sight,
// so losing it alone changes nothing and getting it back alone does not play the way back.
#pragma once

#include "ui/anim.h"

class Passage {
public:
	static constexpr double LAUNCH_MS = 200, RETURN_MS = 340, FADE_MS = 260;
	static constexpr double PRESS_GROW = 1.14, PRESS_DIM = 0.7;     // the tile pressed, and the screen round it
	static constexpr double HOLD_MS = 2000;        // no app came over the launcher: the screen comes back by itself
	static constexpr double EXPECT_MS = 700;       // asked to come to the front, and no word from the window: shown anyway
	static constexpr double DIM = 0.5;             // how dark the home screen is behind the full card
	static constexpr double CARD_GROW = 1.05, FADE_GROW = 1.03;     // the home screen settles from this size
	static constexpr double LATE_MS = 30, FRAME_MS = 21;            // a frame later than this counts as one usual frame

	/** An app was asked for: its tile grows a little, the rest dims. */
	void leave (double now) {
		state_ = State::leaving;
		covered_ = fresh_ = false;
		since_ = shown_ = now;
		due_ = -1;
		press_.set(PRESS_GROW, now, LAUNCH_MS, Ease::ease_out);
		veil_.set(PRESS_DIM, now, LAUNCH_MS, Ease::ease_out);
	}
	/** The focus went elsewhere: the app that was asked for is coming, the screen stays dimmed under it. */
	void cover () { if (state_ == State::leaving) covered_ = true; }
	/** The launcher is out of sight. The frame drawn now is the first one of the way back: the TV shows the last picture of the
	 *  window before the launcher can draw a new one, and the whole home screen there would flash first. `card`: the app over the
	 *  launcher has its tile in sight. */
	void hide (bool card) {
		state_ = State::away;
		due_ = -1;
		fresh_ = false;
		aim(card);
	}
	/** Out of sight, another app is over the launcher now (or the home screen under it changed). */
	void aim (bool card) {
		if (state_ != State::away) return;
		open_.jump(card ? 1 : 0);
		press_.jump(1);
		veil_.jump(card ? DIM : 1);
		view_.jump(card ? CARD_GROW : FADE_GROW);
	}
	/** The launcher is on the screen again, or used: everything comes back from where it is. False when nothing was away. */
	bool back (double now) {
		if (state_ == State::here) return false;
		fresh_ = state_ == State::away;
		state_ = State::here;
		due_ = -1;
		shown_ = now;
		double ms = open_.at(now) > 0 ? RETURN_MS : FADE_MS;
		Ease curve = open_.at(now) > 0 ? Ease::tile : Ease::ease_out;
		open_.set(0, now, ms, curve);
		press_.set(1, now, ms, curve);
		veil_.set(0, now, ms, curve);
		view_.set(1, now, ms, curve);
		return true;
	}
	/** The launch failed: back, unless something has come over the launcher all the same. */
	bool failed (double now) { return state_ == State::leaving && !covered_ && back(now); }
	/** The TV asked for the launcher (Home, or its tile): in sight already, back at once; else when its window is shown. */
	void asked (double now) {
		if (state_ == State::leaving && !covered_) back(now);
		else if (state_ != State::here) due_ = now + EXPECT_MS;
	}
	/** A frame is on the screen. The way back is timed from its first one, and a frame that waited long for the TV (the second or
	 *  third one after a pause does, by 50 ms and more) does not make it jump ahead. */
	void presented (double now) {
		if (state_ == State::here && (fresh_ || moving(shown_))) {      // (moving at the frame before: this one may come after the end)
			if (fresh_) for (Tween *t : {&open_, &press_, &veil_, &view_}) t->start = now;
			else if (now - shown_ > LATE_MS) for (Tween *t : {&open_, &press_, &veil_, &view_}) t->start += now - shown_ - FRAME_MS;
			fresh_ = false;
		}
		shown_ = now;
	}
	/** Comes back when the time for it is over; true when it did. */
	bool tick (double now) {
		double t = deadline();
		return t >= 0 && now >= t && back(now);
	}
	/** ms until tick has something to do, -1: nothing. */
	double next_event (double now) const {
		double t = deadline();
		return t < 0 ? -1 : t > now ? t - now : 0;
	}
	bool moving (double now) const { return open_.moving(now) || press_.moving(now) || veil_.moving(now) || view_.moving(now); }
	bool away () const { return state_ == State::away; }
	/** The tile is drawn apart, over everything: pressed, or as the card. */
	bool card_out (double now) const { return state_ == State::leaving || open_.at(now) > 0 || press_.moving(now); }

	/** 0: the tile in its place, 1: the card over the whole screen. */
	float open (double now) const { return (float)open_.at(now); }
	/** How much the pressed tile has grown. */
	float press (double now) const { return (float)press_.at(now); }
	/** How dark the home screen is (0-1), and how much it has grown. */
	float veil (double now) const { return (float)veil_.at(now); }
	float view (double now) const { return (float)view_.at(now); }

private:
	enum class State { here, leaving, away };
	State state_ = State::here;
	bool covered_ = false, fresh_ = false;
	double since_ = 0, due_ = -1, shown_ = 0;
	Tween open_, veil_, view_{1, 1}, press_{1, 1};

	double deadline () const { return due_ >= 0 ? due_ : state_ == State::leaving && !covered_ ? since_ + HOLD_MS : -1; }
};
