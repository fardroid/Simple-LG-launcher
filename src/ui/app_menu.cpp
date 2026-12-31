#include "ui/app_menu.h"

#include "data/apps.h"
#include "gfx/text.h"
#include "i18n/i18n.h"
#include "sys/fs.h"
#include "ui/icons.h"
#include "ui/anim.h"
#include "ui/card.h"
#include "ui/theme.h"
#include "ui/tokens.h"

#include <SDL.h>

#include <algorithm>
#include <cmath>

namespace {

constexpr int LIST_ROWS = 8;

const Color PILL = Color::hex("#F2F2F7"), ON_PILL = Color::hex("#111216"), ON_PILL_DETAIL = Color::hex("#3C3F47");
// what deletes or uninstalls: the system red, deeper on the light pill
const Color RED = Color::hex("#FF6961"), RED_ON_PILL = Color::hex("#D70015");

void put (const std::string &s, const TextStyle &st, float x, float top, float line, Color c, float opacity = 1) {
	const TextLine &l = text::line(s, st);
	text::draw(s, st, std::round(x), std::round(top + (line - l.h) / 2), c, opacity);
}

Color mix (Color a, Color b, float t) { return {a.r + (b.r - a.r) * t, a.g + (b.g - a.g) * t, a.b + (b.b - a.b) * t, a.a + (b.a - a.a) * t}; }

}  // namespace

void AppMenu::open (const std::string &title, Moves moves, const std::string &hide_detail, bool app, const std::string &blocked, double now) {
	// it comes in (fades in and rises a little); one already open, or still going (a question answered with what opens another),
	// only changes what it says
	if (!showing(now)) { opening_ = true; opened_ = -1; even_ = 0; quick_ = false; }
	shown_.set(1, now, OPEN_MS, Ease::ease_out);
	open_ = true;
	title_ = title;
	moves_ = moves;
	hide_detail_ = hide_detail;
	app_ = app;
	blocked_ = blocked;
	points_.clear();
	step_ = Step::menu;
	confirm_only_ = false;
	q_fn_ = nullptr;
	q_danger_ = false;
	w_text_.clear();
	ok_armed_ = false;
	index_ = first_enabled();
	row_spans_.clear();
	focus_at_ = now;
}

void AppMenu::close () {
	if (!open_) return;
	open_ = false;
	shown_.set(0, now_ms(), CLOSE_MS, Ease::ease_in_out);
}

void AppMenu::open_confirm (const std::string &title, double now) {
	open(title, Moves{}, "", true, "", now);
	step_ = Step::confirm;
	index_ = 0;          // on Cancel
	confirm_only_ = true;
}

void AppMenu::open_question (const std::string &title, const std::string &text, const std::string &yes, std::function<void()> fn, double now, bool danger) {
	open_confirm(title, now);
	q_title_ = title;
	q_text_ = text;
	q_yes_ = yes;
	q_fn_ = fn;
	q_danger_ = danger;
}

void AppMenu::set_points (std::vector<std::string> points, const std::string &heading) {
	points_ = std::move(points);
	points_heading_ = heading;
}

void AppMenu::open_working (const std::string &title, const std::string &text, double now) {
	open(title, Moves{}, "", false, "", now);
	step_ = Step::working;
	w_text_ = text;
}

void AppMenu::open_list (const std::string &title, const std::string &hint, std::vector<Row> list, double now, const std::string &on) {
	open(title, Moves{}, "", false, "", now);
	step_ = Step::list;
	list_rows_.clear();
	first_visible_ = 0;
	index_ = 0;          // (open() put it on the first row of a tile's menu that can be used)
	set_list(hint, std::move(list), now);
	for (int i = 0; i < (int)list_rows_.size(); i++) if (!on.empty() && list_rows_[i].key == on) index_ = i;
	reveal_selection();
}

void AppMenu::set_list (const std::string &hint, std::vector<Row> list, double now) {
	std::string selected = index_ < (int)list_rows_.size() ? list_rows_[index_].key : "";
	int before = index_;
	list_hint_ = hint;
	list_rows_ = std::move(list);
	auto at = std::find_if(list_rows_.begin(), list_rows_.end(), [&selected] (const Row &r) { return r.key == selected; });
	if (at != list_rows_.end()) index_ = (int)(at - list_rows_.begin());
	else index_ = std::clamp(index_, 0, std::max(0, (int)list_rows_.size() - 1));
	reveal_selection();
	row_spans_.clear();
	ok_armed_ = false;
	// the list read again: the focus moves only if its row went
	if (index_ != before) focus_at_ = now;
}

void AppMenu::reveal_selection () {
	if (step_ != Step::list) return;
	int latest = std::max(0, (int)list_rows_.size() - LIST_ROWS);
	if (index_ < first_visible_) first_visible_ = index_;
	else if (index_ >= first_visible_ + LIST_ROWS) first_visible_ = index_ - LIST_ROWS + 1;
	first_visible_ = std::min(first_visible_, latest);
}

void AppMenu::wheel (int dy, double now) {
	if (step_ == Step::list && dy != 0) key_down(dy > 0 ? SDL_SCANCODE_UP : SDL_SCANCODE_DOWN, false, now);
}

std::vector<AppMenu::Row> AppMenu::rows () const {
	if (step_ == Step::list) return list_rows_;
	if (step_ == Step::working) return {};
	if (step_ == Step::confirm && q_fn_) return {{"cancel", tr("Cancel", "Отмена"), ""}, {"yes", q_yes_, ""}};
	if (step_ == Step::confirm)
		return {{"cancel", tr("Cancel", "Отмена"), ""}, {"yes", fmt(tr("Uninstall {0}", "Удалить {0}"), title_), tr("This cannot be undone", "Это нельзя отменить")}};
	std::string first = tr("Already first", "Уже первое"), last = tr("Already last", "Уже последнее");
	std::vector<Row> out = {
		{"start", tr("Move to start", "В начало"), moves_.start ? "" : first, !moves_.start},
		{"left", tr("Move left", "Сдвинуть влево"), moves_.left ? "" : first, !moves_.left},
		{"right", tr("Move right", "Сдвинуть вправо"), moves_.right ? "" : last, !moves_.right},
		{"end", tr("Move to end", "В конец"), moves_.end ? "" : last, !moves_.end},
		{"hide", tr("Hide from the home screen", "Скрыть с главного экрана"), hide_detail_, false}
	};
	if (app_) out.push_back({"uninstall", tr("Uninstall", "Удалить"), blocked_.empty() ? tr("Removes the app from the TV", "Удаляет приложение с ТВ") : blocked_, !blocked_.empty()});
	out.push_back({"cancel", tr("Cancel", "Отмена"), ""});
	return out;
}

int AppMenu::first_enabled () const {
	auto r = rows();
	for (size_t i = 0; i < r.size(); i++) if (!r[i].disabled) return (int)i;
	return 0;
}

void AppMenu::run (const Row &row) {
	if (row.disabled) return;
	if (step_ == Step::list) { if (on_select) on_select(row.key); return; }
	if (row.key == "start" && on_move) on_move(MoveAction::start);
	else if (row.key == "left" && on_move) on_move(MoveAction::left);
	else if (row.key == "right" && on_move) on_move(MoveAction::right);
	else if (row.key == "end" && on_move) on_move(MoveAction::end);
	else if (row.key == "hide" && on_hide) on_hide();
	else if (row.key == "uninstall") { step_ = Step::confirm; index_ = 0; }
	else if (row.key == "yes" && q_fn_) { auto fn = q_fn_; close(); fn(); }
	else if (row.key == "yes") { step_ = Step::working; if (on_uninstall) on_uninstall(); }
	else if (row.key == "cancel" && on_close) on_close();
}

bool AppMenu::key_down (int sc, bool repeat, double now) {
	if (step_ == Step::working) return true;
	int n = step_ == Step::list ? (int)list_rows_.size() : (int)rows().size(), before = index_;
	if (sc == SDL_SCANCODE_UP) index_ = std::max(0, index_ - 1);
	else if (sc == SDL_SCANCODE_DOWN) index_ = std::min(std::max(0, n - 1), index_ + 1);
	else if (sc == SDL_SCANCODE_RETURN || sc == SDL_SCANCODE_KP_ENTER) { if (!repeat) ok_armed_ = true; }
	else if (sc == SDL_SCANCODE_WEBOS_BACK || sc == SDL_SCANCODE_ESCAPE) {
		if (step_ == Step::confirm && !confirm_only_) { step_ = Step::menu; index_ = first_enabled(); }
		else if (on_close) on_close();
	}
	if (index_ != before) { focus_at_ = now; reveal_selection(); }
	return true;
}

bool AppMenu::key_up (int sc, double now) {
	(void)now;
	if (sc != SDL_SCANCODE_RETURN && sc != SDL_SCANCODE_KP_ENTER) return false;
	if (!ok_armed_ || step_ == Step::working) return false;
	ok_armed_ = false;
	auto r = rows();
	if (index_ < (int)r.size()) run(r[index_]);
	return true;
}

int AppMenu::row_at (float x, float y) const {
	if (x < rows_x_ || x > rows_x_ + rows_w_) return -1;
	for (const auto &span : row_spans_) if (y >= span.top && y < span.bottom) return span.index;
	return -1;
}

void AppMenu::pointer (float x, float y, double now) {
	if (step_ == Step::working) return;
	int i = row_at(x, y);
	if (i < 0 || i == index_) return;
	index_ = i;
	focus_at_ = now;
}

void AppMenu::click (float x, float y, double now) {
	if (step_ == Step::working) return;
	int i = row_at(x, y);
	if (i < 0) return;
	pointer(x, y, now);
	auto r = rows();
	if (i < (int)r.size()) run(r[i]);
}

bool AppMenu::animating (double now) const { return now - focus_at_ < motion::FOCUS_MS || shown_.moving(now); }

void AppMenu::presented (double now, double shown) {
	const double d = frame_lag(now, shown);
	// The first frames after a rest are taken at once, three in a row, and the next one waits for 40-85 ms: the dialog, not seen yet,
	// starts after that, or it stopped short right as it came.
	if (opening_ && shown_.moving(now)) {
		const double step = shown - now;
		if (opened_ < 0) opened_ = shown;
		if (step < 11) quick_ = true;
		even_ = step >= 11 && step <= 24 ? even_ + 1 : 0;
		if ((quick_ && step > 24) || even_ >= 2 || shown - opened_ > 120) opening_ = false;
		shown_.start = shown;
	} else shown_.delay(d, now);
	if (now - focus_at_ < motion::FOCUS_MS) focus_at_ += d;
}

void AppMenu::draw (const std::string &theme, double now, const UserConfig *cfg) {
	if (!showing(now)) return;
	const Theme &t = theme_named(theme);
	// global.css .dialog: 900 px wide, in the middle
	auto r = rows();
	bool own = step_ == Step::working && !w_text_.empty();
	std::string title = own ? title_ : q_fn_ ? q_title_ : step_ == Step::confirm ? fmt(tr("Uninstall {0}?", "Удалить {0}?"), title_) : step_ == Step::working ? fmt(tr("Uninstalling {0}…", "Удаляется {0}…"), title_) : title_;
	std::string text = step_ == Step::list ? list_hint_ : own ? w_text_ : q_fn_ ? q_text_ : step_ == Step::confirm ? tr("The app will be removed from the TV.", "Приложение будет удалено с ТВ.")
		: step_ == Step::working ? tr("Please wait, this can take a few seconds.", "Подождите, это может занять несколько секунд.") : "";
	TextStyle tst{Face::ui, 40, 600, 0}, xst{Face::ui, 20, 400, 0}, lst{Face::ui, 26, 400, 0}, dst{Face::ui, 20, 400, 0};
	float w = 900, inner = w - 88;
	auto text_lines = text.empty() ? std::vector<std::string>() : text::wrap(text, xst, (int)inner, 4);
	// the points of a new version: a heading, then each point after a dot, two lines at most, the lines after the first under its words
	const size_t MAX_POINTS = 6;
	const float POINT_LINE = 32, POINT_GAP = 6, DOT = 30;
	TextStyle hst{Face::ui, 20, 600, 0}, pst{Face::ui, 24, 400, 0};
	std::vector<std::vector<std::string>> point_lines;
	if (q_fn_) for (size_t i = 0; i < points_.size() && i < MAX_POINTS; i++) point_lines.push_back(text::wrap(points_[i], pst, (int)(inner - DOT), 2));
	std::string more = points_.size() > MAX_POINTS ? fmt(tr("and {0} more", "и ещё {0}"), std::to_string(points_.size() - MAX_POINTS)) : "";
	float points_h = 0;
	if (!point_lines.empty()) {
		points_h = 30 + 10;          // the heading
		for (auto &p : point_lines) points_h += p.size() * POINT_LINE + POINT_GAP;
		if (!more.empty()) points_h += POINT_LINE;
		points_h += 16;
	}
	int first = step_ == Step::list ? first_visible_ : 0;
	int end = step_ == Step::list ? std::min(first + LIST_ROWS, (int)r.size()) : (int)r.size();
	bool scrolling = end - first < (int)r.size();
	int lines = 0;
	for (int i = first; i < end; i++) if (r[i].separated) lines++;
	float h = 40 + 48 + 8 + (text_lines.empty() ? 0 : text_lines.size() * 28.f + 22) + points_h + (end - first) * (84.f + 8) + lines * 24.f + 44;
	float p = (float)shown_.at(now);
	Rect box{(1920 - w) / 2, std::round((1080 - h) / 2 + (1 - p) * 24), w, std::round(h)};
	// the screen dimmed, and the glass of what is under the dialog as much, so it is as dark as what is round it
	gfx::rect({0, 0, 1920, 1080}, 0, {0, 0, 0, (cfg ? DIM : 0.72f) * p});
	gfx::set_alpha(p);
	if (cfg && have_under_glass()) draw_popup_plate(box, CARD_RADIUS, *cfg, t.bg, DIM * p, DIM);
	else {
		gfx::shadow(box, 36, 30, 80, {0, 0, 0, 0.6f});
		gfx::rect(box, 36, Color::hex("#1C1C20"));
	}
	float x = box.x + 44, y = box.y + 40;
	put(text::ellipsize(title, tst, (int)inner), tst, x, y, 48, t.textPrimary);
	y += 48 + 8;
	for (auto &l : text_lines) { put(l, xst, x, y, 28, t.textSecondary); y += 28; }
	if (!text_lines.empty()) y += 22;
	if (!point_lines.empty()) {
		put(text::upper(points_heading_), hst, x, y, 30, Color::hex("#30D158"));
		y += 30 + 10;
		for (auto &p : point_lines) {
			put("•", pst, x + 4, y, POINT_LINE, Color::hex("#30D158"));
			for (auto &l : p) { put(l, pst, x + DOT, y, POINT_LINE, t.textPrimary); y += POINT_LINE; }
			y += POINT_GAP;
		}
		if (!more.empty()) { put(more, pst, x + DOT, y, POINT_LINE, t.textSecondary); y += POINT_LINE; }
		y += 16;
	}
	float f = (float)ease(Ease::ease_out, std::min(1.0, (now - focus_at_) / motion::FOCUS_MS));
	row_spans_.clear();
	rows_x_ = x;
	rows_w_ = inner;
	if (scrolling) {
		float track = (end - first) * 92.f - 8;
		float grip = track * (end - first) / r.size();
		float top = y + 8 + track * first / r.size();
		gfx::rect({x + inner + 12, y + 8, 6, track}, 3, Color{1, 1, 1, 0.12f});
		gfx::rect({x + inner + 12, top, 6, grip}, 3, Color{1, 1, 1, 0.55f});
	}
	for (int i = first; i < end; i++) {
		if (r[i].separated) {
			y += 12;
			gfx::rect({x + 4, y + 4, inner - 8, 1}, 0, Color{1, 1, 1, 0.1f});
			y += 12;
		}
		y += 8;
		Rect row{x, y, inner, 84};
		row_spans_.push_back({y, y + 84, i});
		bool focused = i == index_;
		float pill = focused ? f : 0;
		float opacity = r[i].disabled ? 0.5f : 1;
		gfx::set_alpha(p * opacity);
		// the button that deletes (an uninstall, or a question asked as dangerous) in red
		bool red = r[i].danger || (r[i].key == "yes" && (q_fn_ ? q_danger_ : step_ == Step::confirm));
		gfx::rect(row, 22, mix(r[i].danger ? Color{1, 0.41f, 0.38f, 0.1f} : Color{1, 1, 1, 0.075f}, PILL, pill));
		Color ink = red ? mix(RED, RED_ON_PILL, pill) : mix(t.textPrimary, ON_PILL, pill);
		float tx = x + 28;
		if (!r[i].art.key.empty()) {
			// (a glass tile is almost clear: under the white pill of the chosen row it turns into a dark one, or its white logo is lost)
			Color box = one_colour(r[i].art) ? tile_box(r[i].art, t, false) : Color{1, 1, 1, 0.12f};
			if (glass_tile(r[i].art)) box = mix(box, t.tileBg.with_alpha(1), pill);
			draw_tile_art(r[i].art, {x + 18, y + 16, 52, 52}, 12, 0, 52, 100, t, box);
			tx = x + 90;
		} else if (!r[i].glyph.empty()) {
			if (TexturePtr g = icons::get(join_path(package_dir(), "glyphs/" + r[i].glyph + ".png"), 36))
				gfx::image(*g, {x + 26, y + 24, 36, 36}, 1, 0, ink);
			tx = x + 90;
		}
		// what OK does, at the right end of the focused row
		float action_w = 0;
		if (!r[i].action.empty() && pill > 0) {
			const TextLine &al = text::line(r[i].action, dst);
			action_w = al.w + 22 + 10;
			float ax = x + inner - 24 - al.w;
			put(r[i].action, dst, ax, y, 84, ON_PILL_DETAIL, pill);
			if (TexturePtr g = icons::get(join_path(package_dir(), "glyphs/close.png"), 22))
				gfx::image(*g, {ax - 32, y + 31, 22, 22}, pill, 0, ON_PILL_DETAIL);
		}
		float tw = x + inner - tx - 28 - action_w;
		float th = 34 + (r[i].detail.empty() ? 0 : 4 + 26), ty = y + (84 - th) / 2;
		put(text::ellipsize(r[i].label, lst, (int)tw), lst, tx, ty, 34, ink);
		if (!r[i].detail.empty()) put(text::ellipsize(r[i].detail, dst, (int)tw), dst, tx, ty + 38, 26, mix(t.textSecondary, ON_PILL_DETAIL, pill));
		gfx::set_alpha(p);
		y += 84;
	}
	gfx::set_alpha(1);
}
