#include "ui/home.h"

#include "core/log.h"
#include "data/apps.h"
#include "gfx/text.h"
#include "i18n/i18n.h"
#include "sys/fs.h"
#include "ui/card.h"
#include "ui/clock.h"
#include "ui/weather_card.h"
#include "ui/calendar_card.h"

#include <chrono>
#include "ui/icons.h"
#include "ui/notices.h"
#include "ui/theme.h"
#include "ui/tile.h"

#include <SDL.h>

#include <algorithm>
#include <cmath>

namespace {
const double LONG_PRESS_MS = 600;       // TIMING.longPressMs
const float LIFT_PX = 24;               // how much higher a tile being moved stands
const double FAST_STEP_MS = 280;          // steps closer than this glide (a held arrow key)
const float VIEW_PAD_TOP = 230, VIEW_PAD_SIDE = 140, VIEW_PAD_BOTTOM = 130;    // .row__viewport: room for the glow
// the line over the row (a new version, a restart): 38 px tall, 23 px over the selected tile; while it shows, the cards and the
// selected tile keep 84 px apart (the row goes down for that, as far as the bottom margin lets it, then the cards go up)
const int LANE_ROOM = 84;
const float LANE_H = 38, LANE_BELOW = 23;
const double LANE_MS = 450;
}  // namespace

int Home::tile_size () const { return (int)std::lround(layout::TILE_SIZE * cfg_.iconScale / 100.0); }
int Home::tile_gap () const { return (int)std::lround(layout::TILE_GAP * cfg_.iconScale / 100.0); }
int Home::label_font () const { return std::min(30, std::max(16, (int)std::lround(layout::TILE_LABEL * cfg_.iconScale / 100.0))); }
float Home::label_area () const { return cfg_.showLabels ? label_font() * 2.4f + 14 : 0; }

std::vector<int> Home::sizes () const { return split_rows((int)items_.size(), cfg_.rows); }

float Home::row_top (int r) const { return row_base(r) + lane_px(); }

float Home::row_base (int r) const {
	auto s = sizes();
	float shift = (float)shift_y_;
	float row_h = tile_size() + label_area();
	float bottom = 1080.f - cfg_.bottomMargin;
	int n = (int)s.size();
	float total = n * row_h + (n - 1) * 14.f;
	return bottom - total + r * (row_h + 14.f) + shift;
}

void Home::set_items (const std::vector<TileModel> &items) {
	if (lifting_) { lifting_ = false; lift_.jump(0); }        // the list changed under a tile being moved: it stays where it was
	std::string selected;
	auto s = sizes();
	auto at = clamp_position(s, pos_);
	auto off = row_offsets(s);
	if (!items_.empty() && at.row < (int)off.size()) {
		int i = off[at.row] + at.cols[at.row];
		// (nothing pressed since the start: on the first tile whatever it is now. At the very first start the launcher's own
		// tiles are there before the apps, and the row would open at its end)
		if (i < (int)items_.size() && (used_ || i > 0)) selected = items_[i].key;
	}
	items_ = items;
	anim_.assign(items_.size(), TileAnim());
	// the highlight stays on the tile it was on (the list came again, a tile was added or removed)
	if (!selected.empty()) {
		for (size_t i = 0; i < items_.size(); i++) {
			if (items_[i].key != selected) continue;
			auto ns = sizes();
			auto no = row_offsets(ns);
			int row = 0;
			while (row < (int)ns.size() - 1 && (int)i >= no[row] + ns[row]) row++;
			pos_.row = row;
			pos_.cols.resize(2, 0);
			pos_.cols[row] = (int)i - no[row];
		}
	}
	pos_ = clamp_position(sizes(), pos_);
	for (int r = 0; r < 2; r++) {
		if (r < (int)pos_.cols.size()) rows_[r].anchor = pos_.cols[r];
		rows_[r].offset.jump(target_offset(r, rows_[r].anchor));
	}
	auto ns = sizes();
	auto no = row_offsets(ns);
	for (size_t i = 0; i < items_.size(); i++) {
		int row = 0;
		while (row < (int)ns.size() - 1 && (int)i >= no[row] + ns[row]) row++;
		bool on = row == pos_.row && (int)i - no[row] == pos_.cols[row];
		anim_[i].focus.jump(on ? 1 : 0);
	}
}

void Home::wake () {
	pointing_ = false;
	edge_dir_ = 0;
	ok_armed_ = false;
	if (lifting_) {
		// Home pressed while a tile was being moved: it goes back to its place
		items_ = lift_original_;
		anim_.assign(items_.size(), TileAnim());
		lifting_ = false;
		lift_.jump(0);
	}
	double now = now_ms();
	set_zone(Zone::dock, now);
	weather_day_ = 0;
	cal_.to_today(now);
	cal_.set_mode(false, now);
	cal_.set_head(false, now);
	cal_.set_month(0, now);
	cal_.scroll = 0;
	news_page_ = 0;
	detail_.reset();
}

const double NEWS_PAGE_MS = 20000;      // a page of headlines turns by itself this often while the remote is not on the card

int Home::news_per_page () const {
	auto c = layout().card(CardId::news);
	return c ? headlines_per_page(c->h, cfg_.cardSize / 100.0) : 1;
}

double Home::next_event (double now) const {
	double t = next_page_at_ < 0 ? -1 : std::max(0.0, next_page_at_ - now);
	if (ok_armed_ && !ok_fired_ && !lifting_) {
		double hold = std::max(0.0, ok_down_at_ + LONG_PRESS_MS - now);
		t = t < 0 ? hold : std::min(t, hold);
	}
	return t;
}

bool Home::tick (double now) {
	if (ok_armed_ && !ok_fired_ && !lifting_ && now - ok_down_at_ >= LONG_PRESS_MS) {
		ok_fired_ = true;
		ok_armed_ = false;           // its release is not a press (it goes to the menu, which ignores it too)
		int i = selected_index();
		if (press_card_) {
			// the pointer's button held on a widget: its edit mode
			CardId id = *press_card_;
			press_card_.reset();
			ok_pointer_ = false;
			start_arrange(now, id);
		} else if (zone_ != Zone::dock) {
			if (auto id = zone_card()) start_arrange(now, id);       // OK held on a widget
		} else if (on_long_press && i >= 0) on_long_press(items_[i]);
		return true;
	}
	int per = news_per_page();
	int count = news_ ? (int)news_->items.size() : 0, pages = std::max(1, (count + per - 1) / per);
	if (news_page_ >= pages) news_page_ = 0;
	bool turning = card_on(CardId::news) && zone_ != Zone::news && !detail_ && front_ && pages > 1;
	if (!turning) { next_page_at_ = -1; return false; }
	if (next_page_at_ < 0) { next_page_at_ = now + NEWS_PAGE_MS; return false; }
	if (now < next_page_at_) return false;
	news_page_ = (news_page_ + 1) % pages;
	next_page_at_ = now + NEWS_PAGE_MS;
	board_dirty_ = true;
	return true;
}

bool Home::news_key (bool left, bool right, bool up, bool down, bool back, bool ok, double now) {
	int per = news_per_page();
	int count = news_ ? (int)news_->items.size() : 0, pages = std::max(1, (count + per - 1) / per);
	int first = news_page_ * per, last = std::min(count, first + per) - 1;
	if (ok) {
		if (news_ && news_sel_ < count) { detail_ = news_->items[news_sel_]; detail_at_ = now; }
		return true;
	}
	if (left || right) {
		// ← → turn the pages; before the first or after the last they go on to the card beside
		int step = left ? -1 : 1, page = news_page_ + step;
		if (page < 0 || page > pages - 1) leave_side(CardId::news, step, now);
		else { news_page_ = page; news_sel_ = page * per; }
	} else if (up) { if (news_sel_ > first) news_sel_--; else enter_above(CardId::news, now); }
	else if (down) { if (news_sel_ < last) news_sel_++; else leave_down(CardId::news, now); }
	else if (back) set_zone(Zone::dock, now);
	else return false;
	return true;
}

static long long wall_now () {
	return std::chrono::duration_cast<std::chrono::milliseconds>(std::chrono::system_clock::now().time_since_epoch()).count();
}

bool Home::calendar_key (bool left, bool right, bool up, bool down, bool back, bool ok, double now) {
	long long wall = wall_now();
	auto shift_month = [&] (int months) {
		int lo = month_offset_of_day(wall, -CAL_BACK_DAYS), hi = month_offset_of_day(wall, CAL_AHEAD_DAYS);
		int next = std::min(hi, std::max(lo, cal_.month + months));
		if (next != cal_.month) cal_.set_month(next, now);
	};
	// back from the month to the days: on the day that was selected, or the first day of the month that was reached
	auto leave_month = [&] {
		if (month_offset_of_day(wall, cal_.offset) != cal_.month) {
			int first = day_offset_of_month(wall, cal_.month);
			cal_.shift_day((cal_.month == 0 ? 0 : std::min(CAL_AHEAD_DAYS, std::max(-CAL_BACK_DAYS, first))) - cal_.offset, now);
		}
		cal_.dir = 0;
		cal_.set_mode(false, now);
	};
	auto enter_month = [&] {
		cal_.set_month(month_offset_of_day(wall, cal_.offset), now);
		cal_.dir = 0;
		cal_.set_mode(true, now);
	};
	if (ok) { if (cal_.month_mode) leave_month(); else cal_.to_today(now); return true; }
	if (cal_.head) {
		if (left || right) { if (cal_.month_mode) shift_month(left ? -1 : 1); else cal_.shift_day(left ? -1 : 1, now); }
		else if (down) cal_.set_head(false, now);
		else if (up) { if (!cal_.month_mode) { enter_month(); cal_.set_head(false, now); } }
		else if (back) { if (cal_.month_mode) leave_month(); else set_zone(Zone::dock, now); }
		else return false;
		return true;
	}
	if (left || right) leave_side(CardId::calendar, left ? -1 : 1, now);
	else if (cal_.month_mode) {
		if (up) cal_.set_head(true, now);
		else if (down || back) { leave_month(); cal_.set_head(true, now); }
		else return false;
	}
	else if (up) { if (cal_.scroll > 0) cal_.scroll--; else cal_.set_head(true, now); }
	else if (down) { if (cal_.scroll < cal_.max_scroll) cal_.scroll++; else leave_down(CardId::calendar, now); }
	else if (back) set_zone(Zone::dock, now);
	else return false;
	return true;
}

bool Home::card_on (CardId id) const {
	if (id == CardId::weather) return cfg_.weather.on && weather_.has_value();
	if (id == CardId::calendar) return cfg_.calendar.on;
	if (id == CardId::news) return cfg_.news.on;
	if (id == CardId::quote) return cfg_.quote.on;
	return false;
}

BoardLayout Home::layout (int *drop) const {
	Cards on;
	on.weather = card_on(CardId::weather);
	on.calendar = card_on(CardId::calendar);
	on.news = card_on(CardId::news);
	on.quote = card_on(CardId::quote);
	on.clock = {cfg_.clock.size, cfg_.clock.showDate, cfg_.clock.dateSize, !h24_ && cfg_.clock.showPeriod};
	on.weatherDetail = cfg_.weather.detail;
	on.cardSize = cfg_.cardSize;
	if (ar_.on || cfg_.layout.custom) {
		// placed by hand: the edit mode's places, or the saved ones fitted to the area and the cards on now
		std::vector<CardId> shown{CardId::clock};
		for (CardId id : {CardId::weather, CardId::calendar, CardId::news, CardId::quote}) if (card_on(id)) shown.push_back(id);
		Placement p = ar_.on ? ar_.now : resolve(saved_placement(), saved_area(), shown, current_area(), current_sizes());
		BoardLayout l = layout_of(p);
		auto w = p.find(CardId::weather);
		l.weatherFocus = w != p.end() && weather_detail_for(w->second.h, cfg_.cardSize) >= 2;
		if (drop) {
			// the line over the row: the row goes down for it as far as its margin lets it (the cards stay where they were put)
			int need = 0;
			if (!ar_.on && (!alert_.empty() || !notice_.empty())) {
				int bottom = 0;
				for (auto &col : l.columns) for (auto &c : col.cards) bottom = std::max(bottom, c.y + c.h);
				float focus_top = row_base(0) - shift_y_ - tile_size() * (float)(motion::FOCUS_SCALE - 1);
				if (bottom > 0) need = std::max(0, LANE_ROOM - (int)std::floor(focus_top - bottom));
			}
			*drop = std::min(need, cfg_.bottomMargin);
		}
		return l;
	}
	int top = board_top({cfg_.iconScale, cfg_.bottomMargin, cfg_.showLabels, cfg_.rows, row_plate_on()}, (int)items_.size());
	BoardLayout l = board_layout(on, top);
	// the line over the row needs room between the lowest card and the selected tile
	int need = 0;
	if (!alert_.empty() || !notice_.empty()) {
		int bottom = 0;
		for (auto &col : l.columns) for (auto &c : col.cards) bottom = std::max(bottom, c.y + c.h);
		float focus_top = row_base(0) - shift_y_ - tile_size() * (float)(motion::FOCUS_SCALE - 1);
		if (bottom > 0) need = std::max(0, LANE_ROOM - (int)std::floor(focus_top - bottom));
		int down = std::min(need, cfg_.bottomMargin);
		int up = std::min(need - down, std::max(0, top - 16));
		if (up > 0) l = board_layout(on, top - up);
		need = down;
	}
	if (drop) *drop = need;
	return l;
}

void Home::set_zone (Zone z, double now) {
	zone_ = z;
	board_dirty_ = true;
	row_dim_.set(z == Zone::dock ? 0 : 1, now, motion::FOCUS_MS, Ease::ease_out);
	Zone zones[5] = {Zone::weather, Zone::calendar, Zone::news, Zone::clock, Zone::quote};
	for (int i = 0; i < 5; i++) {
		card_focus_[i].set(z == zones[i] ? 1 : 0, now, 90, Ease::linear);
		card_grow_[i].set(z == zones[i] ? 1 : 0, now, 130, Ease::scroll);
	}
	// the ring on the selected tile shows only while the row has the focus
	auto s = sizes();
	if (s.empty()) return;
	auto at = clamp_position(s, pos_);
	int selected = row_offsets(s)[at.row] + at.cols[at.row];
	for (size_t i = 0; i < anim_.size(); i++) anim_[i].focus.set((int)i == selected && z == Zone::dock ? 1 : 0, now, motion::FOCUS_MS, Ease::ease_out);
}

bool Home::enter (std::optional<CardId> id, double now) {
	if (!id) return false;
	if (*id == CardId::weather) { set_zone(Zone::weather, now); return true; }
	if (*id == CardId::calendar) { cal_.set_head(false, now); set_zone(Zone::calendar, now); return true; }
	if (*id == CardId::news) { news_sel_ = news_page_ * news_per_page(); set_zone(Zone::news, now); return true; }
	// the clock and the quote: nothing to do on them but hold OK (their edit mode)
	if (*id == CardId::clock) { set_zone(Zone::clock, now); return true; }
	if (*id == CardId::quote) { set_zone(Zone::quote, now); return true; }
	return false;
}

void Home::enter_above (CardId from, double now) {
	BoardLayout l = layout();
	if (enter(next_in_column(l, from, -1), now)) return;
	int index = -1;
	for (size_t i = 0; i < l.columns.size(); i++)
		for (auto &c : l.columns[i].cards) if (c.id == from) index = (int)i;
	for (int i = index + 1; i < (int)l.columns.size(); i++) if (enter(entry_card(l, i), now)) return;
}

void Home::leave_down (CardId from, double now) {
	if (!enter(next_in_column(layout(), from, 1), now)) set_zone(Zone::dock, now);
}

void Home::leave_side (CardId from, int step, double now) { enter(beside_card(layout(), from, step), now); }

float Home::selected_tile_x () const {
	auto s = sizes();
	if (s.empty()) return 960;
	auto at = clamp_position(s, pos_);
	int step = tile_size() + tile_gap();
	double total = s[at.row] * step - tile_gap();
	float x0 = row_x0() + (total <= viewport_w() ? (float)((viewport_w() - total) / 2) : 0) - (float)rows_[at.row].offset.to;
	return x0 + at.cols[at.row] * step + tile_size() / 2.f;
}

double Home::target_offset (int r, int anchor) const {
	auto s = sizes();
	if (r >= (int)s.size()) return 0;
	int step = tile_size() + tile_gap();
	double total = s[r] * step - tile_gap();
	double vw = viewport_w();
	if (total <= vw) return 0;
	return std::min(std::max(anchor * step + tile_size() / 2.0 - vw / 2, 0.0), total - vw);
}

void Home::moved (double now) {
	auto s = sizes();
	pos_ = clamp_position(s, pos_);
	auto off = row_offsets(s);
	int selected = off[pos_.row] + pos_.cols[pos_.row];
	for (size_t i = 0; i < anim_.size(); i++) anim_[i].focus.set((int)i == selected && zone_ == Zone::dock ? 1 : 0, now, motion::FOCUS_MS, Ease::ease_out);
	if (pointing_) return;           // the row stays where it is under the pointer
	for (int r = 0; r < (int)s.size(); r++) {
		RowView &v = rows_[r];
		if (v.anchor == pos_.cols[r]) continue;
		v.fast = now - v.last_step < FAST_STEP_MS;
		v.last_step = now;
		v.anchor = pos_.cols[r];
		// a held key: short linear steps that run into one glide; otherwise the usual ease-out
		if (v.fast) v.offset.set(target_offset(r, v.anchor), now, 150, Ease::linear);
		else v.offset.set(target_offset(r, v.anchor), now, motion::SCROLL_MS, Ease::scroll);
	}
}

int Home::selected_index () const {
	auto s = sizes();
	if (s.empty()) return -1;
	auto at = clamp_position(s, pos_);
	int i = row_offsets(s)[at.row] + at.cols[at.row];
	return i < (int)items_.size() ? i : -1;
}

// ---------- moving a tile ----------

std::string Home::focus_mark () const {
	std::string m;
	auto add = [&m] (int v) { m += std::to_string(v) + ' '; };
	add((int)zone_);
	add(pos_.row);
	for (int c : pos_.cols) add(c);
	for (int v : {weather_day_, cal_.offset, cal_.month, cal_.scroll, news_sel_, lift_btn_}) add(v);
	for (bool b : {cal_.month_mode, cal_.head, lifting_, ar_.on}) add(b);
	if (ar_.on) {
		add((int)ar_.id);
		for (auto &c : ar_.now) for (int v : {c.second.x, c.second.y, c.second.w, c.second.h}) add(v);
	}
	return m;
}

// The tiles that can be moved: all but the update's and the launcher's settings, which end the row, in place
int Home::movable_count () const {
	int n = 0;
	for (auto &t : items_) if (t.key != "settings" && t.key != "update") n++;
	return n;
}

std::vector<std::string> Home::lift_buttons () const {
	std::vector<std::string> b;
	if (lift_close_) b.push_back("close");
	b.push_back("hide");
	if (lift_trash_) b.push_back("trash");
	return b;
}

void Home::lift (bool can_uninstall, bool can_close, double now) {
	int i = selected_index();
	if (i < 0 || i >= movable_count()) return;
	lifting_ = true;
	lift_trash_ = can_uninstall;
	lift_close_ = can_close;
	lift_button_bounds_.clear();
	edge_dir_ = 0;
	lift_btn_ = -1;
	lift_original_ = items_;
	lift_original_index_ = i;
	lift_.set(1, now, motion::FOCUS_MS, Ease::ease_out);
	board_dirty_ = true;
}

void Home::end_lift (double now) {
	if (!lifting_) return;
	lifting_ = false;
	lift_btn_ = -1;
	lift_.set(0, now, motion::FOCUS_MS, Ease::ease_out);
}

bool Home::lift_key (int sc, double now) {
	auto s = sizes();
	int i = selected_index();
	auto buttons = lift_buttons();
	if (sc == SDL_SCANCODE_RETURN || sc == SDL_SCANCODE_KP_ENTER) return true;       // on its release (key_up)
	if (sc == SDL_SCANCODE_WEBOS_BACK || sc == SDL_SCANCODE_ESCAPE) {
		// put it back where it was
		items_ = lift_original_;
		anim_.assign(items_.size(), TileAnim());
		pos_.cols[pos_.row] = lift_original_index_ - row_offsets(s)[pos_.row];
		for (size_t k = 0; k < anim_.size(); k++) anim_[k].focus.jump((int)k == lift_original_index_ ? 1 : 0);
		end_lift(now);
		moved(now);
		return true;
	}
	if (lift_btn_ >= 0) {
		if (sc == SDL_SCANCODE_LEFT) lift_btn_ = std::max(0, lift_btn_ - 1);
		else if (sc == SDL_SCANCODE_RIGHT) lift_btn_ = std::min((int)buttons.size() - 1, lift_btn_ + 1);
		else if (sc == SDL_SCANCODE_DOWN) lift_btn_ = -1;
		return true;
	}
	if (sc == SDL_SCANCODE_UP) { lift_btn_ = 0; return true; }
	int to = sc == SDL_SCANCODE_LEFT ? i - 1 : sc == SDL_SCANCODE_RIGHT ? i + 1 : -2;
	if (to == -2 || to < 0 || to >= movable_count()) return true;
	// the tile changes places with its neighbour; both glide to their new places
	int step = tile_size() + tile_gap();
	std::swap(items_[i], items_[to]);
	std::swap(anim_[i], anim_[to]);
	anim_[to].slide.jump((i - to) * step);
	anim_[to].slide.set(0, now, 200, Ease::tile);
	anim_[i].slide.jump((to - i) * step);
	anim_[i].slide.set(0, now, 200, Ease::tile);
	pos_.cols[pos_.row] = to - row_offsets(s)[pos_.row];
	moved(now);
	return true;
}

void Home::lift_ok (double now) {
	int i = selected_index();
	if (i < 0) return;
	std::string key = items_[i].key;
	auto buttons = lift_buttons();
	if (lift_btn_ >= 0 && lift_btn_ < (int)buttons.size()) {
		const std::string b = buttons[lift_btn_];
		// the order as it was, then the button's own action
		items_ = lift_original_;
		anim_.assign(items_.size(), TileAnim());
		end_lift(now);
		pos_.cols[pos_.row] = lift_original_index_ - row_offsets(sizes())[pos_.row];
		anim_[lift_original_index_].focus.jump(1);
		moved(now);
		if (b == "close" && on_force_close) on_force_close(key);
		if (b == "hide" && on_hide) on_hide(key);
		if (b == "trash" && on_uninstall) on_uninstall(key);
		return;
	}
	end_lift(now);
	std::vector<std::string> keys;
	for (auto &t : items_) keys.push_back(t.key);
	if (on_reorder) on_reorder(keys);
}

bool Home::key_up (int sc, double now) {
	if (ar_.on) return true;          // the edit mode acts on the press
	if (sc != SDL_SCANCODE_RETURN && sc != SDL_SCANCODE_KP_ENTER) return false;
	if (!ok_armed_ || ok_pointer_) return false;          // a release without its press (the OK that closed a screen)
	ok_armed_ = false;
	if (lifting_) { if (!ok_fired_) lift_ok(now); return true; }
	if (zone_ != Zone::dock) { if (!ok_fired_) card_ok(now); return true; }
	int i = selected_index();
	if (!ok_fired_ && zone_ == Zone::dock && on_activate && i >= 0) on_activate(items_[i]);
	return true;
}

bool Home::key (int sc, bool repeat, double now) {
	used_ = true;
	if (ar_.on) return arrange_key(sc, repeat, now);
	auto s = sizes();
	if (s.empty() || items_.empty()) return false;
	pointing_ = false;
	edge_dir_ = 0;
	if (lifting_) {
		if ((sc == SDL_SCANCODE_RETURN || sc == SDL_SCANCODE_KP_ENTER) && !repeat && !ok_armed_) { ok_armed_ = true; ok_fired_ = false; ok_pointer_ = false; ok_down_at_ = now; }
		return lift_key(sc, now);
	}
	// any key may change the cards; only moving along the row leaves them as they are (put back below)
	bool was_dirty = board_dirty_;
	board_dirty_ = true;
	bool left = sc == SDL_SCANCODE_LEFT, right = sc == SDL_SCANCODE_RIGHT, up = sc == SDL_SCANCODE_UP, down = sc == SDL_SCANCODE_DOWN;
	bool back = sc == SDL_SCANCODE_WEBOS_BACK || sc == SDL_SCANCODE_ESCAPE, ok = sc == SDL_SCANCODE_RETURN || sc == SDL_SCANCODE_KP_ENTER;
	// OK on a widget, as on a tile: acted on when let go (card_ok), or after a hold its edit mode opens (tick)
	if (ok && !detail_ && zone_card()) {
		if (!repeat && !ok_armed_) { ok_armed_ = true; ok_fired_ = false; ok_pointer_ = false; press_card_.reset(); ok_down_at_ = now; }
		return true;
	}
	if (zone_ == Zone::weather && card_on(CardId::weather) && board_.weatherFocus) {
		// ← → choose the day; past the first or the last day they go on to the card beside
		int days = weather_days();
		int day = std::min(weather_day_, std::max(0, days - 1));
		if (left) { if (day > 0) weather_day_ = day - 1; else leave_side(CardId::weather, -1, now); }
		else if (right) { if (day < days - 1) weather_day_ = day + 1; else leave_side(CardId::weather, 1, now); }
		else if (up) enter_above(CardId::weather, now);
		else if (down) leave_down(CardId::weather, now);
		else if (back) set_zone(Zone::dock, now);
		else if (ok) weather_day_ = 0;
		else return false;
		return true;
	}
	if (detail_) {
		// the headline over the screen: OK or Back closes it
		if (ok || back) detail_.reset();
		return true;
	}
	if (zone_ == Zone::news && card_on(CardId::news)) return news_key(left, right, up, down, back, ok, now);
	if (zone_ == Zone::calendar && card_on(CardId::calendar)) {
		if (calendar_key(left, right, up, down, back, ok, now)) return true;
		return false;
	}
	// the clock, the quote and the weather without its hours: nothing to choose on them, only OK on the clock (the sleep timer:
	// card_ok) and holding OK (their edit mode)
	if (zone_ == Zone::clock || (zone_ == Zone::quote && card_on(CardId::quote)) || (zone_ == Zone::weather && card_on(CardId::weather))) {
		CardId id = zone_ == Zone::clock ? CardId::clock : zone_ == Zone::quote ? CardId::quote : CardId::weather;
		if (left || right) leave_side(id, left ? -1 : 1, now);
		else if (up) enter_above(id, now);
		else if (down) leave_down(id, now);
		else if (back) set_zone(Zone::dock, now);
		else return false;
		return true;
	}
	if (zone_ != Zone::dock) set_zone(Zone::dock, now);         // a card that went away
	// Up from the top row climbs to the card above the selected tile
	if (up && clamp_position(s, pos_).row == 0) {
		BoardLayout l = layout();
		if (enter(entry_card(l, column_at(l, (int)selected_tile_x())), now)) return true;
	}
	board_dirty_ = was_dirty || zone_ != Zone::dock;
	if (sc == SDL_SCANCODE_DOWN && clamp_position(s, pos_).row == (int)s.size() - 1 && on_quick) { on_quick(); return true; }
	if (sc == SDL_SCANCODE_LEFT) pos_ = move_position(s, pos_, Dir::left);
	else if (sc == SDL_SCANCODE_RIGHT) pos_ = move_position(s, pos_, Dir::right);
	else if (sc == SDL_SCANCODE_UP) pos_ = move_position(s, pos_, Dir::up);
	else if (sc == SDL_SCANCODE_DOWN) pos_ = move_position(s, pos_, Dir::down);
	else if (sc == SDL_SCANCODE_WEBOS_BACK || sc == SDL_SCANCODE_ESCAPE) pos_ = RowsPosition();     // Back jumps to the first app
	else if (sc == SDL_SCANCODE_RETURN || sc == SDL_SCANCODE_KP_ENTER) {
		// acted on when let go, or after a hold (tick)
		if (!repeat && !ok_armed_) { ok_armed_ = true; ok_fired_ = false; ok_pointer_ = false; ok_down_at_ = now; }
		return true;
	} else return false;
	moved(now);
	return true;
}

int Home::tile_at (float x, float y, int &row) const {
	auto s = sizes();
	auto off = row_offsets(s);
	int ts = tile_size(), step = ts + tile_gap();
	for (int r = 0; r < (int)s.size(); r++) {
		float top = row_top(r);
		if (y < top || y > top + ts + label_area()) continue;
		double total = s[r] * step - tile_gap();
		float x0 = row_x0() + (total <= viewport_w() ? (float)((viewport_w() - total) / 2) : 0) - (float)rows_[r].offset.to;
		int col = (int)std::floor((x - x0 + tile_gap() / 2.0) / step);
		if (col < 0 || col >= s[r]) continue;
		row = r;
		return off[r] + col;
	}
	return -1;
}

namespace {
// Row.tsx: the zone reaches 0.75 of a tile step in from either end of what is shown (and out over the viewport's padding); the
// glide starts after 200 ms (a pointer only passing by does not move the row), 450 px/s where the zone begins, 1500 at the end
const float EDGE_STEPS = 0.75f, EDGE_DELAY_MS = 200, EDGE_SPEED_MIN = 450, EDGE_SPEED_MAX = 1500;
}

void Home::edge_zone (double now) {
	auto s = sizes();
	int ts = tile_size(), step = ts + tile_gap();
	int row = -1, dir = 0;
	float depth = 0;
	for (int r = 0; r < (int)s.size(); r++) {
		float top = row_top(r);
		if (py_ < top || py_ > top + ts + label_area()) continue;
		double total = s[r] * step - tile_gap(), max = total - viewport_w();
		if (max <= 0) break;
		float zone = VIEW_PAD_SIDE + EDGE_STEPS * step, left = row_x0() - VIEW_PAD_SIDE, right = row_x0() + viewport_w() + VIEW_PAD_SIDE;
		double cur = rows_[r].offset.at(now);
		if (px_ < left + zone && cur > 0.5) { dir = -1; depth = 1 - (px_ - left) / zone; }
		else if (px_ > right - zone && cur < max - 0.5) { dir = 1; depth = 1 - (right - px_) / zone; }
		row = r;
		break;
	}
	if (dir != edge_dir_ || row != edge_row_) { edge_since_ = now; edge_last_ = now; }
	edge_dir_ = dir;
	edge_row_ = dir ? row : -1;
	edge_depth_ = std::max(0.f, std::min(1.f, depth));
}

void Home::edge_glide (double now) {
	if (!edge_dir_ || edge_row_ < 0) return;
	if (now - edge_since_ < EDGE_DELAY_MS) { edge_last_ = now; return; }
	auto s = sizes();
	if (edge_row_ >= (int)s.size()) { edge_dir_ = 0; return; }
	int ts = tile_size(), step = ts + tile_gap();
	double max = std::max(0.0, s[edge_row_] * step - tile_gap() - (double)viewport_w());
	RowView &v = rows_[edge_row_];
	double dt = std::min(50.0, now - edge_last_);
	edge_last_ = now;
	double cur = std::min(max, std::max(0.0, v.offset.at(now) + edge_dir_ * (EDGE_SPEED_MIN + (EDGE_SPEED_MAX - EDGE_SPEED_MIN) * edge_depth_) * dt / 1000));
	v.offset.jump(cur);
	// the row stays where it stopped: the keys go on from the tile in its middle
	v.anchor = std::min(s[edge_row_] - 1, std::max(0, (int)std::lround((cur + viewport_w() / 2 - ts / 2.0) / step)));
	// the tile under the resting pointer is the one that grows
	int row = 0, i = tile_at(px_, py_, row);
	if (i >= 0) {
		auto off = row_offsets(s);
		if (pos_.row != row || pos_.cols[row] != i - off[row]) {
			pos_.row = row;
			pos_.cols.resize(2, 0);
			pos_.cols[row] = i - off[row];
			moved(now);
		}
	}
	if (cur <= 0 || cur >= max) edge_dir_ = 0;
}

int Home::lift_button_at (float x, float y) const {
	for (size_t i = 0; i < lift_button_bounds_.size(); i++) {
		const Rect &b = lift_button_bounds_[i];
		if (x >= b.x && x < b.x + b.w && y >= b.y && y < b.y + b.h) return (int)i;
	}
	return -1;
}

void Home::pointer (float x, float y, double now) {
	used_ = true;
	if (ar_.on) return;
	if (lifting_) {
		lift_btn_ = lift_button_at(x, y);
		return;
	}
	px_ = x;
	py_ = y;
	pointing_ = true;
	edge_zone(now);
	int row = 0, i = tile_at(x, y, row);
	if (press_card_ && card_at(x, y) != press_card_) { ok_armed_ = ok_pointer_ = false; press_card_.reset(); }      // off the widget held on
	if (i < 0) {
		if (ok_pointer_ && !press_card_) ok_armed_ = ok_pointer_ = false;
		if (!press_card_) pointer_card(x, y, now);
		return;
	}
	if (zone_ != Zone::dock) set_zone(Zone::dock, now);
	auto off = row_offsets(sizes());
	if (pos_.row == row && pos_.cols[row] == i - off[row]) return;
	if (ok_armed_ && ok_pointer_) ok_armed_ = ok_pointer_ = false;      // held on one tile and moved to another: neither opens nor lifts
	pos_.row = row;
	pos_.cols.resize(2, 0);
	pos_.cols[row] = i - off[row];
	moved(now);
}

void Home::pointer_left () {
	pointing_ = false;
	edge_dir_ = 0;
	if (ok_pointer_) ok_armed_ = ok_pointer_ = false;
	press_card_.reset();
}

// Over a card the pointer gives it the focus, as the keys would (Home.tsx: onHover), and the day or the headline under it is chosen
void Home::pointer_card (float x, float y, double now) {
	if (detail_ || lifting_) return;
	for (auto &col : board_.columns)
		for (auto &c : col.cards) {
			if (x < c.x || x > c.x + c.w || y < c.y || y > c.y + c.h) continue;
			if (c.id == CardId::weather && card_on(CardId::weather)) {
				if (zone_ != Zone::weather) set_zone(Zone::weather, now);
				if (!board_.weatherFocus) return;          // no days on it to choose
				int d = weather_day_at(c, weather_days(), cfg_.cardSize, x, y, board_.custom ? weather_detail_for(c.h, cfg_.cardSize) : cfg_.weather.detail);
				if (d >= 0 && d != weather_day_) { weather_day_ = d; board_dirty_ = true; }
			} else if (c.id == CardId::calendar && card_on(CardId::calendar)) {
				if (zone_ != Zone::calendar) { cal_.set_head(false, now); set_zone(Zone::calendar, now); }
			} else if (c.id == CardId::news && card_on(CardId::news)) {
				if (zone_ != Zone::news) { news_sel_ = news_page_ * news_per_page(); set_zone(Zone::news, now); }
				int n = news_item_at(c, news_ ? &news_->items : nullptr, news_page_, cfg_.cardSize, clock_face(cfg_.clock.font), x, y);
				if (n >= 0 && n != news_sel_) { news_sel_ = n; board_dirty_ = true; }
			} else if (c.id == CardId::clock) {
				if (zone_ != Zone::clock) set_zone(Zone::clock, now);
			} else if (c.id == CardId::quote && card_on(CardId::quote)) {
				if (zone_ != Zone::quote) set_zone(Zone::quote, now);
			}
			return;
		}
}

int Home::weather_days () const {
	if (!weather_) return 0;
	// five on a narrow card: in three columns, or placed by hand narrower than 700 px (as draw_card shows them)
	BoardLayout l = layout();
	auto c = l.card(CardId::weather);
	bool five = l.custom ? c && c->w < 700 : l.narrow;
	return (int)std::min(weather_->daily.size(), (size_t)(five ? 5 : weather_->daily.size()));
}

bool Home::click_card (float x, float y, double now) {
	if (detail_) { detail_.reset(); board_dirty_ = true; return true; }      // a click closes the headline over the screen
	for (auto &col : board_.columns)
		for (auto &c : col.cards) {
			if (x < c.x || x > c.x + c.w || y < c.y || y > c.y + c.h) continue;
			pointer_card(x, y, now);
			board_dirty_ = true;
			if (c.id == CardId::weather && card_on(CardId::weather)) {
				int d = weather_day_at(c, weather_days(), cfg_.cardSize, x, y, board_.custom ? weather_detail_for(c.h, cfg_.cardSize) : cfg_.weather.detail);
				if (d >= 0) weather_day_ = d;
			} else if (c.id == CardId::calendar && card_on(CardId::calendar)) {
				int days = 0, hit = calendar_hit(c, cal_, cfg_.cardSize, x, y, days);
				if (hit == -1 || hit == 1) {
					if (cal_.month_mode) {
						long long wall = wall_now();
						int lo = month_offset_of_day(wall, -CAL_BACK_DAYS), hi = month_offset_of_day(wall, CAL_AHEAD_DAYS);
						int next = std::min(hi, std::max(lo, cal_.month + hit));
						if (next != cal_.month) cal_.set_month(next, now);
					} else cal_.shift_day(hit, now);
				} else if (hit == 2 && days != 0) cal_.shift_day(days, now);
			} else if (c.id == CardId::news && card_on(CardId::news)) {
				int n = news_item_at(c, news_ ? &news_->items : nullptr, news_page_, cfg_.cardSize, clock_face(cfg_.clock.font), x, y);
				if (n >= 0 && news_) { news_sel_ = n; detail_ = news_->items[n]; detail_at_ = now; }
			} else if (c.id == CardId::clock && on_clock) on_clock();
			return true;
		}
	return false;
}

void Home::click (float x, float y, double now) {
	used_ = true;
	// with the pointer up the remote's OK comes as this button: in the edit mode it is OK there too
	if (ar_.on) { arrange_key(SDL_SCANCODE_RETURN, false, now); return; }
	if (lifting_) {
		lift_btn_ = lift_button_at(x, y);
		if (lift_btn_ >= 0) lift_ok(now);
		return;
	}
	int row = 0, i = tile_at(x, y, row);
	if (i < 0) {
		// on a widget, as on a tile: its click when let go, its edit mode when held (any widget, the clock too)
		auto card = detail_ ? std::nullopt : card_at(x, y);
		if (!card) { click_card(x, y, now); return; }
		pointer_card(x, y, now);
		ok_armed_ = true;
		ok_fired_ = false;
		ok_pointer_ = true;
		ok_down_at_ = now;
		press_card_ = card;
		press_x_ = x;
		press_y_ = y;
		return;
	}
	pointer(x, y, now);
	// with the pointer up, the remote's OK comes as this button: held, it lifts the tile as the key does (tick)
	ok_armed_ = true;
	ok_fired_ = false;
	ok_pointer_ = true;
	press_card_.reset();
	ok_down_at_ = now;
}

bool Home::release (float x, float y, double now) {
	if (!ok_armed_ || !ok_pointer_) return false;          // a release without its press, or of the OK key's
	ok_armed_ = false;
	ok_pointer_ = false;
	if (press_card_) {
		// let go on the widget it was pressed on: its click, where it was pressed
		press_card_.reset();
		if (ok_fired_) return false;
		click_card(press_x_, press_y_, now);
		return true;
	}
	if (ok_fired_ || lifting_) return false;               // the hold lifted the tile: its release does nothing
	int row = 0, i = tile_at(x, y, row);
	if (i < 0 || i != selected_index() || zone_ != Zone::dock) return false;      // let go off the tile it was pressed on
	if (on_activate) on_activate(items_[i]);
	(void)now;
	return true;
}

void Home::wheel (int dy, double now) {
	used_ = true;
	if (lifting_) return;
	auto s = sizes();
	if (s.empty()) return;
	int r = pos_.row;
	RowView &v = rows_[r];
	v.anchor = std::min(s[r] - 1, std::max(0, v.anchor + (dy > 0 ? -1 : 1)));
	v.offset.set(target_offset(r, v.anchor), now, motion::SCROLL_MS, Ease::scroll);
}

bool Home::animating (double now) const {
	if (arrange_animating(now)) return true;
	if (edge_dir_) return true;          // gliding, or about to
	for (auto &a : anim_) if (a.focus.moving(now) || a.slide.moving(now)) return true;
	if (lift_.moving(now)) return true;
	for (auto &r : rows_) if (r.offset.moving(now)) return true;
	if (row_dim_.moving(now)) return true;
	for (auto &g : card_grow_) if (g.moving(now)) return true;
	for (auto &f : card_focus_) if (f.moving(now)) return true;
	if (card_on(CardId::calendar) && cal_.animating(now)) return true;
	if (detail_ && now - detail_at_ < 200) return true;
	return lane_drop_.moving(now) || lane_show_.moving(now);
}

Rect Home::tile_frame (float x, float y, float f) const {
	// the frame grows from its bottom edge when focused (.row--dock .tile__frame)
	int ts = tile_size();
	float w = ts * (1 + (float)(motion::FOCUS_SCALE - 1) * f);
	return {x + (ts - w) / 2, y + ts - w, w, w};
}

void Home::draw_tile (const TileModel &m, float x, float y, float f, double now, bool art) {
	const Theme &t = theme_named(cfg_.theme);
	int ts = tile_size();
	float radius = (float)std::lround(layout::TILE_RADIUS * cfg_.iconScale / 100.0);
	if (art) {
		Rect frame = tile_frame(x, y, f);
		float s = frame.w / ts, r = radius * s;
		// the ring layer's dark glow, then the box's own soft shadow
		if (f > 0) gfx::shadow(frame, r, 16 * s, 36 * s, {0, 0, 0, 0.45f * f});
		gfx::shadow(frame, r, 12 * s, 28 * s, {0, 0, 0, 0.4f});
		Color box = tile_box(m, t, f > 0.5f);
		// an input with nothing plugged in: faded (a little less while it has the highlight)
		float group = gfx::alpha_now();
		if (m.dimmed) gfx::set_alpha(group * (0.45f + 0.3f * f));
		if (glass_tile(m) && wp_) { draw_glass_tile(frame, r, *wp_, cfg_, row_look_, row_old_look_, f, wp_->change(now)); box.a = 0; }
		draw_tile_art(m, frame, r, s, ts, cfg_.iconScale, t, box);
		gfx::set_alpha(group);
	}
	// on the home row the ring layer has only its dark glow (.row--dock .tile__ring replaces the white ring)
	if (!cfg_.showLabels) return;
	float label_opacity = cfg_.labelsSelectedOnly ? f : 1;
	if (label_opacity <= 0) return;
	int font = label_font();
	TextStyle st{Face::ui, font, 400, 0};
	float lw = (float)(ts + tile_gap() - 8);
	float line_h = std::round(font * 1.2f);
	// with a note (the device on an input) the name keeps to one line and the note is the second
	std::vector<std::string> lines = m.note.empty() ? text::wrap(m.label, st, (int)lw, 2) : std::vector<std::string>{text::ellipsize(m.label, st, (int)lw), text::ellipsize(m.note, st, (int)lw)};
	Color mixed{t.textSecondary.r + (t.textPrimary.r - t.textSecondary.r) * f, t.textSecondary.g + (t.textPrimary.g - t.textSecondary.g) * f,
		t.textSecondary.b + (t.textPrimary.b - t.textSecondary.b) * f, 1};
	float ly = y + ts + 14;
	for (size_t i = 0; i < lines.size(); i++) {
		const TextLine &l = text::line(lines[i], st);
		float lx = std::round(x + ts / 2.f - l.w / 2.f);
		bool muted = m.dimmed || (i == 1 && !m.note.empty());
		text::draw(lines[i], st, lx, std::round(ly + i * line_h + (line_h - l.h) / 2), muted ? t.textMuted : mixed, label_opacity);
	}
}

static int card_index (CardId id) { return id == CardId::weather ? 0 : id == CardId::calendar ? 1 : id == CardId::news ? 2 : id == CardId::clock ? 3 : 4; }

int Home::live_mask (double now) const {
	// the cards the remote is on, or that are still letting go of it, are drawn every frame over the picture of the board
	int mask = 0;
	for (int i = 0; i < 5; i++) if (card_focus_[i].at(now) > 0 || card_grow_[i].at(now) > 0) mask |= 1 << i;
	// and so are the chosen one of the edit mode and those that glide: the picture of all the rest stays as it is meanwhile (made
	// again at every step, it took 30 ms of each frame on the TV)
	if (ar_.on || arrange_fade_.at(now) > 0) mask |= 1 << card_index(ar_.id);
	if (glide_)
		for (auto &t : card_tw_)
			if (t.second.x.moving(now) || t.second.y.moving(now) || t.second.w.moving(now) || t.second.h.moving(now)) mask |= 1 << card_index(t.first);
	return mask;
}

bool Home::card_resizing (CardId id, double now) const {
	auto t = card_tw_.find(id);
	return glide_ && t != card_tw_.end() && (t->second.w.moving(now) || t->second.h.moving(now));
}

void Home::prepare_board (double now) {
	// lib/pixelshift.ts: a small loop of whole-pixel offsets, one step a minute
	static const int STEPS[8][2] = {{0, 0}, {4, 2}, {8, 0}, {4, -2}, {0, -4}, {-4, -2}, {-8, 0}, {-4, 2}};
	const bool shift_on = pixel_shift();
	long long minute = wall_now() / 60000;
	const int *shift = STEPS[((minute % 8) + 8) % 8];
	shift_x_ = shift_on ? shift[0] : 0;
	shift_y_ = shift_on ? shift[1] : 0;
	int drop = 0;
	board_ = layout(&drop);
	bool lane = !alert_.empty() || !notice_.empty();
	lane_drop_.set(drop, now, LANE_MS, Ease::ease_in_out);
	lane_show_.set(lane ? 1 : 0, now, lane ? LANE_MS : 250, Ease::ease_in_out);
	for (auto &col : board_.columns) for (auto &c : col.cards) { c.x += shift_x_; c.y += shift_y_; }
	// while they are arranged (and back after), the cards glide to their places
	bool gliding = false;
	for (auto &col : board_.columns)
		for (auto &c : col.cards) {
			bool known = card_tw_.count(c.id) > 0;
			CardTween &t = card_tw_[c.id];
			if (!glide_ || !known) { t.x.jump(c.x); t.y.jump(c.y); t.w.jump(c.w); t.h.jump(c.h); continue; }
			const double MS = 260;
			t.x.set(c.x, now, MS, Ease::ease_out); t.y.set(c.y, now, MS, Ease::ease_out);
			t.w.set(c.w, now, MS, Ease::ease_out); t.h.set(c.h, now, MS, Ease::ease_out);
			c.x = (int)std::lround(t.x.at(now)); c.y = (int)std::lround(t.y.at(now));
			c.w = (int)std::lround(t.w.at(now)); c.h = (int)std::lround(t.h.at(now));
			gliding = gliding || t.x.moving(now) || t.y.moving(now) || t.w.moving(now) || t.h.moving(now);
		}
	if (!ar_.on && !gliding) glide_ = false;
	// the plates: one look for all, from the brightest place behind any of them
	std::vector<std::array<int, 4>> rects;
	for (auto &col : board_.columns) for (auto &c : col.cards) rects.push_back({c.x, c.y, c.w, c.h});
	// the row's plate is one of them (the part on the screen)
	std::vector<std::array<int, 4>> row_rects;
	if (auto p = row_plate(now)) {
		float x0 = std::max(0.f, p->x), x1 = std::min(1920.f, p->x + p->w);
		if (x1 > x0) row_rects.push_back({(int)x0, (int)p->y, (int)(x1 - x0), (int)p->h});
	}
	else if (cfg_.iconStyle == "glass") row_rects.push_back({0, (int)row_top(0), 1920, tile_size()});       // the tiles are the plates
	if (cfg_.plates != "none") rects.insert(rects.end(), row_rects.begin(), row_rects.end());
	// (a dimmed wallpaper is that much darker behind them)
	auto seen = [this] (BrightnessMap map) { if (wp_) for (auto &v : map) v *= 1 - wp_->dim(); return map; };
	look_ = plate_look(cfg_.plates, cfg_.theme, wp_ ? seen(wp_->glass().map) : BrightnessMap(), rects);
	old_look_ = plate_look(cfg_.plates, cfg_.theme, wp_ ? seen(wp_->old_glass().map) : BrightnessMap(), rects);
	// with no plates on the cards the row's own is Auto, by what is behind it alone. Glass tiles on no plate
	// have no colour then either, only the glass (Neutral): dark ones looked heavy beside cards with no plate
	std::string row_mode = cfg_.iconStyle == "glass" && !row_plate_on() ? "neutral" : plate_mode_for_popups(cfg_.plates);
	row_look_ = cfg_.plates != "none" ? look_ : plate_look(row_mode, cfg_.theme, wp_ ? seen(wp_->glass().map) : BrightnessMap(), row_rects);
	row_old_look_ = cfg_.plates != "none" ? old_look_ : plate_look(row_mode, cfg_.theme, wp_ ? seen(wp_->old_glass().map) : BrightnessMap(), row_rects);
	// each change of the plates' colour goes to the log, with what it was chosen from
	char why[160];
	snprintf(why, sizeof why, "plates %s: %s %.2f (dim %.2f, brightest %.3f)", cfg_.plates.c_str(), look_.light ? "light" : "dark", look_.bg.a,
		wp_ ? wp_->dim() : 0.f, wp_ ? brightest_of(seen(wp_->glass().map), rects) : -1.f);
	if (why != logged_plates_) { logged_plates_ = why; logf("%s", why); }
}

PlateLook Home::plates_for (const BrightnessMap &map, const Rect *also) const {
	std::vector<std::array<int, 4>> rects;
	for (auto &col : board_.columns) for (auto &c : col.cards) rects.push_back({c.x, c.y, c.w, c.h});
	if (also) rects.push_back({(int)also->x, (int)also->y, (int)also->w, (int)also->h});
	BrightnessMap seen = map;
	if (wp_) for (auto &v : seen) v *= 1 - wp_->dim();     // a dimmed wallpaper is that much darker behind them
	return plate_look(plate_mode_for_popups(cfg_.plates), cfg_.theme, seen, rects);     // the banners always have a plate
}

void Home::draw_card (const BoardCard &c, double now, const std::tm &clock, bool live) {
	Face face = clock_face(cfg_.clock.font);
	int i = card_index(c.id);
	float focus = i >= 0 ? (float)card_focus_[i].at(now) : 0;
	// .weather--focus, .cal--focus, .news--focus: the card grows by 1.02 (its text a little soft meanwhile, as on the web version)
	float grow = i >= 0 ? 1 + 0.02f * (float)card_grow_[i].at(now) : 1;
	if (grow != 1) gfx::set_grow(c.x + c.w / 2.f, c.y + c.h / 2.f, grow);
	// a card drawn live is over the cross-fading pictures of the board: its plate changes with them, not at once
	if (wp_) draw_plate({(float)c.x, (float)c.y, (float)c.w, (float)c.h}, *wp_, cfg_, look_, old_look_, focus, live ? wp_->change(now) : wp_->fade(now));
	// no plate: the cards' words get a shadow (the clock too, over its own: thin digits on white clouds were faint on the TV)
	text::set_halo(cfg_.plates == "none");
	if (c.id == CardId::clock) {
		// placed by hand, the card decides the digits' size and whether the date goes beside the time or under it
		draw_clock(c, clock, cfg_.clock, lang_, h24_, board_.narrow, board_.custom, card_resizing(c.id, now), sleep_);
	} else if (c.id == CardId::weather && weather_) {
		WeatherView v = weather_view(*weather_, cfg_.weather.unit, "", weather_day_);     // no city on the card
		// in three columns the card is narrow: five days, so the names and temperatures keep their room
		if ((board_.custom ? c.w < 700 : board_.narrow) && v.days.size() > 5) v.days.resize(5);
		// placed by hand, the card's height is its detail (a smaller area can leave less room than the setting asks)
		draw_weather(c, v, cfg_.cardSize, face, clock, focus, board_.custom ? weather_detail_for(c.h, cfg_.cardSize) : cfg_.weather.detail);
	} else if (c.id == CardId::calendar)
		draw_calendar(c, cal_, calendar_ ? &*calendar_ : nullptr, cal_loading_, cfg_.cardSize, face, wall_now(), h24_, zone_ == Zone::calendar, focus);
	else if (c.id == CardId::news)
		draw_news(c, news_ ? &news_->items : nullptr, news_loading_, news_page_, news_sel_, zone_ == Zone::news, cfg_.cardSize, face, wall_now());
	else if (c.id == CardId::quote)
		draw_quote(c, quote_ ? &*quote_ : nullptr, quote_loading_, cfg_.cardSize, face);
	text::set_halo(false);
	if (grow != 1) gfx::set_grow(0, 0, 1);
}

// A card as the edit mode shows it: the others faded, the one in hand lifted or shaking at a step it cannot take.
void Home::draw_board_card (const BoardCard &c, double now, const std::tm &clock, bool live) {
	float fade = (float)arrange_fade_.at(now);
	bool chosen = c.id == ar_.id;      // (still while everything comes back after the edit mode)
	if (fade <= 0) { draw_card(c, now, clock, live); return; }
	if (!chosen) gfx::set_alpha(1 - 0.3f * fade);        // the others stay well in sight (0.7)
	float sx = 0, sy = 0;
	double t = (now - nope_at_) / 320;
	if (chosen && t >= 0 && t < 1) {
		float off = 14 * (float)(std::sin(t * M_PI * 2) * (1 - t));
		sx = nope_dx_ * off; sy = nope_dy_ * off;
	}
	bool lifted = ar_.on && chosen && ar_.mode == Arranging::Mode::move;
	if (lifted) gfx::set_grow(c.x + c.w / 2.f, c.y + c.h / 2.f, 1.02f);
	if (sx || sy) gfx::set_shift(sx, sy);
	draw_card(c, now, clock, live);
	if (sx || sy) gfx::set_shift(0, 0);
	if (lifted) gfx::set_grow(0, 0, 1);
	gfx::set_alpha(1);
}

void Home::draw_board (double now, const std::tm &clock) {
	board_dirty_ = false;
	prepare_board(now);
	drawn_live_ = live_mask(now);
	drawn_look_ = look_;
	drawn_old_look_ = old_look_;
	drawn_fade_ = (float)arrange_fade_.at(now);
	for (auto &col : board_.columns)
		for (auto &c : col.cards)
			if (!(drawn_live_ & (1 << card_index(c.id)))) draw_board_card(c, now, clock, false);      // the live ones: draw_live
}

void Home::draw_live (double now, const std::tm &clock) {
	// the chosen one of the edit mode last, over the others
	bool arranged = arrange_fade_.at(now) > 0;
	for (bool top : {false, true})
		for (auto &col : board_.columns)
			for (auto &c : col.cards)
				if ((drawn_live_ & (1 << card_index(c.id))) && (arranged && c.id == ar_.id) == top) draw_board_card(c, now, clock, true);
}

bool Home::board_needed (double now) {
	// while cards are arranged their places are worked out for every frame; the picture only when what is in it changes
	if (ar_.on || glide_) {
		prepare_board(now);
		auto same = [] (const PlateLook &a, const PlateLook &b) {
			auto eq = [] (const Rgba &p, const Rgba &q) { return p.r == q.r && p.g == q.g && p.b == q.b && p.a == q.a; };
			return eq(a.bg, b.bg) && eq(a.focus, b.focus) && a.light == b.light;
		};
		if (!same(look_, drawn_look_) || !same(old_look_, drawn_old_look_)) return true;
	}
	if (board_dirty_ || live_mask(now) != drawn_live_ || (float)arrange_fade_.at(now) != drawn_fade_) return true;
	// a card that moves while it is not drawn live (the calendar settling after the remote left it)
	return card_on(CardId::calendar) && !(drawn_live_ & 2) && cal_.animating(now);
}

void Home::draw_lift (float x, float top_y, double now) {
	// the buttons over the lifted tile: round, with their pictures; the focused one light, its name over it
	float lift = (float)lift_.at(now);
	int ts = tile_size();
	auto buttons = lift_buttons();
	const float B = 76, GAP = 22;
	float total = buttons.size() * B + (buttons.size() - 1) * GAP;
	float by = top_y - LIFT_PX - ts * (float)(motion::FOCUS_SCALE - 1) - 36 - B;
	float bx = std::clamp(std::round(x + ts / 2.f - total / 2), 24.f, 1896.f - total);
	lift_button_bounds_.clear();
	gfx::set_alpha(lift);
	for (size_t k = 0; k < buttons.size(); k++) {
		Rect b{bx + k * (B + GAP), by, B, B};
		lift_button_bounds_.push_back(b);
		bool on = lift_btn_ == (int)k;
		gfx::shadow(b, B / 2, 8, 24, {0, 0, 0, 0.45f});
		gfx::rect(b, B / 2, on ? Color::hex("#F2F2F7") : Color{1, 1, 1, 0.16f});
		if (TexturePtr g = icons::get(join_path(package_dir(), "glyphs/" + buttons[k] + ".png"), 40))
			gfx::image(*g, {b.x + (B - 40) / 2, b.y + (B - 40) / 2, 40, 40}, 1, 0, on ? Color::hex("#111216") : Color{1, 1, 1, 1});
		if (on) {
			std::string name = buttons[k] == "close" ? tr("Close app", "Закрыть приложение")
				: buttons[k] == "trash" ? tr("Uninstall", "Удалить") : tr("Hide from the home screen", "Скрыть с главного экрана");
			TextStyle st{Face::ui, 24, 500, 0};
			const TextLine &l = text::line(name, st);
			text::draw(name, st, std::clamp(std::round(b.x + B / 2 - l.w / 2.f), 16.f, 1904.f - l.w), std::round(b.y - 14 - l.h), {1, 1, 1, 1});
		}
	}
	gfx::set_alpha(1);
}

std::optional<Rect> Home::row_plate (double now) const {
	if (!row_plate_on()) return std::nullopt;
	auto s = sizes();
	if (s.empty()) return std::nullopt;
	int ts = tile_size(), step = ts + tile_gap();
	float pad = (float)row_plate_pad(cfg_.iconScale);
	float left = 1e9f, right = -1e9f;
	for (int r = 0; r < (int)s.size(); r++) {
		// where the row's tiles are drawn (draw_row): centred when they fit, else from the left end, scrolled
		double total = s[r] * step - tile_gap();
		bool fits = total <= viewport_w();
		float x0 = row_x0() + (fits ? (float)((viewport_w() - total) / 2) : 0) - (float)std::round(rows_[r].offset.at(now));
		left = std::min(left, x0);
		right = std::max(right, x0 + (float)total);
	}
	// past the screen's edges it only goes on as far as its rounded end stays out of sight (a smaller picture for the glass)
	float radius = layout::TILE_RADIUS * cfg_.iconScale / 100.f + pad;
	left = std::max(left - pad, -2 * radius);
	right = std::min(right + pad, 1920 + 2 * radius);
	float top = row_top(0) - pad, bottom = row_top((int)s.size() - 1) + ts + label_area() + pad;
	return Rect{std::round(left), std::round(top), std::round(right - left), std::round(bottom - top)};
}

void Home::draw_row (double now) {
	edge_glide(now);          // the row glides under the resting pointer
	auto s = sizes();
	auto off = row_offsets(s);
	int ts = tile_size(), step = ts + tile_gap();
	// moving a tile: the screen above the row darkens, more towards the top
	float lift = (float)lift_.at(now);
	if (lift > 0 && !s.empty()) {
		float bottom = row_top(0) + ts * 0.6f;
		GradientStop stops[] = {{{0, 0, 0, 0.82f}, 0}, {{0, 0, 0, 0.6f}, 0.6f}, {{0, 0, 0, 0}, 1}};
		gfx::gradient({0, 0, 1920, bottom}, 180, stops, 3, lift);
	}
	// the row's plate, as the cards' (their colour, glass and shadow), its corners as round as a tile's and the room round it; it
	// stays while the remote is on the cards (as theirs do), and fades as they do in their edit mode
	if (auto p = row_plate(now); p && wp_) {
		float radius = layout::TILE_RADIUS * cfg_.iconScale / 100.f + (float)row_plate_pad(cfg_.iconScale);
		gfx::set_alpha(1 - 0.3f * (float)arrange_fade_.at(now));
		UserConfig rc = cfg_;
		rc.plates = plate_mode_for_popups(cfg_.plates);      // its own plate with the cards' off (Auto)
		draw_plate(*p, *wp_, rc, row_look_, row_old_look_, 0, wp_->change(now), radius);
		gfx::set_alpha(1);
	}
	for (int r = 0; r < (int)s.size(); r++) {
		float top_y = row_top(r);
		double total = s[r] * step - tile_gap();
		bool fits = total <= viewport_w();
		float x0 = row_x0() + (fits ? (float)((viewport_w() - total) / 2) : 0) - (float)std::round(rows_[r].offset.at(now));
		gfx::push_clip({row_x0() - VIEW_PAD_SIDE, top_y - VIEW_PAD_TOP, viewport_w() + 2 * VIEW_PAD_SIDE, ts + label_area() + VIEW_PAD_TOP + VIEW_PAD_BOTTOM});
		// the row fades to 0.55 while the remote is on the cards
		gfx::set_alpha((1 - (float)(1 - motion::UNFOCUSED_ROW_OPACITY) * (float)row_dim_.at(now)) * (1 - 0.75f * (float)arrange_fade_.at(now)));
		int focused = -1;
		for (int c = 0; c < s[r]; c++) {
			int i = off[r] + c;
			float x = x0 + c * step + (float)anim_[i].slide.at(now);
			if (x + ts < -VIEW_PAD_SIDE || x > 1920 + VIEW_PAD_SIDE) continue;
			float f = (float)anim_[i].focus.at(now);
			if (f > 0.01f && focused < 0) { focused = i; continue; }        // drawn last, above its neighbours
			draw_tile(items_[i], x, top_y, f, now, open_.empty() || items_[i].key != open_);
		}
		float lift = (float)lift_.at(now);
		if (focused >= 0) {
			float fx = x0 + (focused - off[r]) * step + (float)anim_[focused].slide.at(now);
			draw_tile(items_[focused], fx, top_y - std::round(LIFT_PX * lift), (float)anim_[focused].focus.at(now), now, open_.empty() || items_[focused].key != open_);
		}
		gfx::pop_clip();
		gfx::set_alpha(1);
		if (focused >= 0 && lift > 0) draw_lift(x0 + (focused - off[r]) * step + (float)anim_[focused].slide.at(now), top_y, now);
	}
}

int Home::place_of (const std::string &key, double now, float &x, float &y) const {
	auto s = sizes();
	auto off = row_offsets(s);
	int step = tile_size() + tile_gap();
	for (int r = 0; r < (int)s.size(); r++)
		for (int c = 0; c < s[r]; c++) {
			int i = off[r] + c;
			if (items_[i].key != key) continue;
			double total = s[r] * step - tile_gap();       // as in draw_row
			x = row_x0() + (total <= viewport_w() ? (float)((viewport_w() - total) / 2) : 0) - (float)std::round(rows_[r].offset.at(now)) + c * step + (float)anim_[i].slide.at(now);
			y = row_top(r);
			return i;
		}
	return -1;
}

bool Home::in_sight (const std::string &key, double now) const {
	float x, y;
	return !key.empty() && place_of(key, now, x, y) >= 0 && x >= 0 && x + tile_size() <= 1920;
}

void Home::draw_open (double now, float p, float grow) {
	float x, y;
	int i = open_.empty() ? -1 : place_of(open_, now, x, y);
	if (i < 0) return;
	const TileModel &m = items_[i];
	const Theme &t = theme_named(cfg_.theme);
	int ts = tile_size();
	float f = (float)anim_[i].focus.at(now);
	Rect from = tile_frame(x, y, f);
	if (grow != 1) gfx::set_grow(from.x + from.w / 2, from.y + from.h / 2, grow);
	auto mix = [p] (float a, float b) { return a + (b - a) * p; };
	Rect card{mix(from.x, 0), mix(from.y, 0), mix(from.w, 1920), mix(from.h, 1080)};
	float s = from.w / ts, r = (float)std::lround(layout::TILE_RADIUS * cfg_.iconScale / 100.0) * s;
	// round all the way, as on a phone, and square only as it meets the screen's edges
	float radius = mix(r, std::max(r, 44.f)) * std::min(1.f, (1 - p) * 6);
	gfx::set_alpha(m.dimmed ? mix(0.45f + 0.3f * f, 1) : 1);
	// the tile's shadows go as it grows
	if (p < 1) {
		if (f > 0) gfx::shadow(card, radius, 16 * s, 36 * s, {0, 0, 0, 0.45f * f * (1 - p)});
		gfx::shadow(card, radius, 12 * s, 28 * s, {0, 0, 0, 0.4f * (1 - p)});
	}
	// the app's picture fades into the icon on the last half of the way back
	float seen = 0;
	if (open_picture_) {
		float q = std::clamp((p - 0.08f) / 0.42f, 0.f, 1.f);
		seen = q * q * (3 - 2 * q);
	}
	if (seen < 1) {
		Color ground = tile_box(m, t, f > 0.5f);
		bool one = one_colour(m), glass = glass_tile(m);
		if (glass) {
			// the glass as long as it is a tile; a dark card as it grows
			if (p < 0.4f && wp_) draw_glass_tile(card, radius, *wp_, cfg_, row_look_, row_old_look_, f, wp_->change(now));
			ground = t.tileBg.with_alpha(0);
		}
		bool art = !one && !m.imagePath.empty() && icons::get(m.imagePath, (int)(ts * motion::FOCUS_SCALE));
		if (art) icons::ground(m.imagePath, ground);
		else if (!one && !m.color.empty()) ground = Color::hex(m.color.c_str());
		ground.a = glass ? std::min(1.f, p / 0.35f) : mix(ground.a, 1);
		gfx::rect(card, radius, ground);
		// the icon in the middle, twice the tile's size at most: its picture is 130 px, larger it would be a blur
		const float FULL_ICON = 320;
		float side = std::min(mix(from.w, std::max(from.w, FULL_ICON)), std::min(card.w, card.h)), k = side / from.w;
		Rect in{card.x + (card.w - side) / 2, card.y + (card.h - side) / 2, side, side};
		draw_tile_art(m, in, p > 0 ? std::max(radius, r * k * std::min(1.f, p * 4)) : r, s * k, ts, cfg_.iconScale, t, glass ? ground.with_alpha(0) : ground);
		// a white icon would light up the room: a bright card with no picture over it is darker the larger it is
		float light = 0.3f * ground.r + 0.59f * ground.g + 0.11f * ground.b, dark = p * (1 - seen) * (1 - std::min(1.f, 0.72f / std::max(light, 0.01f)));
		if (dark > 0) gfx::rect(card, radius, {0, 0, 0, dark});
	}
	if (open_picture_) {
		// its middle at first, as the tile is square; all of it at full size
		const Texture &pic = *open_picture_;
		float fit = std::max(card.w / pic.w, card.h / pic.h), pw = card.w / fit, ph = card.h / fit;
		gfx::image(pic, card, seen, radius, {1, 1, 1, 1}, 1, {(pic.w - pw) / 2, (pic.h - ph) / 2, pw, ph});
	}
	if (grow != 1) gfx::set_grow(0, 0, 1);
	gfx::set_alpha(1);
}

// The line over the row: the restart first (red), then the new version (green, its dimmer note after it); no plate of its own, the
// words over the wallpaper with a soft shadow, from the left end of the row. Not while a tile is being moved.
void Home::draw_lane (double now) {
	if (!alert_.empty() || !notice_.empty()) { lane_alert_ = alert_; lane_notice_ = notice_; lane_note_ = notice_note_; }   // kept while it fades out
	float show = (float)lane_show_.at(now);
	if (show <= 0.01f || lifting_ || ar_.on) return;
	TextStyle st{Face::ui, 22, 500, 0}, note_st{Face::ui, 22, 400, 0};
	const float ICON = 32, ICON_GAP = 12, ITEM_GAP = 34;
	float focus_top = row_top(0) - tile_size() * (float)(motion::FOCUS_SCALE - 1);
	float y = std::round(focus_top - LANE_BELOW - LANE_H);
	float x = row_x0(), right = row_x0() + viewport_w();
	gfx::set_alpha(show);
	auto item = [&] (const std::string &raw, const std::string &note, bool alert) {
		if (raw.empty() || right - x < ICON + ICON_GAP + 80) return;
		NoticeKind kind = alert ? NoticeKind::restart : NoticeKind::update;
		round_icon({x, y + (LANE_H - ICON) / 2, ICON, ICON}, notice_color(kind), notice_glyph(kind));
		x += ICON + ICON_GAP;
		std::string s = text::ellipsize(raw, st, (int)(right - x));
		const TextLine &l = text::line(s, st);
		float ty = std::round(y + (LANE_H - l.h) / 2);
		text::draw_shadow(s, st, x, ty, 1, 10, {0, 0, 0, 0.55f});
		text::draw(s, st, x, ty, {1, 1, 1, 0.88f});
		x += l.w;
		if (!note.empty()) {
			std::string n = " " + note;
			const TextLine &nl = text::line(n, note_st);
			if (x + nl.w <= right) {
				text::draw_shadow(n, note_st, x, ty, 1, 10, {0, 0, 0, 0.55f});
				text::draw(n, note_st, x, ty, {1, 1, 1, 0.55f});
				x += nl.w;
			}
		}
		x += ITEM_GAP;
	};
	item(lane_alert_, "", true);
	item(lane_notice_, lane_note_, false);
	gfx::set_alpha(1);
}

void Home::draw_overlay (double now) {
	draw_lane(now);
	draw_arrange(now);
	if (detail_) draw_news_detail(*detail_, clock_face(cfg_.clock.font), wall_now(), (float)ease(Ease::ease_out, std::min(1.0, (now - detail_at_) / 200)));
}


// ---------- the remote's edit mode of the widgets ----------

Area Home::current_area () const {
	return widget_area(focus_top({cfg_.iconScale, cfg_.bottomMargin, cfg_.showLabels, cfg_.rows, row_plate_on()}, (int)items_.size()));
}

CardSizes Home::current_sizes () const {
	if (ar_.on) return ar_.sizes;
	CardSizes s;
	s.clock = {cfg_.clock.size, cfg_.clock.showDate, cfg_.clock.dateSize, !h24_ && cfg_.clock.showPeriod};
	s.weatherDetail = cfg_.weather.detail;
	s.cardSize = cfg_.cardSize;
	return s;
}

Area Home::saved_area () const {
	Area a;
	a.y = cfg_.layout.areaY;
	a.h = cfg_.layout.areaH;
	return a;
}

Placement Home::saved_placement () const {
	Placement p;
	for (auto &c : cfg_.layout.cards)
		if (auto id = card_named(c.first)) p[*id] = {c.second[0], c.second[1], c.second[2], c.second[3]};
	return p;
}

std::optional<UserConfig> Home::place_new_cards (const UserConfig &old) const {
	if (!cfg_.layout.custom || !old.layout.custom) return std::nullopt;
	// (as the settings say: the weather has nothing to show yet when it is turned on)
	std::vector<CardId> stay{CardId::clock}, fresh;
	auto sort = [&] (CardId id, bool was, bool is) { if (is) (was ? stay : fresh).push_back(id); };
	sort(CardId::weather, old.weather.on, cfg_.weather.on);
	sort(CardId::calendar, old.calendar.on, cfg_.calendar.on);
	sort(CardId::news, old.news.on, cfg_.news.on);
	sort(CardId::quote, old.quote.on, cfg_.quote.on);
	if (fresh.empty()) return std::nullopt;

	const Area a = current_area(), was = saved_area();
	const Placement saved = saved_placement();
	CardSizes s = current_sizes();
	Placement p = resolve(saved, was, stay, a, s);
	const int top = board_top({cfg_.iconScale, cfg_.bottomMargin, cfg_.showLabels, cfg_.rows, row_plate_on()}, (int)items_.size());
	for (CardId id : fresh) {
		// where it stood before it was turned off, if that is still free
		if (saved.count(id)) {
			Placement back = p;
			back[id] = resolve({{id, saved.at(id)}}, was, {id}, a, s).at(id);
			if (valid(back, a)) { p = back; continue; }
		}
		Cards on;
		on.weather = id == CardId::weather || p.count(CardId::weather);
		on.calendar = id == CardId::calendar || p.count(CardId::calendar);
		on.news = id == CardId::news || p.count(CardId::news);
		on.quote = id == CardId::quote || p.count(CardId::quote);
		on.clock = s.clock;
		on.weatherDetail = s.weatherDetail;
		on.cardSize = s.cardSize;
		Added r = add_card(p, id, placement_of(board_layout(on, top), a), a, s);
		p = r.placement;
		s.weatherDetail = r.weatherDetail;
	}
	UserConfig next = cfg_;
	// (the places kept for the widgets that are off, on this area too)
	for (auto &c : saved) if (!p.count(c.first)) p[c.first] = resolve({c}, was, {c.first}, a, s).at(c.first);
	next.layout.areaY = a.y;
	next.layout.areaH = a.h;
	for (auto &c : p) next.layout.cards[card_name(c.first)] = {c.second.x, c.second.y, c.second.w, c.second.h};
	if (cfg_.weather.on) next.weather.detail = s.weatherDetail;
	return next;
}

void Home::start_arrange (double now, std::optional<CardId> held) {
	if (ar_.on || lifting_) return;
	detail_.reset();
	set_zone(Zone::dock, now);
	Area a = current_area();
	CardSizes s = current_sizes();
	// the widgets where they stand now, placed by hand or by the launcher: both are on the grid already, nothing moves
	Placement p = placement_of(layout(), a);
	if (p.empty()) return;
	if (p.count(CardId::weather)) s.weatherDetail = weather_detail_for(p.at(CardId::weather).h, cfg_.cardSize);
	ar_ = Arranging();
	ar_.on = true;
	ar_.now = p;
	ar_.sizes = s;
	ar_.area = a;
	ar_.id = held && p.count(*held) ? *held : p.begin()->first;
	// held on a widget: that one is in hand already, nothing to choose
	if (held && p.count(*held)) { ar_.mode = Arranging::Mode::move; ar_.picked = ar_.now; ar_.picked_sizes = ar_.sizes; }
	glide_ = true;
	arrange_fade_.set(1, now, 220, Ease::ease_out);
	arrange_moved(now);
	logf("arrange: on, %d widgets", (int)p.size());
}

void Home::end_arrange (double now, bool glide) {
	if (!ar_.on) return;
	// what is in hand goes back where it was picked up; what was put down is saved already
	if (ar_.mode != Arranging::Mode::choose) { ar_.now = ar_.picked; ar_.sizes = ar_.picked_sizes; }
	ar_.on = false;
	glide_ = glide;
	if (glide) arrange_fade_.set(0, now, 220, Ease::ease_out);
	else arrange_fade_.jump(0);
	board_dirty_ = true;
	// the remote stays on the widget that was arranged, to go on from there (Home calls wake after this: back to the row)
	enter(ar_.id, now);
	logf("arrange: off");
}

void Home::arrange_moved (double now) {
	(void)now;
	// which ways the chosen widget can step (its arrows dim where it cannot)
	const int dirs[4][2] = {{-1, 0}, {1, 0}, {0, -1}, {0, 1}};
	for (int i = 0; i < 4; i++)
		ar_.can[i] = ar_.mode != Arranging::Mode::move || arrange_step(ar_.now, ar_.id, dirs[i][0], dirs[i][1], ar_.area).has_value();
}

bool Home::arrange_key (int sc, bool repeat, double now) {
	int dx = sc == SDL_SCANCODE_LEFT ? -1 : sc == SDL_SCANCODE_RIGHT ? 1 : 0;
	int dy = sc == SDL_SCANCODE_UP ? -1 : sc == SDL_SCANCODE_DOWN ? 1 : 0;
	bool ok = (sc == SDL_SCANCODE_RETURN || sc == SDL_SCANCODE_KP_ENTER) && !repeat;
	bool back = (sc == SDL_SCANCODE_WEBOS_BACK || sc == SDL_SCANCODE_ESCAPE) && !repeat;
	auto refuse = [&] { nope_at_ = now; nope_dx_ = dx; nope_dy_ = dy; };
	auto put_back = [&] { ar_.now = ar_.picked; ar_.sizes = ar_.picked_sizes; ar_.mode = Arranging::Mode::choose; };
	using Mode = Arranging::Mode;
	if (ar_.mode == Mode::choose) {
		if (dx || dy) { if (auto n = card_toward(ar_.now, ar_.id, dx, dy)) ar_.id = *n; else refuse(); }
		else if (ok) { ar_.mode = Mode::move; ar_.picked = ar_.now; ar_.picked_sizes = ar_.sizes; }
		else if (back) { end_arrange(now, true); return true; }
	} else if (ar_.mode == Mode::move) {
		if (dx || dy) { if (auto m = arrange_step(ar_.now, ar_.id, dx, dy, ar_.area)) ar_.now = *m; else refuse(); }
		else if (ok) ar_.mode = Mode::size;
		else if (back) { put_back(); end_arrange(now, true); return true; }
	} else {
		if (dx || dy) {
			Resized r = arrange_resize(ar_.now, ar_.id, dx, dy, ar_.area, ar_.sizes);
			if (r.placement) { ar_.now = *r.placement; ar_.sizes = r.sizes; } else refuse();
		} else if (ok) {
			// put down: saved, and the edit mode ends (another widget: OK held on it)
			ar_.mode = Mode::choose;
			if (on_arranged) on_arranged(ar_.now, ar_.area, ar_.sizes);
			end_arrange(now, true);
			return true;
		} else if (back) { put_back(); end_arrange(now, true); return true; }
	}
	arrange_moved(now);
	return true;       // every key belongs to the edit mode while it is on (Home is the app's)
}

bool Home::arrange_animating (double now) const {
	if (arrange_fade_.moving(now) || (now - nope_at_ >= 0 && now - nope_at_ < 320)) return true;
	if (!glide_) return false;
	for (auto &t : card_tw_) if (t.second.x.moving(now) || t.second.y.moving(now) || t.second.w.moving(now) || t.second.h.moving(now)) return true;
	return false;
}

void Home::draw_arrange (double now) {
	float fade = (float)arrange_fade_.at(now);
	if (!ar_.on || fade <= 0) return;
	const BoardCard *card = nullptr;
	for (auto &col : board_.columns) for (auto &c : col.cards) if (c.id == ar_.id) card = &c;
	gfx::set_alpha(fade);
	if (card) {
		Rect r{(float)card->x, (float)card->y, (float)card->w, (float)card->h};
		if (ar_.mode == Arranging::Mode::move) {
			// lifted by 1.02, as the card is drawn; round buttons with a chevron on the middle of each edge
			r = {r.x - r.w * 0.01f, r.y - r.h * 0.01f, r.w * 1.02f, r.h * 1.02f};
			const float B = 76;
			struct Arrow { float x, y; const char *glyph; };
			Arrow arrows[4] = {{r.x - B / 2, r.y + r.h / 2 - B / 2, "chev-left"}, {r.x + r.w - B / 2, r.y + r.h / 2 - B / 2, "chev-right"},
				{r.x + r.w / 2 - B / 2, r.y - B / 2, "chev-up"}, {r.x + r.w / 2 - B / 2, r.y + r.h - B / 2, "chev-down"}};
			for (int i = 0; i < 4; i++) {
				Rect b{std::round(arrows[i].x), std::round(arrows[i].y), B, B};
				gfx::set_alpha(fade * (ar_.can[i] ? 1 : 0.3f));
				gfx::shadow(b, B / 2, 10, 30, {0, 0, 0, 0.3f});
				gfx::rect(b, B / 2, {0.08f, 0.07f, 0.12f, 0.62f});
				gfx::ring({b.x + 1.5f, b.y + 1.5f, B - 3, B - 3}, B / 2 - 1.5f, 1.5f, {1, 1, 1, 0.22f});
				if (TexturePtr g = icons::get(join_path(package_dir(), std::string("glyphs/") + arrows[i].glyph + ".png"), 40))
					gfx::image(*g, {b.x + (B - 40) / 2, b.y + (B - 40) / 2, 40, 40}, 1, 0, {1, 1, 1, 1});
			}
			gfx::set_alpha(fade);
		} else if (ar_.mode == Arranging::Mode::size) {
			// sizing: at each corner a short thick curve 10 px out from the card, on a curve as round as the card's own (Android)
			const float OUT = 10, W = 8, CR = CARD_RADIUS, R = CR + OUT;
			const float e = CR - R * 0.2588f;      // where the middle 60° of the corner's curve ends, from the card's corner
			const Color white{1, 1, 1, 0.92f};
			Rect frame{r.x - OUT + W / 2, r.y - OUT + W / 2, r.w + 2 * OUT - W, r.h + 2 * OUT - W};
			float box = e + OUT + W + 2;
			Rect clips[4] = {{r.x - OUT - W - 2, r.y - OUT - W - 2, box, box}, {r.x + r.w - e, r.y - OUT - W - 2, box, box},
				{r.x - OUT - W - 2, r.y + r.h - e, box, box}, {r.x + r.w - e, r.y + r.h - e, box, box}};
			float c15 = R * 0.9659f, s15 = R * 0.2588f;
			for (int i = 0; i < 4; i++) {
				bool right = i == 1 || i == 3, bottom = i >= 2;
				gfx::push_clip(clips[i]);
				gfx::ring(frame, CR + OUT - W / 2, W, white);
				gfx::pop_clip();
				// round ends
				float cx = right ? r.x + r.w - CR : r.x + CR, cy = bottom ? r.y + r.h - CR : r.y + CR;
				float sx = right ? 1 : -1, sy = bottom ? 1 : -1;
				float ends[2][2] = {{cx + sx * c15, cy + sy * s15}, {cx + sx * s15, cy + sy * c15}};
				for (auto &p : ends) gfx::rect({p[0] - W / 2, p[1] - W / 2, W, W}, W / 2, white);
			}
		}
	}
	// the hint: three lines, what each key does now
	struct Line { std::string what, key; bool glyph; };
	std::vector<Line> lines;
	if (ar_.mode == Arranging::Mode::choose) lines = {{tr("Choose", "Выбрать"), "arrows", true}, {tr("Pick up", "Взять"), "OK", false}, {tr("Leave", "Выйти"), "back", true}};
	else if (ar_.mode == Arranging::Mode::move) lines = {{tr("Move", "Двигать"), "arrows", true}, {tr("Size", "Размер"), "OK", false}, {tr("Cancel", "Отменить"), "back", true}};
	else lines = {{tr("Size", "Размер"), "arrows", true}, {tr("Done", "Готово"), "OK", false}, {tr("Cancel", "Отменить"), "back", true}};
	TextStyle st{Face::ui, 26, 400, 0}, ok_st{Face::ui, 20, 600, 0};
	const float PAD_X = 26, PAD_Y = 14, ROW = 58, CHIP_W = 64, CHIP_H = 40, GAP = 40;
	float label_w = 0;
	for (auto &l : lines) label_w = std::max(label_w, (float)text::line(l.what, st).w);
	float w = std::round(PAD_X * 2 + label_w + GAP + CHIP_W), h = PAD_Y * 2 + ROW * lines.size();
	Rect panel{1920 - AREA_SIDE - w, 1080 - 44 - h, w, h};
	gfx::shadow(panel, 32, 20, 50, {0, 0, 0, 0.3f});
	gfx::rect(panel, 32, {0.055f, 0.047f, 0.086f, 0.66f});
	gfx::ring({panel.x + 1.5f, panel.y + 1.5f, panel.w - 3, panel.h - 3}, 30.5f, 1.5f, {1, 1, 1, 0.12f});
	for (size_t i = 0; i < lines.size(); i++) {
		float y = panel.y + PAD_Y + ROW * i;
		if (i) gfx::rect({panel.x + PAD_X, y, panel.w - 2 * PAD_X, 1}, 0, {1, 1, 1, 0.1f});
		const TextLine &tl = text::line(lines[i].what, st);
		text::draw(lines[i].what, st, panel.x + PAD_X, std::round(y + (ROW - tl.h) / 2), {1, 1, 1, 0.86f});
		Rect chip{panel.x + panel.w - PAD_X - CHIP_W, std::round(y + (ROW - CHIP_H) / 2), CHIP_W, CHIP_H};
		gfx::rect(chip, CHIP_H / 2, {1, 1, 1, 0.16f});
		if (lines[i].glyph) {
			if (TexturePtr g = icons::get(join_path(package_dir(), "glyphs/" + lines[i].key + ".png"), 28))
				gfx::image(*g, {chip.x + (CHIP_W - 28) / 2, chip.y + (CHIP_H - 28) / 2, 28, 28}, 1, 0, {1, 1, 1, 1});
		} else {
			const TextLine &kl = text::line(lines[i].key, ok_st);
			text::draw(lines[i].key, ok_st, std::round(chip.x + (CHIP_W - kl.w) / 2), std::round(chip.y + (CHIP_H - kl.h) / 2), {1, 1, 1, 1});
		}
	}
	gfx::set_alpha(1);
}

// The OK of a widget, let go after a short press (held, the edit mode opens instead): what OK did there before.
void Home::card_ok (double now) {
	if (zone_ == Zone::weather) weather_day_ = 0;
	else if (zone_ == Zone::news) news_key(false, false, false, false, false, true, now);
	else if (zone_ == Zone::calendar) calendar_key(false, false, false, false, false, true, now);
	else if (zone_ == Zone::clock && on_clock) on_clock();
	board_dirty_ = true;
}

std::optional<CardId> Home::card_at (float x, float y) const {
	for (auto &col : board_.columns)
		for (auto &c : col.cards)
			if (x >= c.x && x <= c.x + c.w && y >= c.y && y <= c.y + c.h) return c.id;
	return std::nullopt;
}

// the widget the remote is on (none: on the row)
std::optional<CardId> Home::zone_card () const {
	if (zone_ == Zone::weather && card_on(CardId::weather)) return CardId::weather;
	if (zone_ == Zone::news && card_on(CardId::news)) return CardId::news;
	if (zone_ == Zone::calendar && card_on(CardId::calendar)) return CardId::calendar;
	if (zone_ == Zone::clock) return CardId::clock;
	if (zone_ == Zone::quote && card_on(CardId::quote)) return CardId::quote;
	return std::nullopt;
}
