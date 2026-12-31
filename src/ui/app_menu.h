// What opens when OK is held on an app or input (components/AppMenu.tsx): move it along the row, hide it, or (apps) uninstall it.
// Uninstall asks first, and the question starts on Cancel.
#pragma once

#include "data/config.h"
#include "data/order.h"
#include "ui/anim.h"
#include "ui/tile.h"

#include <functional>
#include <string>
#include <utility>
#include <vector>

class AppMenu {
public:
	struct Row {
		Row (std::string key, std::string label, std::string detail = "", bool disabled = false)
			: key(std::move(key)), label(std::move(label)), detail(std::move(detail)), disabled(disabled) {}
		std::string key, label, detail;
		bool disabled = false;
		TileModel art;               // an app's icon before the label (its key empty: none)
		std::string glyph;           // or a built-in symbol (glyphs/<name>.png), in the label's colour
		bool danger = false;         // drawn red (it closes or deletes)
		bool separated = false;      // a thin line above it
		std::string action;          // said at the right end while the row has the focus ("Close app")
	};
	std::function<void(const std::string &)> on_select;
	std::function<void(MoveAction)> on_move;
	std::function<void()> on_hide, on_uninstall, on_close;

	/** `blocked`: why Uninstall cannot be used (empty: it can); `app`: an app (inputs have no Uninstall). */
	void open (const std::string &title, Moves moves, const std::string &hide_detail, bool app, const std::string &blocked, double now);
	/** Straight to the question "Uninstall …?" (the trash button over a tile being moved). */
	void open_confirm (const std::string &title, double now);
	/** A question of its own: Cancel, or `yes` which runs `fn` (Restart the TV). */
	/** A question with Cancel and `yes`; `danger`: `yes` is drawn red (it deletes or uninstalls). */
	void open_question (const std::string &title, const std::string &text, const std::string &yes, std::function<void()> fn, double now, bool danger = false);
	/** "Please wait" with a title and a line of its own, no buttons (Restart the TV, a switch of the way of opening on Home);
	 *  closed with close(). */
	void open_working (const std::string &title, const std::string &text, double now);
	/** Points under the question's text, under a heading of their own (what a new version brings); at most 6 show, then "and N
	 *  more". Set after open_question; any other dialog opens without them. */
	void set_points (std::vector<std::string> points, const std::string &heading);
	/** What a question or a "please wait" says, for the phone that shows it too; and its answer from there, as pressed here. */
	bool asking () const { return open_ && step_ == Step::confirm && q_fn_; }
	bool working () const { return open_ && step_ == Step::working; }
	const std::string &title () const { return step_ == Step::working ? title_ : q_title_; }
	const std::string &text () const { return step_ == Step::working ? w_text_ : q_text_; }
	const std::string &yes () const { return q_yes_; }
	bool danger () const { return q_danger_; }
	const std::vector<std::string> &points () const { return points_; }
	const std::string &points_heading () const { return points_heading_; }
	void answer (bool yes) { if (asking()) run(Row(yes ? "yes" : "cancel", "")); }
	/** `on`: the row the focus is on at first (none: the first one). */
	void open_list (const std::string &title, const std::string &hint, std::vector<Row> rows, double now, const std::string &on = "");
	void set_list (const std::string &hint, std::vector<Row> rows, double now);
	void wheel (int dy, double now);
	bool open () const { return open_; }
	/** It takes no more keys, and goes the way it came. */
	void close ();
	/** Any of it is on the screen: open, or still going. */
	bool showing (double now) const { return open_ || shown_.at(now) > 0; }
	static constexpr float DIM = 0.5f;            // how dark the screen is under a dialog
	/** And how dark it is now. */
	float dim (double now) const { return DIM * (float)shown_.at(now); }
	bool key_down (int scancode, bool repeat, double now);
	bool key_up (int scancode, double now);
	/** The pointer: over a row it takes the focus; a click runs it. */
	void pointer (float x, float y, double now);
	void click (float x, float y, double now);
	bool animating (double now) const;
	/** It comes in or goes. */
	bool sliding (double now) const { return shown_.moving(now); }
	/** The frame drawn for `now` is on the screen since `shown`: its motion goes on in even steps. */
	void presented (double now, double shown);
	/** `cfg`: the cards' look, for the glass made of what is under the dialog; none: a plain box (drawn off the screen). */
	void draw (const std::string &theme, double now, const UserConfig *cfg = nullptr);

	/** Where the focus is, as text: compared before and after a key, to know whether it moved (the navigation sound). */
	std::string focus_mark () const { return std::to_string(index_) + ' ' + std::to_string(first_visible_); }

private:
	std::vector<Row> rows () const;
	int first_enabled () const;
	void run (const Row &row);

	bool open_ = false;
	std::string title_, hide_detail_, blocked_;
	Moves moves_{};
	bool app_ = false;
	enum class Step { menu, confirm, working, list } step_ = Step::menu;
	int index_ = 0;
	int first_visible_ = 0;
	std::vector<Row> list_rows_;
	std::string list_hint_;
	void reveal_selection ();
	std::string q_title_, q_text_, q_yes_;
	std::function<void()> q_fn_;     // set: the question of open_question
	bool q_danger_ = false;
	std::string w_text_;             // set: the "please wait" of open_working
	std::vector<std::string> points_;
	std::string points_heading_;
	bool confirm_only_ = false;   // opened as the question alone: Back closes it
	bool ok_armed_ = false;      // OK acts on its release; the release of the hold that opened the menu is not a press
	double focus_at_ = -1e9;
	bool opening_ = false;       // it waits for the TV to take the frames evenly (presented)
	double opened_ = -1;         // when its first frame came on the screen
	int even_ = 0;
	bool quick_ = false;
	Tween shown_;                // 0-1: coming in, going
	static constexpr double OPEN_MS = 220, CLOSE_MS = 180;
	struct RowSpan { float top, bottom; int index; };
	std::vector<RowSpan> row_spans_;     // positions and indices from the last drawn frame
	float rows_x_ = 0, rows_w_ = 0;
	int row_at (float x, float y) const;
};
