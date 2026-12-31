// Tests of the logic carried over from the web version (1.x), with that version's own cases, so both
// give the same answers.   Run: make test

#include "sys/sound.h"
#include "data/calendar.h"
#include "data/config.h"
#include "data/feeds.h"
#include "data/quote.h"
#include "data/ics.h"
#include <sys/stat.h>
#include <nlohmann/json.hpp>
#include "data/order.h"
#include "data/prefs.h"
#include "data/gallery.h"
#include "data/homemode.h"
#include "data/quick.h"
#include "data/idle_off.h"
#include "data/sleep_timer.h"
#include "data/uninstall.h"
#include "data/update.h"
#include "core/sha256.h"
#include "sys/http.h"
#include "data/rows.h"
#include "sys/fs.h"
#include "sys/luna.h"
#include "data/weather.h"
#include "data/cities.h"
#include "data/inputs.h"
#include "data/storage.h"
#include "data/collection.h"
#include "data/collection_store.h"
#include "data/phone.h"
#include "core/sha256.h"
void run_posted ();
#include "data/sun.h"
#include "i18n/i18n.h"
#include "i18n/dates.h"
#include "ui/boardlayout.h"
#include "ui/plates.h"
#include "ui/arrange.h"
#include "gfx/oldest.h"
#include "ui/saver.h"
#include "ui/deck.h"
#include "ui/passage.h"
#include "gfx/ground.h"
#include "gfx/mono.h"

#include <cmath>

#include <algorithm>
#include <cstdio>
#include <unistd.h>
#include <cstring>
#include <cstdlib>
#include <sstream>
#include <set>
#include <string>
#include <vector>

static int fails = 0, passes = 0;

static std::string show (const std::vector<int> &v) {
	std::ostringstream o;
	o << "[";
	for (size_t i = 0; i < v.size(); i++) o << (i ? "," : "") << v[i];
	return o.str() + "]";
}
static std::string show (const std::vector<std::string> &v) {
	std::string o = "[";
	for (size_t i = 0; i < v.size(); i++) o += (i ? "," : "") + v[i];
	return o + "]";
}
static std::string show (const RowsPosition &p) { return "{" + std::to_string(p.row) + "," + show(p.cols) + "}"; }
static std::string show (const std::string &s) { return s; }
static std::string show (int v) { return std::to_string(v); }
static std::string show (long long v) { return std::to_string(v); }
static std::string show (bool v) { return v ? "true" : "false"; }

template <class A, class B>
static void eq (const A &a, const B &b, const char *msg);
template <class A, class B>
static void eq (const A &a, const B &b, const std::string &msg) { eq(a, b, msg.c_str()); }
template <class A, class B>
static void eq (const A &a, const B &b, const char *msg) {
	std::string x = show(a), y = show(b);
	if (x == y) { passes++; return; }
	fails++;
	printf("FAIL %s: %s != %s\n", msg, x.c_str(), y.c_str());
}

static RowsPosition P (int row, std::vector<int> cols) { RowsPosition p; p.row = row; p.cols = cols; return p; }
using S = std::vector<std::string>;
static std::function<std::string(const std::string &)> ID = [] (const std::string &s) { return s; };

static void rows () {
	eq(split_rows(5, 1), std::vector<int>{5}, "one row takes everything");
	eq(split_rows(5, 2), std::vector<int>{3, 2}, "two rows: the top row gets the extra tile");
	eq(split_rows(4, 2), std::vector<int>{2, 2}, "two rows: an even split");
	eq(split_rows(1, 2), std::vector<int>{1}, "one tile never makes a second row");
	eq(split_rows(0, 2), std::vector<int>{0}, "no tiles");
	eq(row_offsets({3, 2}), std::vector<int>{0, 3}, "where each row starts");
	std::vector<int> sizes{3, 2};
	eq(move_position(sizes, P(0, {2, 0}), Dir::right), P(0, {2, 0}), "right stops at the end of the row");
	eq(move_position(sizes, P(0, {0, 0}), Dir::left), P(0, {0, 0}), "left stops at the start");
	eq(move_position(sizes, P(0, {2, 0}), Dir::down), P(1, {2, 1}), "down keeps the column where there is one");
	eq(move_position(sizes, P(1, {2, 1}), Dir::up), P(0, {1, 1}), "up goes back, to the same column");
	eq(move_position(sizes, P(0, {1, 0}), Dir::up), P(0, {1, 0}), "up on the top row does nothing");
	eq(move_position(sizes, P(1, {0, 0}), Dir::down), P(1, {0, 0}), "down on the last row does nothing");
	eq(move_position({5}, P(0, {2, 0}), Dir::down), P(0, {2}), "with one row, up and down do nothing");
	eq(clamp_position({1}, P(1, {0, 3})), P(0, {0}), "two rows -> one");
	eq(clamp_position({4, 3}, P(0, {9, 9})), P(0, {3, 2}), "columns kept inside their rows");
	eq(move_position({0}, RowsPosition(), Dir::right), P(0, {0}), "an empty row does not break");
}

static void apporder () {
	S A{"a", "b", "c", "d"};
	using O = std::optional<S>;
	eq(visible_apps(A, O(), O(S{}), ID), S{"a", "b", "c", "d"}, "no settings: every app");
	eq(visible_apps(A, O(), O(S{"b"}), ID), S{"a", "c", "d"}, "a hidden app is left out");
	eq(visible_apps(A, O(S{"c", "a"}), O(S{}), ID), S{"c", "a", "b", "d"}, "saved order first");
	eq(visible_apps(A, O(S{"c", "a"}), O(S{"a"}), ID), S{"c", "b", "d"}, "hidden wins over the saved order");
	S withNew = A;
	withNew.push_back("new");
	eq(visible_apps(withNew, O(S{"c", "a"}), O(S{"b"}), ID), S{"c", "a", "d", "new"}, "a new app shows up at the end");
	eq(visible_apps(A, O(S{"gone", "a"}), O(S{}), ID), S{"a", "b", "c", "d"}, "an uninstalled app is ignored");
	eq(visible_apps(A, O(S{"a", "a", "b"}), O(S{}), ID), S{"a", "b", "c", "d"}, "a repeated id is shown once");
	eq(visible_apps(A, O(S{"b", "a"}), O(), ID), S{"b", "a"}, "old settings: only the saved list");
	eq(visible_apps(A, O(), O(), ID), S{"a", "b", "c", "d"}, "old settings with no list: everything");
	eq(hidden_after_upgrade(A, O(S{"b", "a"}), ID), S{"c", "d"}, "old list -> hide-list");
	eq(hidden_after_upgrade(A, O(), ID), S{}, "no old list: nothing hidden");
	eq(toggle_hidden({"a"}, "b"), S{"a", "b"}, "hiding adds");
	eq(toggle_hidden({"a", "b"}, "a"), S{"b"}, "showing takes it off");
}

static void tileorder () {
	using O = std::optional<S>;
	eq(order_tiles(S{"a", "b", "c"}, ID, O()), S{"a", "b", "c"}, "no saved order");
	eq(order_tiles(S{"a", "b", "c"}, ID, O(S{})), S{"a", "b", "c"}, "an empty saved order");
	eq(order_tiles(S{"a", "b", "c", "h1"}, ID, O(S{"h1", "c"})), S{"h1", "c", "a", "b"}, "listed first, the rest after");
	eq(order_tiles(S{"a", "b"}, ID, O(S{"gone", "b", "b", "a"})), S{"b", "a"}, "unknown and repeated keys ignored");
	eq(reslot({"a", "h1", "b", "h2"}, {"b", "a"}), S{"b", "h1", "a", "h2"}, "only the apps swap");
	eq(reslot({"a", "h1", "b", "h2"}, {"h2", "h1"}), S{"a", "h2", "b", "h1"}, "only the inputs swap");
	eq(reslot({"a", "b"}, {"b", "a", "ghost"}), S{"b", "a"}, "keys not on the row are ignored");
	auto u = order_update({"h1", "b", "a"}, {"a", "b"}, {"h1"}, S{"a", "b", "hiddenApp"}, {"h1", "h9"});
	eq(show(u.tileOrder) + show(*u.appIds) + show(u.sourceIds), std::string("[h1,b,a][b,a,hiddenApp][h1,h9]"), "order update keeps the others");
	eq(saved_order({"a", "lg-home", "system-settings"}), S{"a"}, "LG Home and the TV's settings at the end, as at first: not saved, new apps come before them");
	eq(saved_order({"a", "lg-home"}), S{"a"}, "the same with the TV's settings hidden");
	eq(saved_order({"lg-home", "a", "system-settings"}), S{"lg-home", "a"}, "LG Home moved keeps its place");
	eq(saved_order({"a", "system-settings", "lg-home"}), S{"a", "system-settings", "lg-home"}, "the two traded places: both kept");
	eq(order_tiles(S{"a", "new", "lg-home", "system-settings"}, ID, O(S{"a"})), S{"a", "new", "lg-home", "system-settings"}, "an app installed later comes before them");
	eq(*order_update({"lg-home", "b", "a"}, {"a", "b"}, {}, S{"a", "b"}, {}).appIds, S{"b", "a"}, "the launcher's own tiles are not among the apps' ids");
	eq(order_update({"a"}, {"a"}, {}, std::nullopt, {}).appIds.has_value(), false, "old app settings are left alone");
}

static std::vector<int> R (const BoardLayout &l, CardId id) {
	auto c = l.card(id);
	return c ? std::vector<int>{c->x, c->y, c->w, c->h} : std::vector<int>{};
}

static void boardlayout () {
	eq(board_top({80, 50, true, 1}, 14), 77, "one row, 80 % icons: equal space above and below");
	eq(board_top({80, 50, false, 1}, 14) > 77, true, "without the names there is more room");
	eq(board_top({80, 50, true, 2}, 14) < 77, true, "two rows leave less room");
	eq(board_top({80, 50, true, 2}, 1), 77, "two rows with one tile are one row");
	eq(board_top({130, 200, true, 2}, 14), 16, "never closer than 16 px to the top");
	ClockShape clock{160, true, 100, false};
	auto on = [&] (bool w, bool c, bool n, bool q) { Cards x; x.weather = w; x.calendar = c; x.news = n; x.quote = q; x.clock = clock; return x; };
	auto l = board_layout(on(true, true, false, false), 40);
	eq(R(l, CardId::clock), std::vector<int>{200, 40, 880, 200}, "two columns: the clock");
	eq(R(l, CardId::weather), std::vector<int>{200, 280, 880, 440}, "two columns: the weather");
	eq(R(l, CardId::calendar), std::vector<int>{1120, 40, 600, 680}, "two columns: the calendar");
	eq(R(board_layout(on(false, false, false, false), 40), CardId::clock), std::vector<int>{520, 40, 880, 200}, "the clock alone");
	l = board_layout(on(true, true, false, true), 40);
	eq(R(l, CardId::calendar), std::vector<int>{1120, 40, 600, 480}, "with the quote: the calendar above it");
	eq(R(l, CardId::quote), std::vector<int>{1120, 560, 600, 160}, "the quote under the calendar");
	l = board_layout(on(true, true, true, false), 40);
	eq(l.narrow, true, "news and calendar: three columns");
	eq(R(l, CardId::news), std::vector<int>{1280, 40, 560, 680}, "three columns: the news");
	eq(R(l, CardId::calendar), std::vector<int>{680, 40, 560, 680}, "three columns: the calendar");
	l = board_layout(on(true, true, true, true), 40);
	int nc = R(l, CardId::clock)[3];
	eq(nc, 240, "narrow clock: the date under the time, up to whole cells");
	eq(R(l, CardId::weather)[1] + R(l, CardId::weather)[3], 720, "the weather takes the rest");
	eq(narrow_clock_size({220, true, 100, false}), 181, "narrow digits shrink to fit");
	eq(narrow_clock_size({220, true, 100, true}), 157, "narrow digits with AM/PM");
	eq(narrow_clock_size({120, true, 100, false}), 120, "small digits stay");
	eq(clock_height({160, false, 100, false}, true), 200, "narrow without the date");
	eq(R(board_layout(on(false, false, false, true), 40), CardId::quote), std::vector<int>{1120, 40, 600, 680}, "a quote alone takes its column");
	eq(column_at(l, 100), 0, "the column above the icon (left)");
	eq(column_at(l, 960), 1, "the column above the icon (middle)");
	eq(column_at(l, 1900), 2, "the column above the icon (right)");
	eq((int)*entry_card(l, 2), (int)CardId::quote, "the lowest card that can be selected (the quote: OK held on it arranges the widgets)");
	eq(beside_card(l, CardId::weather, 1).has_value() && *beside_card(l, CardId::weather, 1) == CardId::calendar, true, "right of the weather: the calendar");
	eq(beside_card(l, CardId::weather, -1).has_value(), false, "nothing left of the weather");
	eq(column_at(board_layout(on(false, false, false, true), 40), 500), 0, "the clock can be stepped onto (OK held on it arranges the widgets)");
	// the weather's detail: a card as tall as what it shows; only with the hours can it be chosen
	Cards brief = on(true, true, false, false); brief.weatherDetail = 0;
	l = board_layout(brief, 40);
	eq(R(l, CardId::weather), std::vector<int>{200, 280, 880, weather_height(0, 100)}, "brief weather: the now line only, under the clock");
	eq(weather_height(0, 100) == 120 && weather_height(1, 100) == 280 && weather_height(2, 100) == -1 && weather_height(0, 150) == 160, true, "weather heights by detail and text size");
	eq(!l.weatherFocus && entry_card(l, 0).has_value() && *entry_card(l, 0) == CardId::weather, true, "brief weather has no days to choose, yet the remote steps onto it (OK held on it arranges the widgets)");
	eq(next_in_column(l, CardId::clock, 1).has_value() && *next_in_column(l, CardId::clock, 1) == CardId::weather, true, "down from the clock: the brief weather");
	Cards usual = brief; usual.weatherDetail = 1;
	eq(R(board_layout(usual, 40), CardId::weather)[3], 280, "usual weather: with the days");
	eq(board_layout(on(true, true, false, false), 40).weatherFocus, true, "full weather can be chosen");
}

static void row_plate () {
	BoardInput bare{100, 50, true, 1}, plated{100, 50, true, 1, true};
	eq(row_plate_pad(100), 36, "the row's plate: 36 px round the tiles at 100 %");
	eq(focus_top(bare, 10) - focus_top(plated, 10), 18, "the widgets keep their gap from the plate's top, not the focused tile's");
	eq(board_top(plated, 10) < board_top(bare, 10), true, "and the automatic layout goes up for it");
}

// every card's edges on the grid's lines, inside the area, a cell apart
static bool gridded (const Placement &p, const Area &a) {
	for (auto &c : p) {
		const ARect &r = c.second;
		if ((r.x - a.x) % 40 || (r.y - a.y) % 40 || r.w % 40 || r.h % 40) return false;
	}
	return valid(p, a);
}

static void arrange () {
	Area a = widget_area(780);
	eq(std::vector<int>{a.x, a.y, a.w, a.h}, std::vector<int>{80, 50, 1760, 680}, "the widgets' area: as wide as the automatic layout in three columns, as much room above as under");
	Area tall = widget_area(863);
	eq(std::vector<int>{tall.y, tall.h}, std::vector<int>{52, 760}, "with more room over the row: a cell more above and under");
	CardSizes sz;
	// the launcher's own layout is on the grid, for any widgets, clock, weather and row: the edit mode opens on it, nothing moves
	bool same = true, short_ok = true;
	for (int k = 0; k < 16; k++)
		for (int row = 560; row <= 1000; row += 7)
			for (int size = 80; size <= 220; size += 10)
				for (int detail = 0; detail < 3; detail++) {
					Cards c; c.weather = k & 1; c.calendar = k & 2; c.news = k & 4; c.quote = k & 8; c.weatherDetail = detail; c.clock.size = size;
					BoardLayout l = board_layout(c, std::max(BOARD_MIN_TOP, (int)std::lround((row - BOARD_HEIGHT) / 2.0)));
					Area ar = widget_area(row);
					Placement q = placement_of(l, ar);
					if (row < 712) { for (auto &o : q) short_ok = short_ok && inside(o.second, ar) && (o.second.y - ar.y) % 40 == 0; continue; }
					same = same && gridded(q, ar);
					for (auto &o : q) { auto b = l.card(o.first); same = same && o.second == ARect{b->x, b->y, b->w, b->h}; }
				}
	eq(same, true, "the launcher's own layout stands on the grid: nothing shrinks or moves when the edit mode opens");
	eq(short_ok, true, "with too little room for it, made shorter by whole cells");
	Cards on; on.weather = on.calendar = true;
	Placement p = placement_of(board_layout(on, 50), a);
	eq(gridded(p, a), true, "the clock, the weather and the calendar");
	// the calendar into the clock and the weather: they go behind it as one block
	auto left = arrange_step(p, CardId::calendar, -1, 0, a);
	eq(left.has_value(), true, "one card into two: they trade sides");
	eq(left->at(CardId::calendar).x < left->at(CardId::clock).x && left->at(CardId::clock).x == left->at(CardId::weather).x && gridded(*left, a), true, "the calendar left, the clock and the weather together on the right");
	// and back the other way, from either side
	auto back = arrange_step(*left, CardId::calendar, 1, 0, a);
	eq(back && back->at(CardId::calendar).x > back->at(CardId::clock).x, true, "the calendar back to the right");
	auto by_weather = arrange_step(*left, CardId::weather, -1, 0, a);
	eq(by_weather && by_weather->at(CardId::weather).x < by_weather->at(CardId::calendar).x && by_weather->at(CardId::clock).x == by_weather->at(CardId::weather).x, true, "or the weather back to the left, taking the clock with it");
	// free steps, and the edge
	Placement solo{{CardId::clock, {80, 50, 640, 200}}};
	auto r1 = arrange_step(solo, CardId::clock, 1, 0, a);
	eq(r1 && r1->at(CardId::clock) == ARect{120, 50, 640, 200}, true, "a free step: one cell");
	eq(arrange_step(solo, CardId::clock, -1, 0, a).has_value() || arrange_step(solo, CardId::clock, 0, -1, a).has_value(), false, "no step past the area's edge");
	// two widgets one under the other: from anywhere, whole steps bring one right over the other, and the same margins either side
	Placement two{{CardId::clock, {200, 50, 880, 160}}, {CardId::weather, {200, 250, 880, 480}}};
	Placement moved = two;
	int presses = 0;
	while (auto m = arrange_step(moved, CardId::weather, -1, 0, a)) { moved = *m; presses++; }
	eq(presses == 3 && moved.at(CardId::weather).x == 80 && moved.at(CardId::clock) == two.at(CardId::clock), true, "to the edge in whole steps");
	for (int i = 0; i < 3; i++) moved = *arrange_step(moved, CardId::weather, 1, 0, a);
	eq(moved == two, true, "and as many back: where it was, in line with the other");
	// the one in the way trades places when a block cannot go
	Placement trade{{CardId::calendar, {80, 50, 600, 680}}, {CardId::weather, {720, 50, 600, 320}}, {CardId::clock, {1360, 50, 480, 200}}};
	auto t = arrange_step(trade, CardId::calendar, 1, 0, a);
	eq(t.has_value() && gridded(*t, a) && t->at(CardId::calendar).x > t->at(CardId::weather).x, true, "the calendar passes the weather");
	Placement wide{{CardId::calendar, {80, 50, 1000, 680}}, {CardId::news, {1120, 50, 720, 320}}, {CardId::quote, {1120, 410, 720, 320}}};
	auto w2 = arrange_step(wide, CardId::calendar, 1, 0, a);
	eq(w2 && w2->at(CardId::news).x == 80 && w2->at(CardId::quote).x == 80 && w2->at(CardId::calendar).x == 840, true, "a wide card and a column trade sides whole");
	// the clock into the weather, with the long calendar under the clock: nowhere for the weather to go, no step
	Placement stuck{{CardId::clock, {80, 50, 600, 200}}, {CardId::weather, {720, 50, 600, 320}}, {CardId::calendar, {80, 290, 1240, 440}}};
	eq(arrange_step(stuck, CardId::clock, 1, 0, a).has_value(), false, "nowhere for the one in the way: no step");
	// sizes: the weather's detail, then taller by cells
	Placement wp{{CardId::weather, {80, 50, 880, arranged_weather_height(2, 100)}}};
	eq(std::vector<int>{arranged_weather_height(0, 100), arranged_weather_height(1, 100), arranged_weather_height(2, 100)}, std::vector<int>{120, 280, 440}, "the weather's heights: whole cells");
	Resized up = arrange_resize(wp, CardId::weather, 0, -1, a, sz);
	eq(up.placement && up.sizes.weatherDetail == 1 && up.placement->at(CardId::weather).h == 280, true, "shorter weather: the days without the hours");
	Resized brief = arrange_resize(*up.placement, CardId::weather, 0, -1, a, up.sizes);
	eq(brief.placement && brief.sizes.weatherDetail == 0, true, "and the now line only");
	Resized bigger = arrange_resize(wp, CardId::weather, 0, 1, a, sz);
	eq(bigger.placement && bigger.placement->at(CardId::weather).h == 480 && bigger.sizes.weatherDetail == 2, true, "taller than all of it: by a cell");
	Resized back2 = arrange_resize(*bigger.placement, CardId::weather, 0, -1, a, bigger.sizes);
	eq(back2.placement && back2.placement->at(CardId::weather).h == 440, true, "and back to all of it");
	// the clock: a card as any other, by cells both ways (its digits fit it)
	Placement cw{{CardId::clock, {200, 50, 880, 200}}, {CardId::weather, {200, 290, 880, 280}}, {CardId::calendar, {1120, 50, 600, 680}}};
	Resized taller = arrange_resize(cw, CardId::clock, 0, 1, a, sz);
	eq(taller.placement && taller.placement->at(CardId::clock).h == 240 && taller.placement->at(CardId::weather).y == 330 && gridded(*taller.placement, a), true, "a taller clock: the weather under it moves down");
	Resized wider = arrange_resize(cw, CardId::clock, 1, 0, a, sz);
	eq(wider.placement && wider.placement->at(CardId::clock).w == 920 && wider.placement->at(CardId::calendar).x == 1160 && gridded(*wider.placement, a), true, "a wider clock: the calendar beside it moves on");
	Resized narrow = arrange_resize(cw, CardId::clock, -1, 0, a, sz);
	Resized again = arrange_resize(*narrow.placement, CardId::clock, 1, 0, a, sz);
	eq(narrow.placement && again.placement && *again.placement == cw, true, "narrower and back: as it was");
	Placement edge{{CardId::clock, {960, 50, 880, 200}}};
	Resized at_edge = arrange_resize(edge, CardId::clock, 1, 0, a, sz);
	eq(at_edge.placement && at_edge.placement->at(CardId::clock) == ARect{920, 50, 920, 200}, true, "at the area's edge it grows the other way");
	// whatever is pressed, everything stays on the grid, and a card alone in its way goes exactly one cell
	bool all = true, whole = true;
	unsigned seed = 7;
	auto rnd = [&] (int n) { seed = seed * 1103515245u + 12345u; return (int)((seed >> 16) % (unsigned)n); };
	for (int k = 1; k < 16; k++)
		for (int row : {712, 780, 863, 940}) {
			Cards c; c.weather = k & 1; c.calendar = k & 2; c.news = k & 4; c.quote = k & 8;
			Area ar = widget_area(row);
			Placement q = placement_of(board_layout(c, (int)std::lround((row - BOARD_HEIGHT) / 2.0)), ar);
			CardSizes cs;
			for (int n = 0; n < 1500; n++) {
				CardId id = std::next(q.begin(), rnd((int)q.size()))->first;
				int way = rnd(4), dx = way == 0 ? -1 : way == 1 ? 1 : 0, dy = way == 2 ? -1 : way == 3 ? 1 : 0;
				if (rnd(2)) {
					auto m = arrange_step(q, id, dx, dy, ar);
					if (!m) continue;
					int changed = 0;
					for (auto &o : *m) changed += o.second != q.at(o.first);
					if (changed == 1) whole = whole && std::abs(m->at(id).x - q.at(id).x) + std::abs(m->at(id).y - q.at(id).y) == 40;
					q = *m;
				} else {
					Resized m = arrange_resize(q, id, dx, dy, ar, cs);
					if (m.placement) { q = *m.placement; cs = m.sizes; }
				}
				all = all && gridded(q, ar);
			}
		}
	eq(all, true, "thousands of steps and sizes: always on the grid, never closer than a cell");
	eq(whole, true, "and every free step is one whole cell");
	// the remote between cards, and columns for the board
	eq(card_toward(p, CardId::clock, 0, 1).has_value() && *card_toward(p, CardId::clock, 0, 1) == CardId::weather, true, "down from the clock: the weather");
	BoardLayout l = layout_of(p);
	eq((int)l.columns.size() == 2 && l.columns[0].cards.size() == 2 && l.custom, true, "the clock and the weather share a column");
	// what was saved, for another area and other cards
	Placement saved{{CardId::clock, p.at(CardId::clock)}, {CardId::weather, p.at(CardId::weather)}};
	saved[CardId::news] = saved.at(CardId::weather);      // the same place as the weather: it gets another
	Placement res = resolve(saved, a, {CardId::clock, CardId::weather, CardId::news}, a, sz);
	eq(res.size() == 3 && gridded(res, a) && res.at(CardId::weather) == p.at(CardId::weather), true, "a card whose place is taken gets a free one; the others stay");
	Area small = widget_area(660);
	Placement scaled = resolve(p, a, {CardId::clock, CardId::weather, CardId::calendar}, small, sz);
	eq(scaled.size() == 3 && gridded(scaled, small), true, "a smaller area: everything still fits, on its grid");
	eq(weather_detail_for(scaled.at(CardId::weather).h, 100) < 2 && weather_detail_for(440, 100) == 2, true, "the weather shows less where all of it does not fit");
	// saved before the grid was one for all (in pixels, from 48): each edge to its nearest line, a gap stays a gap
	Area was; was.y = 48; was.h = 775;
	CardSizes s115; s115.cardSize = 115;
	Placement old = resolve({{CardId::clock, {120, 89, 880, 174}}, {CardId::weather, {120, 303, 880, 472}}, {CardId::calendar, {1120, 89, 680, 686}}}, was,
		{CardId::clock, CardId::weather, CardId::calendar}, tall, s115);
	eq(old == Placement{{CardId::clock, {120, 92, 880, 160}}, {CardId::weather, {120, 292, 880, 480}}, {CardId::calendar, {1120, 92, 680, 680}}}, true, "a layout saved in pixels goes onto the grid as it stood");
	// a widget turned on in a layout made by hand (add_card)
	auto usual = [&] (const Placement &q, CardId id, const Area &ar, const CardSizes &cs) {
		Cards c;
		c.weather = id == CardId::weather || q.count(CardId::weather); c.calendar = id == CardId::calendar || q.count(CardId::calendar);
		c.news = id == CardId::news || q.count(CardId::news); c.quote = id == CardId::quote || q.count(CardId::quote);
		c.weatherDetail = cs.weatherDetail; c.cardSize = cs.cardSize; c.clock = cs.clock;
		return placement_of(board_layout(c, ar.y), ar);
	};
	auto add = [&] (const Placement &q, CardId id, const Area &ar, const CardSizes &cs) { return add_card(q, id, usual(q, id, ar, cs), ar, cs); };
	Placement room{{CardId::clock, {80, 50, 560, 200}}, {CardId::weather, {80, 290, 560, 440}}};
	Added a1 = add(room, CardId::calendar, a, sz);
	eq(gridded(a1.placement, a) && a1.placement.at(CardId::clock) == room.at(CardId::clock) && a1.placement.at(CardId::weather) == room.at(CardId::weather), true, "a free place: the others stay");
	Placement mid{{CardId::clock, {600, 50, 640, 200}}, {CardId::weather, {600, 290, 640, 440}}};
	Added a2 = add(mid, CardId::calendar, a, sz);
	eq(gridded(a2.placement, a) && a2.placement.at(CardId::clock).w == 640 && a2.placement.at(CardId::weather).w == 640 && a2.placement.at(CardId::calendar).w >= 600, true, "room on both sides, not enough on either: the others move over, their sizes kept");
	Placement tight{{CardId::clock, {80, 50, 1240, 680}}};
	Added a3 = add(tight, CardId::quote, a, sz);
	eq(gridded(a3.placement, a) && a3.placement.at(CardId::clock) == tight.at(CardId::clock) && a3.placement.at(CardId::quote).w == 480, true, "a narrower place: the new one gets smaller, the other stays");
	// no room at all: the calendar gives some of its height, the news stand under it as wide as it is
	Area ua; ua.y = 64; ua.h = 680;
	CardSizes us; us.cardSize = 115; us.clock.size = 150;
	Placement full{{CardId::clock, {120, 64, 1040, 200}}, {CardId::weather, {120, 304, 1040, 440}}, {CardId::calendar, {1240, 64, 560, 680}}};
	Added a4 = add(full, CardId::news, ua, us);
	eq(valid(a4.placement, ua) && a4.placement.at(CardId::clock) == full.at(CardId::clock) && a4.placement.at(CardId::weather) == full.at(CardId::weather), true, "no room: only one gets smaller");
	eq(a4.placement.at(CardId::calendar) == ARect{1240, 64, 560, 360} && a4.placement.at(CardId::news) == ARect{1240, 464, 560, 280}, true, "the calendar shorter, the news under it");
	Added a5 = add(a4.placement, CardId::quote, ua, us);
	eq(valid(a5.placement, ua) && a5.placement.size() == 5 && a5.weatherDetail == 2, true, "and the quote after them, the weather whole");
	// any layout made by hand, any widget: never on another
	bool never = true;
	seed = 11;
	for (int k = 0; k < 16; k++) for (int row : {712, 780, 863}) for (int n = 0; n < 6; n++) {
		Cards c; c.weather = k & 1; c.calendar = k & 2; c.news = k & 4; c.quote = k & 8;
		Area ar = widget_area(row);
		CardSizes cs;
		Placement q = placement_of(board_layout(c, (int)std::lround((row - BOARD_HEIGHT) / 2.0)), ar);
		for (int m = 0; m < 60; m++) {
			CardId id = std::next(q.begin(), rnd((int)q.size()))->first;
			int way = rnd(4), dx = way == 0 ? -1 : way == 1 ? 1 : 0, dy = way == 2 ? -1 : way == 3 ? 1 : 0;
			if (rnd(2)) { if (auto t = arrange_step(q, id, dx, dy, ar)) q = *t; }
			else { Resized t = arrange_resize(q, id, dx, dy, ar, cs); if (t.placement) { q = *t.placement; cs = t.sizes; } }
		}
		for (CardId id : {CardId::weather, CardId::calendar, CardId::news, CardId::quote}) {
			if (q.count(id)) continue;
			Added r = add(q, id, ar, cs);
			q = r.placement;
			cs.weatherDetail = r.weatherDetail;
			never = never && gridded(q, ar) && q.count(id);
		}
	}
	eq(never, true, "hundreds of layouts made by hand: a widget turned on never covers another");
	eq(card_named("weather").has_value() && *card_named("weather") == CardId::weather && !card_named("x"), true, "card names");
}

static void config () {
	UserConfig d = parse_config("");
	eq(d.theme, std::string("dusk"), "defaults: dusk");
	UserConfig f = fresh_config();
	eq(S{f.plates, f.glass ? f.glassKind : "off", std::to_string(f.frost)}, S{"neutral", "liquid", "20"}, "a new install: liquid glass, neutral cards, 20 % frost");
	UserConfig old = parse_config(R"({"theme":"black"})");
	eq(S{old.plates, old.glass ? old.glassKind : "off", std::to_string(old.frost), d.plates, std::to_string(d.frost)}, S{"auto", "frost", "100", "auto", "100"},
		"settings saved before keep the old defaults for what they lack");
	eq(d.hiddenIds.has_value(), true, "defaults: an empty hide-list");
	UserConfig c = parse_config(R"({"theme":"black","iconScale":87,"clock":{"weight":450,"font":"tv","size":999},"appIds":["a"],"wallpaper":{"mode":"pictures","paths":[]}})");
	eq(c.theme, std::string("black"), "the theme is read");
	eq(c.iconScale, 90, "a size snaps to its step");
	eq(c.clock.weight, 200, "an unknown weight is the default");
	eq(c.clock.font, std::string("tv"), "the font is read");
	eq(c.clock.size, 220, "a size is kept inside its range");
	eq(c.hiddenIds.has_value(), false, "old settings (appIds, no hiddenIds) wait to be converted");
	eq(c.wallpaper.mode, std::string("gradient"), "pictures without any picture fall back to the gradient");
	UserConfig w = parse_config(R"({"weather":{"on":true,"city":{"name":"Milano","lat":45.46,"lon":9.19}},"calendar":{"on":true,"sources":["https://x.example/a.ics","bad path"]}})");
	eq(w.weather.on, true, "the weather is on with a city");
	eq((int)w.calendar.sources.size(), 1, "a bad calendar source is dropped");
	eq(parse_config(config_json(w)).weather.city->name, std::string("Milano"), "the settings survive being saved and read again");
	eq(parse_config(config_json(w)).weather.detail == 2 && parse_config(R"({"weather":{"detail":0}})").weather.detail == 0 && parse_config(R"({"weather":{"detail":7}})").weather.detail == 2, true, "weather detail: full at first, kept, nonsense is full");
	{ UserConfig n = parse_config(R"({"plates":"none"})"); eq(n.plates == "none" && parse_config(config_json(n)).plates == "none", true, "no card background is kept"); }
	{ UserConfig n = parse_config(R"({"pointer":false})"); eq(parse_config("").pointer && !n.pointer && !parse_config(config_json(n)).pointer && apply_pref(n, "pointer", Press::ok).pointer, true, "the pointer: on unless turned off, kept off, OK switches it"); }
	{ UserConfig n = parse_config(R"({"navSound":true})"); eq(!parse_config("").navSound && n.navSound && parse_config(config_json(n)).navSound, true, "the navigation sound: off unless turned on, and kept on"); }
	{
		auto s = sound::make_tick();
		int peak = 0;
		for (int v : s) peak = std::max(peak, std::abs(v));
		eq(s.size() == 3064 && s.front() == 0 && std::abs(s.back()) < 40 && peak > 500 && peak < 2000, true, "the tick: 69 ms, soft, from silence to silence");
		eq(sound::loudness(1000) == 1.f && sound::loudness(350) == 1.f && sound::loudness(60) < 0.5f && sound::loudness(200) > sound::loudness(100), true, "quick moves tick softer");
	}
	{ UserConfig n = parse_config(R"({"rowPlate":false})"); eq(parse_config("").rowPlate && !n.rowPlate && !parse_config(config_json(n)).rowPlate, true, "the row's plate: on unless turned off, and kept off"); }
	{
		UserConfig l = parse_config(R"({"layout":{"custom":true,"areaH":677,"cards":{"clock":[64,48,640,184],"weather":[1,2,3],"bogus":[64,48,300,300],"news":[1800,48,400,300]}}})");
		eq(l.layout.custom && l.layout.areaH == 677 && l.layout.areaY == 48 && l.layout.cards.size() == 1 && l.layout.cards.count("clock"), true, "cards placed by hand: only whole ones on the screen");
		UserConfig back = parse_config(config_json(l));
		eq(back.layout.custom && back.layout.cards.at("clock") == std::array<int, 4>{64, 48, 640, 184}, true, "and they are kept");
		eq(parse_config(R"({"layout":{"custom":true,"cards":{}}})").layout.custom, false, "custom with no cards is the automatic layout");
	}
}

static void dates () {
	std::tm t{};
	t.tm_year = 2026 - 1900; t.tm_mon = 9; t.tm_mday = 11; t.tm_wday = 0; t.tm_hour = 15; t.tm_min = 4;
	eq(date_year("en", t), std::string("11 October 2026"), "English date");
	eq(date_year("ru", t), std::string("11 октября 2026"), "Russian date");
	eq(day_name("ru", t), std::string("Воскресенье"), "Russian day");
	eq(date_year("de", t), std::string("11. Oktober 2026"), "German date (Intl)");
	eq(time_parts(t, true).time, std::string("15:04"), "24-hour");
	eq(time_parts(t, false).time + time_parts(t, false).period, std::string("3:04PM"), "12-hour");
	eq(lang_from_tag("pt-BR"), std::string("pt"), "pt-BR -> pt");
	eq(lang_from_tag("zh-Hans-CN"), std::string("zh"), "zh-Hans-CN -> zh");
	eq(lang_from_tag("ar-SA"), std::string("en"), "a language the launcher lacks -> English");
	eq(lang_from_tag("nb-NO") + lang_from_tag("sr-Latn-RS") + lang_from_tag("az-Latn-AZ") + lang_from_tag("lt-LT"), std::string("nosrazlt"), "the TV's tags of the languages added in 2.7.1");
	eq(date_year("lt", t), std::string("2026 m. spalio 11 d."), "Lithuanian date");
	eq(date_year("ca", t), std::string("11 d’octubre del 2026"), "Catalan date");
	eq(date_year("hu", t) + " " + month_name("el", 9), std::string("2026. október 11. Οκτώβριος"), "Hungarian date; a Greek month as a heading");
	for (auto &l : LANG_SETTINGS) if (l != "auto") {
		eq(known_lang(l), true, "dates in " + l);
		eq(lang_name(l) != l, true, "a name for " + l);
		eq(language_name(l, "ru") != l, true, "the name of " + l + " in Russian");
	}
	auto forms = [] (const char *l, std::initializer_list<long> n, const char *noun = "days") {
		set_lang(l);
		std::string out;
		for (long i : n) out += (out.empty() ? "" : ", ") + count(i, "", noun, "", "", "");
		set_lang("en");
		return out;
	};
	eq(forms("lt", {1, 2, 10, 11, 21}), std::string("1 diena, 2 dienos, 10 dienų, 11 dienų, 21 diena"), "Lithuanian numbers");
	eq(forms("lv", {1, 2, 10, 11, 21}, "hours"), std::string("1 stunda, 2 stundas, 10 stundu, 11 stundu, 21 stunda"), "Latvian numbers");
	eq(forms("cs", {1, 3, 5, 21}), std::string("1 den, 3 dny, 5 dní, 21 dní"), "Czech numbers");
	eq(forms("sl", {1, 2, 3, 5, 101}, "hours"), std::string("1 ura, 2 uri, 3 ure, 5 ur, 101 ura"), "Slovenian numbers");
	eq(forms("ro", {1, 2, 19, 20}), std::string("1 zi, 2 zile, 19 zile, 20 de zile"), "Romanian numbers");
	eq(forms("hu", {1, 5}), std::string("1 nap, 5 nap"), "Hungarian numbers");
	auto order = languages_for("ru", "LV");
	eq(order[0] + " " + order[1] + " " + order[2] + " " + order[3], std::string("auto ru lv az"), "the list of languages: the TV's, its country's, then by name");
	eq(languages_for("en", "LT")[2] + languages_for("de", "CH")[2] + languages_for("en", "BR")[2], std::string("ltfrpt"), "the languages of the TV's country");
	eq((int)order.size(), (int)LANG_SETTINGS.size(), "every language once");
}

static std::string A (const PlateLook &l) {
	char b[64];
	snprintf(b, sizeof b, "%d,%d,%d,%.2f", (int)std::lround(l.bg.r * 255), (int)std::lround(l.bg.g * 255), (int)std::lround(l.bg.b * 255), l.bg.a);
	return b;
}

static void plates () {
	eq(plate_look("none", "dusk", {}, {}).bg.a == 0 && plate_mode_for_popups("none") == "auto" && plate_mode_for_popups("dark") == "dark", true, "no plates on the cards; the banners keep the automatic ones");
	std::vector<unsigned char> px(64 * 36 * 4);
	for (int y = 0; y < 36; y++) for (int x = 0; x < 64; x++) { int i = (y * 64 + x) * 4; px[i] = px[i + 1] = px[i + 2] = x < 32 ? 255 : 0; px[i + 3] = 255; }
	auto map = map_from_pixels(px.data());
	eq(std::vector<int>{(int)map.size(), (int)map[0], (int)map[7], (int)map[8], (int)map[15]}, std::vector<int>{144, 1, 1, 0, 0}, "a 16 x 9 grid of brightness");
	std::array<int, 4> clock{200, 40, 880, 184}, weather{200, 264, 880, 462}, calendar{1120, 40, 600, 686};
	eq(region_brightness(map, weather) > 0.8f, true, "the weather is over the bright half");
	eq(region_brightness(map, calendar) == 0.f, true, "the calendar is over the dark half");
	eq(A(look_for(0)), std::string("147,154,189,0.16"), "a dark background gets a light plate");
	eq(A(look_for(1)), std::string("12,18,46,0.55"), "a bright background gets a dark plate");
	eq(A(look_for(0.5f)) + " " + A(look_for(0.34f)) + " " + A(look_for(0.35f)), std::string("12,18,46,0.55 147,154,189,0.16 12,18,46,0.55"), "in between: light or dark, nothing else");
	eq(A(look_for(0.9f, "black")) == A(plate_look("dark", "black", {}, {clock})), true, "auto's dark is Dark's, on any theme");
	eq(look_for(1).focus.r == 1 && look_for(1).focus.a > 0, true, "a dark card in focus lights up");
	eq(A(plate_look("light", "forest", {}, {clock})), std::string("143,166,155,0.16"), "the light plate takes the theme's hue too");
	eq(A(plate_look("auto", "dusk", map, {clock, weather, calendar})), std::string("12,18,46,0.55"), "auto: one bright part makes all dark");
	auto dark_left = map;
	for (int i = 0; i < 144; i++) if (i % 16 < 8) dark_left[i] = 0;
	eq(A(plate_look("auto", "dusk", dark_left, {clock, weather, calendar})), std::string("147,154,189,0.16"), "auto: all over dark, all light");
	eq(A(plate_look("light", "dusk", map, {clock})), std::string("147,154,189,0.16"), "light: always light");
	eq(A(plate_look("dark", "dusk", map, {clock})), std::string("12,18,46,0.55"), "dark: always dark");
	auto black = theme_map("black");
	eq((int)black.size(), 144, "the black theme's grid");
	eq(*std::max_element(black.begin(), black.end()) == 0.f, true, "the black theme is dark everywhere");
	auto dusk = theme_map("dusk");
	eq(dusk[0] < dusk[143], true, "the dusk theme gets brighter towards the bottom right");
	eq(A(plate_look("auto", "dusk", {}, {clock, weather, calendar})), std::string("147,154,189,0.16"), "on the dusk theme the plates are light");
	eq(A(plate_look("neutral", "dusk", {}, {clock, weather, calendar})), std::string("0,0,0,0.00"), "neutral plates have no colour, only the glass");
}

static void weather () {
	auto d = parse_weather(R"({"current":{"temperature_2m":29.4,"weather_code":2,"is_day":1},"daily":{"time":["2026-10-24"],"weather_code":[2],"temperature_2m_max":[31.2],"temperature_2m_min":[25.1]}})", 0, 0, 1000);
	eq(d.has_value() && d->tempC == 29.4 && *d->highC == 31.2 && *d->lowC == 25.1 && d->code == 2 && d->isDay && d->at == 1000, true, "parses a forecast reply");
	eq(parse_weather("not json", 0, 0, 0).has_value(), false, "garbage is not a forecast");
	eq(parse_weather(R"({"current":{}})", 0, 0, 0).has_value(), false, "a reply without a temperature is rejected");
	eq(parse_weather(R"({"current":{"temperature_2m":5,"weather_code":0,"is_day":0}})", 0, 0, 5)->highC.has_value(), false, "missing daily values become null");
	eq((int)parse_cities("nope").size(), 0, "garbage gives no cities");
	auto cities = parse_cities(R"({"results":[{"name":"Pune","latitude":18.5,"longitude":73.8,"admin1":"Maharashtra","country":"India"},{"name":"Nowhere"}]})");
	eq((int)cities.size(), 1, "cities without coordinates are dropped");
	eq(cities[0].name + " / " + cities[0].detail, std::string("Pune / Maharashtra, India"), "city name and detail");
	eq(format_temp(21.6, "c"), std::string("22°"), "celsius rounds");
	eq(format_temp(0, "f"), std::string("32°"), "fahrenheit conversion");
	eq(format_temp(-0.2, "c"), std::string("0°"), "no negative zero");
	eq(format_temp(-2.5, "c"), std::string("-2°"), "halves round up, as Math.round");
	eq(describe(0, true).icon + describe(0, false).icon + describe(95, true).icon + describe(61, true).icon + describe(73, true).icon, std::string("sunmoonstormrainsnow"), "icons");
	// a full 7-day reply, hourly values for two days
	nlohmann::json times = nlohmann::json::array(), temps = nlohmann::json::array(), codes = nlohmann::json::array(), is_day = nlohmann::json::array();
	for (int day = 0; day < 2; day++)
		for (int h = 0; h < 24; h++) {
			char t[32];
			snprintf(t, sizeof t, "2026-10-2%dT%02d:00", 4 + day, h);
			times.push_back(t); temps.push_back(10 + h / 2.0); codes.push_back(h < 6 ? 0 : 2); is_day.push_back(h >= 6 && h < 19 ? 1 : 0);
		}
	nlohmann::json full = {
		{"current", {{"temperature_2m", 19.2}, {"apparent_temperature", 17.8}, {"weather_code", 2}, {"is_day", 1}, {"wind_speed_10m", 3.6}}},
		{"hourly", {{"time", times}, {"temperature_2m", temps}, {"weather_code", codes}, {"is_day", is_day}}},
		{"daily", {{"time", {"2026-10-24", "2026-10-25", "2026-10-26", "2026-10-27", "2026-10-28", "2026-10-29", "2026-10-30"}},
			{"weather_code", {2, 0, 3, 61, 63, 3, 0}}, {"temperature_2m_max", {22.1, 21, 19, 18, 17, 19, 21}}, {"temperature_2m_min", {14, 14, 13, 12, 11, 12, 13}}}}};
	auto f = parse_weather(full.dump(), 40.4, 49.8, 5000);
	eq((int)f->hourly.size(), 16, "every day has 8 points");
	eq(f->hourly[7].hour == 21 && f->hourly[7].tempC == 20.5 && !f->hourly[7].isDay && f->hourly[8].day == 1, true, "one every 3 hours");
	eq((int)f->daily.size(), 7, "seven days are read");
	set_lang("ru");
	auto v = weather_view(*f, "c", "Баку", 0);
	eq(v.temp + "|" + v.text + "|" + v.detail + "|" + v.city, std::string("19°|Переменная облачность|Ощущается как 18° · ветер 4 м/с|Баку"), "the card text, in Russian");
	std::string labels;
	for (auto &h : v.hours) labels += h.label + " ";
	eq(labels, std::string("00:00 03:00 06:00 09:00 12:00 15:00 18:00 21:00 "), "hour labels");
	eq(v.hours[0].icon + v.hours[3].icon + v.hours[7].icon, std::string("moonpartlycmoon"), "night hours get the moon");
	std::string days;
	for (auto &x : v.days) days += x.label + ", ";
	eq(days, std::string("Сегодня, Вс 25, Пн 26, Вт 27, Ср 28, Чт 29, Пт 30, "), "day labels");
	eq(v.days[3].icon + v.days[3].high + v.days[3].low, std::string("rain18°12°"), "a day's icon, high and low");
	auto tomorrow = weather_view(*f, "c", "Баку", 1);
	eq(std::to_string(tomorrow.day) + "|" + tomorrow.dayName + "|" + std::to_string(tomorrow.hours.size()), std::string("1|Воскресенье, 25 октября|8"), "another day: its own name and curve");
	eq(weather_view(*f, "c", "", 99).day, 6, "a day past the forecast is clamped");
	eq(v.dayName, std::string("Сегодня"), "today is called Сегодня");
	eq(weather_view(*f, "f", "", 0).temp, std::string("67°"), "fahrenheit");
	eq(weather_from_json(weather_json(*f))->hourly.size() == f->hourly.size(), true, "the saved reading reads back");
	set_lang("en");
}

static long long at (int y, int m, int d, int h = 0, int mi = 0) {
	std::tm t{};
	t.tm_year = y - 1900; t.tm_mon = m - 1; t.tm_mday = d; t.tm_hour = h; t.tm_min = mi; t.tm_isdst = -1;
	return (long long)mktime(&t) * 1000;
}
static std::string hhmm (long long ms) { std::time_t s = ms / 1000; std::tm t; localtime_r(&s, &t); char b[8]; snprintf(b, sizeof b, "%02d:%02d", t.tm_hour, t.tm_min); return b; }
static std::string ymd (long long ms) { std::time_t s = ms / 1000; std::tm t; localtime_r(&s, &t); char b[16]; snprintf(b, sizeof b, "%04d-%02d-%02d", t.tm_year + 1900, t.tm_mon + 1, t.tm_mday); return b; }

static void calendar () {
	// a fixed zone (UTC+4, no daylight saving), as the web version's test
	setenv("TZ", "Asia/Baku", 1);
	tzset();
	set_lang("ru");
	std::vector<std::string> lines = {
		"BEGIN:VCALENDAR", "VERSION:2.0",
		"BEGIN:VEVENT", "UID:one@x", "DTSTART:20261024T140000Z", "DTEND:20261024T153000Z", "SUMMARY:Тренировка\\, зал", "LOCATION:Улица ", " Нефтчиляр", "BEGIN:VALARM", "TRIGGER:-PT10M", "ACTION:DISPLAY", "END:VALARM", "END:VEVENT",
		"BEGIN:VEVENT", "UID:weekly@x", "DTSTART;TZID=Asia/Baku:20261001T100000", "DTEND;TZID=Asia/Baku:20261001T110000", "RRULE:FREQ=WEEKLY;BYDAY=MO,TH", "EXDATE;TZID=Asia/Baku:20261026T100000", "SUMMARY:Планёрка", "END:VEVENT",
		"BEGIN:VEVENT", "UID:weekly@x", "RECURRENCE-ID;TZID=Asia/Baku:20261029T100000", "DTSTART;TZID=Asia/Baku:20261029T160000", "DTEND;TZID=Asia/Baku:20261029T170000", "SUMMARY:Планёрка (перенос)", "END:VEVENT",
		"BEGIN:VEVENT", "UID:trip@x", "DTSTART;VALUE=DATE:20261027", "DTEND;VALUE=DATE:20261029", "SUMMARY:Командировка", "END:VEVENT",
		"BEGIN:VEVENT", "UID:gone@x", "DTSTART:20261024T100000Z", "DTEND:20261024T110000Z", "STATUS:CANCELLED", "SUMMARY:Отменено", "END:VEVENT",
		"BEGIN:VEVENT", "UID:daily@x", "DTSTART;TZID=Asia/Baku:20261024T080000", "DTEND;TZID=Asia/Baku:20261024T083000", "RRULE:FREQ=DAILY;COUNT=3", "SUMMARY:Зарядка", "END:VEVENT",
		"BEGIN:VEVENT", "UID:monthly@x", "DTSTART;TZID=Asia/Baku:20260901T190000", "DTEND;TZID=Asia/Baku:20260901T200000", "RRULE:FREQ=MONTHLY;BYDAY=2TU", "SUMMARY:Клуб", "END:VEVENT",
		"BEGIN:VEVENT", "UID:bd@x", "DTSTART;VALUE=DATE:20100105", "DTEND;VALUE=DATE:20100106", "RRULE:FREQ=YEARLY", "SUMMARY:День рождения", "END:VEVENT",
		"END:VCALENDAR"};
	std::string feed;
	for (size_t i = 0; i < lines.size(); i++) feed += (i ? "\r\n" : "") + lines[i];
	long long from = at(2026, 10, 20), to = at(2026, 11, 20);
	auto all = expand_ics(feed, from, to);
	auto on = [&] (const std::string &title) {
		std::vector<std::string> out;
		for (auto &e : all) if (e.title == title) out.push_back(ymd(e.start) + " " + hhmm(e.start) + "-" + hhmm(e.end));
		return out;
	};
	eq(on("Тренировка, зал"), S{"2026-10-24 18:00-19:30"}, "UTC time becomes local time; the escaped comma is unescaped");
	std::string place;
	for (auto &e : all) if (e.title == "Тренировка, зал") place = e.place;
	eq(place, std::string("Улица Нефтчиляр"), "a folded line is joined");
	eq(on("Планёрка"), S{"2026-10-22 10:00-11:00", "2026-11-02 10:00-11:00", "2026-11-05 10:00-11:00", "2026-11-09 10:00-11:00", "2026-11-12 10:00-11:00", "2026-11-16 10:00-11:00", "2026-11-19 10:00-11:00"}, "weekly Monday/Thursday without the skipped and the moved");
	eq(on("Планёрка (перенос)"), S{"2026-10-29 16:00-17:00"}, "the moved occurrence at its new time");
	std::string trip;
	for (auto &e : all) if (e.title == "Командировка") trip += ymd(e.start) + " " + ymd(e.end) + (e.allDay ? " allday" : "");
	eq(trip, std::string("2026-10-27 2026-10-29 allday"), "an all-day event spans whole days");
	eq(on("Отменено"), S{}, "cancelled events are left out");
	eq(on("Зарядка"), S{"2026-10-24 08:00-08:30", "2026-10-25 08:00-08:30", "2026-10-26 08:00-08:30"}, "COUNT limits a daily repeat");
	eq(on("Клуб"), S{"2026-11-10 19:00-20:00"}, "monthly on the second Tuesday");
	eq(on("День рождения"), S{}, "a yearly event outside the range");
	std::vector<std::string> jan;
	for (auto &e : expand_ics(feed, at(2027, 1, 1), at(2027, 1, 31))) if (e.title == "День рождения") jan.push_back(ymd(e.start));
	eq(jan, S{"2027-01-05"}, "a yearly all-day event repeats");
	eq((int)expand_ics("garbage", from, to).size(), 0, "garbage gives no events");

	long long now = at(2026, 10, 24, 18, 30);
	std::string named = feed;
	named.replace(named.find("BEGIN:VCALENDAR\r\n"), 17, "BEGIN:VCALENDAR\r\nX-WR-CALNAME:Работа\r\n");
	auto part = parse_calendar(named, "https://example.com/a.ics", "", 0, now);
	auto second = parse_calendar("BEGIN:VCALENDAR\r\nX-WR-CALNAME:Семья\r\nBEGIN:VEVENT\r\nUID:s\r\nDTSTART:20261024T150000Z\r\nDTEND:20261024T160000Z\r\nSUMMARY:Ужин\r\nEND:VEVENT\r\nEND:VCALENDAR", "/media/developer/cals/family.ics", "12-34", 1, now);
	auto data = join_calendars("k", {*part, *second}, now);
	eq(part->source.name + "|" + second->source.name + "|" + std::to_string(data.sources.size()), std::string("Работа|Семья|2"), "calendar names, joined");
	eq(dots_of_day(&data, start_of_day(now, 0)), std::vector<int>{0, 1}, "dots: one per calendar with events that day");
	eq(parse_calendar("<html>nope</html>", "u", "", 0, now).has_value(), false, "not a calendar");
	std::string today;
	for (auto &e : events_of_day(&data, start_of_day(now, 0), now, true)) today += e.time + " " + e.title + " " + e.state + "; ";
	eq(today, std::string("08:00 Зарядка past; 18:00 Тренировка, зал now; 19:00 Ужин next; "), "today: past, now, next");
	eq(events_of_day(&data, start_of_day(now, 0), now, true)[1].note, std::string("сейчас"), "the running event says so");
	auto trip_day = events_of_day(&data, start_of_day(now, 3), now, true);
	eq(trip_day.size() == 1 ? trip_day[0].time + " " + trip_day[0].title : std::string(), std::string("Весь день Командировка"), "all-day events first with Весь день");
	eq((int)events_of_day(&data, start_of_day(now, -1), now, true).size(), 0, "a day without events");
	eq(events_of_day(&data, start_of_day(now, 1), now, true)[0].state, std::string("next"), "a future day is not dimmed");
	eq(relative_day(0) + "|" + relative_day(1) + "|" + relative_day(-1) + "|" + relative_day(5) + "|" + relative_day(-3) + "|" + relative_day(21),
		std::string("Сегодня|Завтра|Вчера|Через 5 дней|3 дня назад|Через 21 день"), "relative day words");
	eq(day_heading(now, 0), std::string("Суббота, 24 октября"), "the day heading");
	{
		std::string was = lang();
		S heads;
		for (const char *l : {"lt", "hu", "en"}) { set_lang(l); heads.push_back(day_heading(now, 0)); }
		set_lang(was);
		eq(heads, S{"Šeštadienis, spalio 24 d.", "Szombat, október 24.", "Saturday, 24 October"}, "a month that follows the day's name keeps its small letter");
	}
	eq(normalize_calendar_url("webcal://calendar.google.com/a b.ics"), std::string("https://calendar.google.com/ab.ics"), "webcal becomes https");
	eq(std::string(valid_calendar_path("/media/developer/cals/a.ics") ? "1" : "0") + (valid_calendar_path("/a/../b") ? "1" : "0") + (valid_calendar_path("/a b; rm") ? "1" : "0"), std::string("100"), "plain paths only");
	auto back = calendar_from_json(calendar_json(data));
	eq(back && back->events.size() == data.events.size() && back->sources[1].name == "Семья", true, "the saved copy reads back");
	set_lang("en");
	unsetenv("TZ");
	tzset();
}

static std::string fixture (const char *name) {
	std::string out;
	read_file(std::string("tests/fixtures/feeds/") + name, out);
	return out;
}

static void feeds () {
	auto g = parse_feed(fixture("google.xml"), 0);
	eq((int)g.size(), 3, "Google News: every item");
	eq(g[0].title + " | " + g[0].source, std::string("Il comune apre tre nuove piste ciclabili | Giornale di Esempio"), "the outlet is taken off the headline");
	eq(g[0].link, std::string("https://news.google.com/rss/articles/AAA111?oc=5"), "link");
	eq(g[0].at == parse_date("Wed, 28 Oct 2026 08:30:00 GMT") && g[0].at == 1793176200000LL, true, "date");
	eq(g[0].summary.find('<') == std::string::npos && g[0].summary.find("Biciclette, la mappa dei percorsi") != std::string::npos, true, "escaped HTML becomes plain text");
	eq(g[1].summary, std::string(""), "a description that only repeats the headline is dropped");
	auto r = parse_feed(fixture("rss-cdata.xml"), 1);
	eq(r[0].title + " | " + r[0].summary + " | " + r[0].source, std::string("Rail operator adds night trains & sleeper cars | New routes start in December. | Example News - World"), "CDATA, the channel's name");
	eq(r[2].at, parse_date("2026-10-28T06:15:00Z"), "dc:date is read");
	auto a = parse_feed(fixture("atom.xml"), 2);
	eq(a[0].title + " | " + a[0].link, std::string("New rules for e-scooters & bikes from Monday | https://tech.example/scooters"), "Atom: the alternate link");
	eq(a[0].at, parse_date("2026-10-28T07:20:00Z"), "Atom: published before updated");
	eq(a[1].link + " | " + std::to_string(a[1].at) + " | " + a[1].summary, std::string("https://tech.example/undated | 0 | Body text."), "Atom: a link without rel, no date, an XHTML body");
	auto rdf = parse_feed(fixture("rdf.xml"), 3);
	eq(std::to_string(rdf.size()) + " | " + rdf[0].title + " | " + rdf[0].source, std::string("1 | Tram line 14 diverted until Sunday | Old Example"), "RSS 1.0 (RDF)");
	eq((int)parse_feed("not a feed", 0).size(), 0, "garbage gives nothing");
	auto ru = parse_feed(decode_text(fixture("cp1251.xml"), ""), 0);
	eq(ru.empty() ? std::string() : ru[0].title, std::string("Трамвай пойдёт по новому маршруту"), "a windows-1251 feed reads right");
	eq(decode_text("ok", "text/plain; charset=x-unknown"), std::string("ok"), "an unknown encoding falls back to UTF-8");
	long long now = parse_date("2026-10-28T09:00:00Z");
	auto all = join_feeds({g, r, a, rdf}, now);
	bool old = false, sorted = true;
	int same = 0;
	for (size_t i = 0; i < all.size(); i++) {
		if (all[i].title.find("Vecchia notizia") == 0) old = true;
		if (all[i].title == "Il comune apre tre nuove piste ciclabili") same++;
		if (i + 1 < all.size() - 1 && all[i].at < all[i + 1].at) sorted = false;
	}
	eq(old, false, "headlines older than two days are left out");
	eq(same, 1, "the same story from two feeds shows once");
	eq(sorted, true, "newest first");
	eq(all.back().title, std::string("A headline without a date"), "headlines without a date come last");
	eq((int)join_feeds({{FeedItem{"Future", "x", "", "", now + 5 * 3600000, 0}}}, now).size(), 0, "a date far in the future is not believed");
	eq(google_news_url("IT", "ru"), std::string("https://news.google.com/rss?hl=it&gl=IT&ceid=IT%3Ait"), "Italy in Russian: the Italian edition");
	eq(google_news_url("UA", "ru"), std::string("https://news.google.com/rss?hl=ru&gl=UA&ceid=UA%3Aru"), "Ukraine in Russian");
	eq(google_news_url("UA", "en"), std::string("https://news.google.com/rss?hl=uk&gl=UA&ceid=UA%3Auk"), "Ukraine in English: its first edition");
	eq(google_news_url("BR", "pt"), std::string("https://news.google.com/rss?hl=pt-BR&gl=BR&ceid=BR%3Apt-419"), "Brazil in Portuguese");
	eq(google_news_url("XX", "en"), std::string("https://news.google.com/rss?hl=en-US&gl=US&ceid=US%3Aen"), "an unknown country is the United States");
	eq(country_of("DE", "ru-RU", "ru") + country_of("", "ru-RU", "ru") + country_of("", "en-CA", "fr"), std::string("DERUCA"), "the chosen country, or the TV's");
	eq(country_of("", "en-US", "de") + country_of("", "pl", "pl") + country_of("", "", "ja") + country_of("", "de-DE", "uk"), std::string("DEPLJPUA"), "else the language's own");
	eq(std::to_string(headlines_per_page(686, 1)) + std::to_string(headlines_per_page(470, 1)) + std::to_string(headlines_per_page(686, 1.5)), std::string("533"), "headlines per page");
	auto age = age_of(now - 5 * 60000, now), age2 = age_of(now - 3 * 3600000, now);
	eq(std::to_string(age.first) + age.second + std::to_string(age2.first) + age2.second + age_of(0, now).second, std::string("5min3h"), "the age of a headline");
	eq(country_name("IT", "ru"), std::string("Италия"), "a country's name in the language");
}

static std::string qfix (const std::string &name) {
	std::string out;
	read_file("tests/fixtures/quote/" + name, out);
	return out;
}

static size_t chars (const std::string &s) { size_t n = 0; for (unsigned char c : s) if ((c & 0xC0) != 0x80) n++; return n; }

static void quote () {
	auto daily = [] (const std::string &l) { return daily_from_page(qfix("main-" + l + ".html"), l); };
	auto en = daily("en");
	eq(en ? en->author + " | " + en->text.substr(0, 40) : std::string(), std::string("Jonas Salk | I speak about universal evolution and te"), "en: the quote and its author under the heading");
	auto es = daily("es");
	eq(es ? es->text + " | " + es->author : std::string(), std::string("Mis ventanas ya no dan a los álamos y los ríos de España | Rafael Alberti"), "es: quote marks drawn as pictures are left out");
	auto pl = daily("pl");
	eq(pl ? pl->text + " | " + pl->author : std::string(), std::string("Dla chcącego nie ma nic trudnego. | Erazm z Rotterdamu"), "pl: the author on the next line");
	auto zh = daily("zh");
	eq(zh ? zh->author : std::string(), std::string("歌德"), "zh: the author after ——");
	eq(zh && zh->text.size() >= 12 ? zh->text.substr(zh->text.size() - 12) : std::string(), std::string("人宣傳。"), "zh: the dash and the author are cut from the quote");
	auto ko = daily("ko");
	eq(ko ? ko->text + " | " + ko->author : std::string(), std::string("내일은 믿지 마라. 오늘을 즐겨라.(carpe diem) | 호라티우스, 《송시》"), "ko");
	auto tr_ = daily("tr");
	eq(tr_ ? tr_->author : std::string(), std::string("Bob Marley"), "tr: the author after a dash on its own line");
	auto pt = daily("pt");
	eq(pt ? pt->author + pt->text.substr(0, 1) : std::string(), std::string("Bill GatesD"), "pt: the quote marks taken off");
	eq(daily("uk").has_value(), false, "uk: no quote chosen today gives none");
	auto lt = daily("lt");
	eq(lt ? lt->author : std::string(), std::string("Baltasaras Grasjanas"), "lt: the author after the week's quotes");
	eq(lt && (lt->text.rfind("Daugelis nepameta proto", 0) == 0 || lt->text.rfind("Gerbk pats save", 0) == 0 || lt->text.rfind("Sunkiai pasiekta", 0) == 0), true, "lt: one of the week's quotes");
	eq(daily_from_page("<h2>Savaitės citata</h2><p>Keisti</p><p>Vienas du trys keturi penki.</p>", "lt").has_value(), false, "lt: a box laid out another way gives none");
	auto author = [&] (const std::string &l) { auto q = daily(l); return q ? q->author : std::string("none"); };
	eq(author("cs") + ", " + author("sk") + ", " + author("hu") + ", " + author("sr") + ", " + author("sv"),
		std::string("Arnošt Lustig, Thomas Carlyle, Nádas Péter, Божидар Кнежевић, John F. Kennedy"), "cs, sk, hu, sr, sv: the quote of the week");
	auto ro = daily("ro"), bg = daily("bg");
	eq(ro ? ro->text.substr(0, 16) + " | " + ro->author : std::string(), std::string("O conversație c | proverb chinez"), "ro: the author in brackets after the quote");
	eq(bg ? bg->text.substr(bg->text.size() - 2) : std::string(), std::string(".\""), "bg: the mark that closes a quote inside the text stays");
	auto it = daily_from_feed(qfix("feed-it.xml"), "it");
	eq(it ? it->text + " | " + it->author : std::string(), std::string("La realtà è ciò che si rifiuta di sparire anche quando smetti di crederci. | Philip K. Dick"), "it: the newest entry of the feed");
	eq(daily_from_page("<p>nothing here</p>", "en").has_value(), false, "a page without the box gives none");
	eq(daily_from_page("<h2>Quote of the day</h2><p>Hi.</p><p>— X</p>", "de").has_value(), false, "a language without an editors' quote gives none");
	auto from = [] (const std::string &l) { return quotes_from_page(qfix("author-" + l + ".html"), l); };
	auto ru = from("ru"), de = from("de"), fr = from("fr"), ja = from("ja");
	eq(ru.size() > 50 && de.size() > 200 && fr.size() > 15 && ja.size() > 20, true, "every page gives quotes (ru " + std::to_string(ru.size()) + ", de " + std::to_string(de.size()) + ", fr " + std::to_string(fr.size()) + ", ja " + std::to_string(ja.size()) + ")");
	eq(std::find(ru.begin(), ru.end(), "Благородный муж — не орудие.") != ru.end(), true, "ru: a short saying is kept");
	bool about = false, verse = false, slashes = false, vers = false;
	for (auto &q : de) { if (q.rfind("Licht war seine letzte Forderung", 0) == 0) about = true; if (q.find('\n') != std::string::npos) verse = true; if (q.find("//") != std::string::npos) slashes = true; if (q.find("– Vers") != std::string::npos) vers = true; }
	for (auto &q : fr) if (q.rfind("HUGO (Victor)", 0) == 0) about = true;
	eq(about, false, "quotes about the author are left out");
	eq(verse && !slashes, true, "de: lines of verse written with // become lines");
	eq(vers, false, "de: the source after the quote is dropped");
	bool ja_ok = true;
	for (auto &q : ja) if (q.find("--") != std::string::npos || chars(q) < 6 || chars(q) > 90) ja_ok = false;
	eq(ja_ok, true, "ja: no source after --, short in characters");
	bool len_ok = true;
	for (auto *list : {&ru, &de, &fr}) for (auto &q : *list) if (chars(q) < 25 || chars(q) > 220 || q.find("http") != std::string::npos || q.find("ISBN") != std::string::npos) len_ok = false;
	eq(len_ok, true, "other languages: 25 to 220 characters, no links or book references");
	auto box = quotes_from_page(qfix("author-ru-q.html"), "ru");
	eq(box.size() > 20, true, "ru: the quotes in the boxes are read (" + std::to_string(box.size()) + ")");
	eq(std::find(box.begin(), box.end(), "Неусыпный труд все препятствия преодолевает.") != box.end(), true, "ru: a quote from a box");
	bool see = false, attributed = false, poem = false;
	for (auto &q : box) { if (q.rfind("см.", 0) == 0 || q.find("Шувалову»") != std::string::npos) see = true; if (q.rfind("А математику уже затем", 0) == 0) attributed = true; if (q.rfind("Лучи от нас склонились прочь;", 0) == 0 && q.find('\n') != std::string::npos) poem = true; }
	eq(see, false, "ru: a line that points elsewhere is not a quote");
	eq(attributed, false, "ru: the boxes under Приписываемое are left out");
	eq(poem, true, "ru: a poem in a box keeps its lines");
	auto page = [] (const std::string &s, const std::string &i) { return "<h2>" + s + "</h2><ul><li>" + i + "</li></ul>"; };
	eq((int)quotes_from_page(page("Ссылки", "x") + page("Цитаты", "Категория:Произведения Альберта Эйнштейна, одна длинная строка"), "ru").size(), 0, "ru: a category link is not a quote");
	eq(std::string(skipped_section("Общие источники") ? "1" : "0") + (skipped_section("Статьи о произведениях") ? "1" : "0") + (skipped_section("О Льве Толстом") ? "1" : "0") + (skipped_section("Про Тараса Шевченка") ? "1" : "0") + (skipped_section("О любви и дружбе") ? "1" : "0"), std::string("11110"), "ru, uk: sources and quotes about a person are skipped");
	eq(drop_source("Поступать несправедливо хуже, чем терпеть несправедливость. — «Горгий», 473a"), std::string("Поступать несправедливо хуже, чем терпеть несправедливость."), "the source after a dash is dropped");
	eq(drop_source("Я серьезно убежден, что миром правят совсем сумасшедшие. (Дневник: 12 июля 1900 г.)"), std::string("Я серьезно убежден, что миром правят совсем сумасшедшие."), "a source in brackets with a date is dropped");
	eq(drop_source("— На том стою, и не могу иначе. Аминь. (Защитная речь в Вормсе (18 апреля 1521 года))"), std::string("На том стою, и не могу иначе. Аминь."), "a dash before a line of speech");
	eq(std::string(skipped_section("О Достоевском / О произведениях", "Фёдор Михайлович Достоевский") ? "1" : "0") + (skipped_section("О России", "Фёдор Михайлович Достоевский") ? "1" : "0") + (skipped_section("О Достоевском") ? "1" : "0"), std::string("100"), "a heading about the author");
	eq((int)quotes_from_page(page("Цитаты", "Основная категория: христианин по обязанности, ну и так далее,"), "ru").size(), 0, "a line cut off mid-sentence");
	eq(drop_source("Кто ясно мыслит — ясно излагает."), std::string("Кто ясно мыслит — ясно излагает."), "a dash inside the sentence stays");
	eq(clean_quote("Я вижу что могло бы быть и спрашиваю «почему нет?»", "ru"), std::string("Я вижу что могло бы быть и спрашиваю «почему нет?»"), "a closing » inside the text stays");
	eq(skipped_section("Überprüft / Gedichte"), false, "Überprüft is not über");
	eq(skipped_section("Citations le concernant / Sainte-Beuve") && skipped_section("孔子に関する引用") && skipped_section("See also"), true, "about-the-author and link sections at any depth");
	eq(clean_quote("„Edel sei der Mensch, // Hülfreich und gut!“ – Vers 1–6", "de"), std::string("Edel sei der Mensch,\nHülfreich und gut!"), "quote marks, the source after them and //");
	eq(clean_quote("«Texte entre guillemets»", "fr"), std::string("Texte entre guillemets"), "French quote marks");
	eq(clean_quote("A sentence.[1]", "en"), std::string("A sentence."), "note numbers dropped");
	eq(author_name("Confucius (philosopher)"), std::string("Confucius"), "the author without the brackets");
	auto authors = parse_authors(qfix("authors-ru.json"));
	eq(std::to_string(authors.size()) + " " + (authors.empty() ? "" : authors[0]), std::string("30 Уильям Шекспир"), "the Wikidata reply gives the page titles");
	eq((int)parse_authors("nope").size(), 0, "a broken reply gives none");
	long long day = at(2026, 10, 28, 9), later = at(2026, 10, 28, 23, 50), next = at(2026, 10, 29, 0, 10);
	eq(*pick_author(authors, day) == *pick_author(authors, later), true, "the same author all day");
	eq(*pick_author(authors, day) != *pick_author(authors, next), true, "another author the next day");
	eq(*pick_author(authors, day, 1) != *pick_author(authors, day, 0), true, "the next try picks another author");
	eq(*pick_quote(ru, day) == *pick_quote(ru, later), true, "the same quote all day");
	eq(day_key(day), std::string("2026-10-28"), "the local day");
	eq(parse_url("ru", "Конфуций").find("page=%D0%9A") != std::string::npos, true, "the page address encodes the title");
	eq(has_daily("ru") || has_daily("fr") || has_daily("de") || has_daily("ja"), false, "ru, fr, de and ja always pick by the date");
}

static void settings () {
	set_lang("ru");
	eq(step_value(std::vector<int>{1, 2, 3}, 3, 1, true), 1, "OK wraps round");
	eq(step_value(std::vector<int>{1, 2, 3}, 3, 1, false), 3, "arrow stops at the end");
	eq(step_value(std::vector<int>{1, 2, 3}, 1, -1, false), 1, "arrow stops at the start");
	eq(step_value(std::vector<int>{1, 2, 3}, 99, 1, true), 2, "unknown value starts from the first");
	UserConfig c0;
	SystemInfo info;
	bool changed = true;
	eq(apply_pref(c0, "iconScale", Press::right).iconScale, 110, "right arrow: icon size 100 -> 110");
	eq(apply_pref(c0, "iconScale", Press::left).iconScale, 90, "left arrow: icon size 100 -> 90");
	UserConfig big = c0; big.iconScale = 140;
	eq(apply_pref(big, "iconScale", Press::right).iconScale, 140, "right arrow stops at the maximum");
	eq(apply_pref(big, "iconScale", Press::ok).iconScale, 50, "OK wraps to the minimum (50%)");
	eq(apply_pref(c0, "theme", Press::ok).theme, std::string("black"), "OK steps to the next theme");
	eq(apply_pref(c0, "showDate", Press::ok).clock.showDate, false, "OK flips a switch");
	apply_pref(c0, "showDate", Press::right, &changed);
	eq(changed, false, "arrows leave a switch alone");
	eq(apply_pref(c0, "clockSize", Press::right).clock.size, 170, "clock size steps by 10");
	eq(apply_pref(c0, "clockWeight", Press::ok).clock.weight, 300, "thickness: thin -> light");
	apply_pref(c0, "wallpaper", Press::ok, &changed);
	eq(changed, false, "the wallpaper row is an action, not a value");
	apply_pref(c0, "nonsense", Press::ok, &changed);
	eq(changed, false, "unknown option does nothing");
	UserConfig messy = c0;
	messy.theme = "grey"; messy.iconScale = 50; messy.sideMargin = 0; messy.bottomMargin = 0; messy.clockFormat = "12h"; messy.clock.size = 80; messy.clock.font = "serif";
	messy.appIds = S{"a"}; messy.wallpaper.mode = "image"; messy.wallpaper.path = "/a.jpg";
	UserConfig r = reset_look(messy);
	eq(S{r.theme, std::to_string(r.iconScale), std::to_string(r.sideMargin), std::to_string(r.bottomMargin), r.clockFormat, std::to_string(r.clock.size), r.clock.font},
		S{"dusk", "100", "80", "50", "24h", "160", "inter"}, "reset restores the look, the clock and its font");
	eq(S{r.appIds ? (*r.appIds)[0] : "", r.wallpaper.mode}, S{"a", "image"}, "reset keeps apps and wallpaper");
	eq(S{r.plates, r.glass ? r.glassKind : "off", std::to_string(r.frost)}, S{"neutral", "liquid", "20"}, "reset gives the cards a new install's look");
	for (const char *tab : {"look", "widgets", "wallpaper", "home"}) {
		auto list = options_for(tab, c0, info);
		eq(list.size() >= 1 && list.size() <= 20, true, std::string(tab) + " tab has a list of options");
	}
	auto look = options_for("look", c0, info);
	S texts, groups;
	for (auto &o : look) { texts.push_back(o.value >= 0 ? "-" : o.valueText); groups.push_back(o.group); }
	eq(texts, S{"Вечернее небо", "100%", "Как есть", "У всех", "80 px", "50 px", "-", "Inter (по умолчанию)", "Тонкий", "100%", "Авто", "-", "Авто"}, "Appearance shows current values, the colour theme first (switches have no text: the row's plate, shadows; no frosted glass without a picture)");
	eq(groups, S{"", "Ряд приложений", "Ряд приложений", "Ряд приложений", "Ряд приложений", "Ряд приложений", "Ряд приложений", "Виджеты", "Виджеты", "Виджеты", "Виджеты", "Виджеты", "Виджеты"}, "Appearance: the colour theme, then two groups (the clock's weight with the widgets' look)");
	S clock_rows, clock_groups;
	for (auto &o : options_for("widgets", c0, info)) if (o.group == "Часы") clock_rows.push_back(o.id);
	eq(clock_rows, S{"clockFormat", "clockSize", "showDate", "dateSize"}, "Widgets: the clock and its date in one group");
	eq(S{c0.pixelShift, apply_pref(c0, "pixelShift", Press::ok).pixelShift, apply_pref(c0, "pixelShift", Press::left).pixelShift}, S{"auto", "on", "auto"}, "the pixel shift: OK turns it on for good");
	UserConfig pic = c0; pic.wallpaper.mode = "image"; pic.wallpaper.path = "/a.jpg";
	bool glass = false;
	for (auto &o : options_for("look", pic, info)) glass = glass || o.id == "glass";
	eq(glass, true, "frosted glass appears with a picture");
	{
		UserConfig bare = pic; bare.plates = "none"; bare.rowPlate = false;
		auto rows = [&] (const UserConfig &c) { std::string s; for (auto &o : options_for("look", c, info)) if (o.id == "glass" || o.id == "frost") s += o.id + " "; return s; };
		UserConfig icons = bare; icons.iconStyle = "glass";
		eq(S{rows(bare), rows(icons)}, S{"", "glass frost "}, "the glass can be set when only the tiles are of it");
		eq(S{c0.iconStyle, apply_pref(c0, "iconStyle", Press::right).iconStyle, apply_pref(c0, "iconStyle", Press::left).iconStyle, parse_config(R"({"iconStyle":"neon"})").iconStyle},
			S{"original", "dark", "original", "original"}, "Icon style: as they are at first, and for a style there is none of");
		icons.plainIcons = {"now.tv"};
		UserConfig back = parse_config(config_json(icons));
		eq(S{back.iconStyle, back.plainIcons.size() == 1 ? back.plainIcons[0] : "", reset_look(back).iconStyle}, S{"glass", "now.tv", "original"}, "the icon style is kept in the settings, and Reset look puts it back");
	}
	auto glass_of = [] (const UserConfig &c) { return c.glass ? c.glassKind : std::string("off"); };
	eq(S{glass_of(pic), glass_of(apply_pref(pic, "glass", Press::right)), glass_of(apply_pref(pic, "glass", Press::left))}, S{"frost", "liquid", "off"}, "Glass: off, frosted or liquid");
	{
		UserConfig clear = pic; clear.frost = 10;
		std::string t;
		for (auto &o : options_for("look", apply_pref(clear, "frost", Press::left), info)) if (o.id == "frost") t = o.valueText;
		eq(t + " " + std::to_string(apply_pref(clear, "frost", Press::left).frost), std::string("Выкл. 0"), "Frost goes down to off (clear glass)");
	}
	UserConfig liquid_cfg = apply_pref(pic, "glass", Press::right);
	eq(glass_of(parse_config(config_json(liquid_cfg))), std::string("liquid"), "liquid glass is kept in the settings");
	eq(glass_of(parse_config(R"({"glass":false})")) + " " + glass_of(parse_config(R"({"glass":true})")), std::string("off frost"), "the old on/off glass reads as off or frosted");
	eq(glass_of(apply_pref(apply_pref(liquid_cfg, "glass", Press::left), "glass", Press::right)), std::string("liquid"), "frosted again from liquid keeps going to liquid next");
	// a cache too big: the entries used longest ago go, whatever their order in it
	const std::vector<std::pair<unsigned, size_t>> used = {{5, 10}, {1, 10}, {9, 10}, {7, 10}}, one = {std::make_pair(3u, (size_t)50)};
	eq(std::vector<int>{(int)oldest_to_drop(used, 40), (int)oldest_to_drop(used, 25), (int)oldest_to_drop(one, 20), (int)oldest_to_drop({}, 20)}, std::vector<int>{0, 6, 4, 0}, "a cache too big lets go of what was used longest ago");
	// the screen saver: its delay, kept in the settings, and an unknown value read as the default
	auto saver_text = [&] (const UserConfig &c) { for (auto &o : options_for("wallpaper", c, info)) if (o.id == "saver") return o.valueText; return std::string("-"); };
	eq(S{saver_text(c0), saver_text(apply_pref(c0, "saver", Press::right)), saver_text(apply_pref(apply_pref(c0, "saver", Press::left), "saver", Press::left))},
		S{"Через 5 минут", "Через 10 минут", "Выкл."}, "Screen saver: after 5 minutes at first, then longer or off");
	UserConfig never = c0; never.saverMinutes = 0;
	eq(S{std::to_string(parse_config(config_json(never)).saverMinutes), std::to_string(parse_config(R"({"saverMinutes":7})").saverMinutes), std::to_string(parse_config("{}").saverMinutes)},
		S{"0", "5", "5"}, "the screen saver's delay is kept; one not offered reads as 5 minutes");
	{
		Saver sv;
		float cx, cy, k;
		eq(S{show(sv.showing(0)), std::to_string((int)(sv.progress(0) * 100))}, S{"false", "0"}, "the screen saver is off at first");
		sv.start(1000);
		bool half = sv.row(1500) > 0.3f && sv.row(1500) < 0.7f && sv.cards(1500) < sv.row(1500);
		eq(S{show(sv.on()), show(half), std::to_string((int)(sv.progress(2000) * 100)), std::to_string((int)(sv.cards(2000) * 100))}, S{"true", "true", "100", "100"},
			"coming on: the row first, the widgets a beat later, all gone after 1 s");
		sv.view(2000 + Saver::STEP_MS * 2.5, cx, cy, k, {});
		eq(show(k > 1.03f && k < 1.13f && cx > 400 && cx < 1520 && cy > 200 && cy < 880), std::string("true"), "the wallpaper keeps zooming and drifting, within the screen");
		double t = 2000 + Saver::STEP_MS * 3;
		sv.start(t + 100);
		sv.wake(t);
		eq(S{show(sv.on()), show(sv.showing(t + 100)), show(sv.showing(t + Saver::BACK_AFTER_MS + Saver::BACK_MS))}, S{"false", "true", "false"}, "a key: back to the home screen in two thirds of a second");
		eq(S{show(sv.progress(t + 295) < 0.07f), show(sv.cards(t + 295) == 1 && sv.row(t + 295) == 1), show(sv.cards(t + 400) < 0.6f)}, S{"true", "true", "true"},
			"the wallpaper is back in its place first, then the widgets and the row fade in");
		sv.start(t + 1000);
		sv.wake(t + 1250);       // halfway in: back from there, sooner
		float jump = std::fabs(sv.row(t + 1249.9) - sv.row(t + 1250.1)) + std::fabs(sv.cards(t + 1249.9) - sv.cards(t + 1250.1));
		eq(show(!sv.showing(t + 1250 + Saver::EXIT_MS)) + show(jump < 0.01f), std::string("truetrue"), "a key while it comes on turns it back from where it is");
		sv.start(t + 3000); sv.wake(t + 4000); sv.start(t + 4400);      // left alone again before it is all back
		eq(show(std::fabs(sv.row(t + 4399.9) - sv.row(t + 4400.1)) < 0.01f && sv.row(t + 5400) == 1 && sv.cards(t + 5400) == 1 && sv.progress(t + 5400) == 1), std::string("true"), "coming on again on its way back");
		sv.start(t + 5000);
		sv.stop();
		eq(show(sv.showing(t + 5001)), std::string("false"), "the launcher going to the back ends it at once");
	}
	{
		// a TV too slow for the zoom: it comes to a stop, with no jump, and stays so
		Saver sv;
		sv.start(0);
		const double at = Saver::STEP_MS * 1.6;
		const Saver::Shift off, on{true, 24, 16};
		float x0, y0, k0, x, y, k, step = 0;
		sv.view(at, x0, y0, k0, off);
		eq(S{show(k0 > 1.02f), show(sv.still(at)), std::to_string((int)sv.smooth(at, off))}, S{"true", "false", "1"}, "it zooms");
		sv.hold(at);
		for (double t = at; t <= at + Saver::HOLD_MS; t += 33) { sv.view(t, x, y, k, off); step = std::max(step, std::fabs(k - k0)); k0 = k; }
		sv.view(at + Saver::HOLD_MS, x, y, k, off);
		eq(S{show(step < 0.003f), show(k == 1), show(sv.still(at + Saver::HOLD_MS)), std::to_string((int)(sv.smooth(at + Saver::HOLD_MS, off) * 100))}, S{"true", "true", "true", "0"},
			"too slow: the zoom stops smoothly, and the wallpaper stands as on the home screen");
		sv.view(at + Saver::HOLD_MS, x, y, k, on);
		const float left = x * (1 - k), top = y * (1 - k), right = x + (1920 - x) * k, bottom = y + (1080 - y) * k;
		eq(S{show(std::fabs(left + 24) < 0.01f), show(std::fabs(top + 16) < 0.01f), show(right >= 1920 && bottom >= 1080)}, S{"true", "true", "true"}, "with the pixel shift it moves with the plate");
		sv.view(at + Saver::HOLD_MS, x, y, k, Saver::Shift{true, 32, 24});
		eq(show(x + (1920 - x) * k >= 1920 && y + (1080 - y) * k >= 1080), std::string("true"), "and covers the screen at the furthest place");
		sv.wake(at + 10000); sv.start(at + 20000);
		sv.view(at + 90000, x, y, k, off);
		eq(S{show(k == 1), show(sv.still(at + 90000))}, S{"true", "true"}, "the next time too");

		auto late = [] (double every, double seconds, double pause = 0) {
			SlowFrames f;
			bool r = false;
			for (double t = 0; t < seconds * 1000; t += every) { r = f.frame(t, true); if (pause > 0 && std::fmod(t, 10000) < every) t += pause; }
			return r;
		};
		eq(S{show(late(34, 60)), show(late(50, 60)), show(late(80, 4)), show(late(80, 8)), show(late(34, 60, 700))}, S{"false", "false", "false", "true", "false"}, "too slow is seconds in a row, not a moment");
		SlowFrames f;
		bool r = false;
		for (double t = 0; t < 60000; t += 80) r = r || f.frame(t, std::fmod(t, 1000) < 500);
		eq(show(r), std::string("false"), "while a picture changes it is not counted");
	}
	{
		// opening an app and coming back (ui/passage.h): the card, the dimming, the home screen's size, the pressed tile's
		auto pct = [] (float v) { return std::to_string((int)std::lround(v * 100)); };
		auto look = [&] (const Passage &p, double t) { return pct(p.open(t)) + " " + pct(p.veil(t)) + " " + pct(p.view(t)) + " " + pct(p.press(t)); };
		const std::string HERE = "0 0 100 100", PRESSED = "0 70 100 114", CARD = "100 50 105 100", BLACK = "0 100 103 100";
		Passage p;
		eq(S{look(p, 0), show(p.moving(0)), show(p.back(0)), std::to_string((int)p.next_event(0))}, S{HERE, "false", "false", "-1"},
			"in front from the start: Home, or the focus given back, plays nothing");
		p.asked(10);
		p.cover();
		p.aim(true);
		p.back(20);
		eq(S{look(p, 30), show(p.moving(30)), std::to_string((int)p.next_event(30))}, S{HERE, "false", "-1"}, "Home in front, or the TV's settings over the launcher: nothing moves");
		p.leave(1000);
		eq(S{look(p, 1000), show(p.press(1050) > 1.03f && p.veil(1050) > 0.15f), look(p, 1000 + Passage::LAUNCH_MS), show(p.card_out(1500))}, S{HERE, "true", PRESSED, "true"},
			"an app opens: the tile grows a little at once, the rest dims, and stays so");
		eq(S{show(p.tick(2999)), show(p.tick(3000)), look(p, 3000), look(p, 3000 + Passage::FADE_MS), show(p.card_out(3000 + Passage::FADE_MS))},
			S{"false", "true", PRESSED, HERE, "false"}, "no app came: the screen is back by itself after 2 s");
		p.leave(5000);
		eq(S{show(p.failed(5300)), look(p, 5300 + Passage::FADE_MS), show(p.failed(5400))}, S{"true", HERE, "false"}, "the launch failed: back at once");
		p.leave(6000);
		p.asked(6300);
		eq(look(p, 6300 + Passage::FADE_MS), HERE, "Home while the app is still to come: back at once");
		p.leave(7000);
		p.cover();
		eq(S{show(p.tick(20000)), show(p.failed(20000)), look(p, 20000)}, S{"false", "false", PRESSED}, "the app has the focus: dimmed under it, however long");
		p.back(20000);
		eq(look(p, 20000 + Passage::FADE_MS), HERE, "the focus back with no other event: the screen comes back");
		p.leave(30000);
		p.cover();
		p.hide(true);
		eq(S{look(p, 30050), show(p.moving(30050)), show(p.tick(90000)), show(p.failed(90000))}, S{CARD, "false", "false", "false"}, "out of sight: the first frame of the way back is ready");
		p.aim(false);
		std::string other = look(p, 40000);
		p.aim(true);
		eq(S{other, look(p, 40000)}, S{BLACK, CARD}, "another app over the launcher: with no tile in sight the screen will fade in from black");
		eq(S{show(p.back(90000)), show(p.back(90010))}, S{"true", "false"}, "the window and the focus both say it is back: once");
		p.presented(90400);
		eq(S{look(p, 90400), show(p.open(90500) > 0 && p.open(90500) < 0.4f), look(p, 90400 + Passage::RETURN_MS)}, S{CARD, "true", HERE}, "the way back is timed from its first frame on the screen");
		float on_time = p.open(90421);
		p.presented(90460);
		eq(S{show(std::fabs(p.open(90460) - on_time) < 0.001f), look(p, 90439 + Passage::RETURN_MS)}, S{"true", HERE}, "a frame 60 ms late moves it on by one frame, not by three");
		p.hide(false);
		p.asked(100000);
		eq(S{look(p, 100100), show(p.tick(100100)), show(p.tick(100000 + Passage::EXPECT_MS)), look(p, 100000 + Passage::EXPECT_MS + Passage::FADE_MS)}, S{BLACK, "false", "true", HERE},
			"asked to the front and no word from the window: shown anyway");
		// the dialogs' motion: even steps whatever the TV does with the frames
		const double F16 = 1000 / 60.0;
		eq(S{show(std::fabs(frame_lag(0, 85) - (85 - F16)) < 0.001), show(std::fabs(frame_lag(0, 7) - (7 - F16)) < 0.001), show(std::fabs(frame_lag(0, F16)) < 0.001)},
			S{"true", "true", "true"}, "a late frame, an early one and one in time: one step each");
	}
	{
		// the colour the card takes from the icon (gfx/ground.h): a white icon with a red logo in it and a dark line at its edge
		Pixels px;
		px.w = px.h = 100;
		px.rgba.assign(100 * 100 * 4, 255);
		auto fill = [&] (int x0, int y0, int x1, int y1, int r, int g, int b, int a) {
			for (int y = y0; y < y1; y++) for (int x = x0; x < x1; x++) { unsigned char *c = &px.rgba[(y * 100 + x) * 4]; c[0] = r; c[1] = g; c[2] = b; c[3] = a; }
		};
		fill(15, 15, 85, 85, 255, 0, 0, 255);
		fill(0, 0, 100, 3, 20, 20, 20, 255);
		std::array<float, 3> c{};
		bool found = ground_of(px, c);
		fill(0, 0, 100, 100, 0, 0, 0, 0);
		fill(30, 30, 70, 70, 255, 0, 0, 255);
		std::array<float, 3> none{};
		eq(S{show(found && c[0] == 1 && c[1] == 1 && c[2] == 1), show(ground_of(px, none))}, S{"true", "false"}, "the icon's ground: the commonest colour round it; none when it is see-through there");
	}
	auto picture_text = [&] (const SystemInfo &si) { for (auto &o : options_for("wallpaper", pic, si)) if (o.id == "wallpaper") return o.valueText; return std::string(); };
	SystemInfo titled = info;
	titled.picture_title = "Matterhorn from Lake Grindji";
	eq(picture_text(info) + " | " + picture_text(titled), std::string("a.jpg | Matterhorn from Lake Grindji"), "the picture by its file name, a photo of the collection by its title");
	auto l1 = apply_pref(c0, "showLabels", Press::ok), l2 = apply_pref(l1, "showLabels", Press::ok);
	eq(S{show(l1.showLabels), show(l1.labelsSelectedOnly), show(l2.showLabels)}, S{"true", "true", "false"}, "App names: all, then only the selected one, then none");
	S ids, hg;
	for (auto &o : options_for("home", c0, info)) { ids.push_back(o.id); hg.push_back(o.group); }
	eq(ids, S{"phone", "language", "pointer", "navSound", "resetLook", "homeMethod", "wipeOnUninstall", "resetLauncher", "uninstallLauncher", "about", "checkUpdates", "update", "sleepTimer", "idleOff", "restartTv"}, "Home screen: the phone, language, the pointer, the sound, reset, how the launcher opens, reset and removal, about, the update check and its row, and Restart the TV last");
	eq(hg, S{"", "", "", "", "", "Запуск лаунчера", "Сброс и удаление", "Сброс и удаление", "Сброс и удаление", "О лаунчере", "О лаунчере", "О лаунчере", "Питание ТВ", "Питание ТВ", "Питание ТВ"}, "Home screen: the launch row, reset and removal, and About with the update check, in their groups");
	std::string reds;
	for (auto &o : options_for("home", c0, info)) if (o.danger) reds += o.id + ":" + o.icon + " ";
	eq(reds, std::string("resetLauncher:reset uninstallLauncher:trash "), "Reset and Uninstall drawn in red, with their glyphs; nothing else");
	// the update row: only while there is a new version (and the check is on), worded by its step, with a bar while it downloads
	auto update_row = [&] (const UserConfig &c, const SystemInfo &si) -> std::optional<OptionItem> {
		for (auto &o : options_for("home", c, si)) if (o.id == "update") return o;
		return std::nullopt;
	};
	SystemInfo up = info;
	up.update.info.version = "2.0.1";
	up.update.step = UpdateState::Step::available;
	auto r1 = update_row(c0, up);
	eq(r1 && r1->label == "Вышла версия 2.0.1" && r1->valueText == "Скачать" && r1->progress < 0, true, "a new version: Download");
	up.update.step = UpdateState::Step::downloading; up.update.progress = 0.45;
	auto r2 = update_row(c0, up);
	eq(r2 && r2->valueText == "45%" && std::fabs(r2->progress - 0.45f) < 1e-6, true, "downloading: the per cent and the bar");
	up.update.step = UpdateState::Step::ready;
	auto r3 = update_row(c0, up);
	eq(r3 && r3->label == "Версия 2.0.1 готова к установке" && r3->valueText == "Установить" && r3->progress < 0, true, "downloaded: Install");
	{
		SystemInfo nw = up;
		nw.version = "2.0.0";
		nw.update.info.news = R"({"2.0.1":{"en":["One"],"ru":["Одно","Второе"]}})";
		auto rn = update_row(c0, nw);
		eq(rn && rn->notes == std::vector<std::string>{"Одно", "Второе"} && rn->notes_title == "Что нового", true, "a new version: what is new in it, in the row itself");
		eq(r1->notes.empty() && r1->notes_title.empty() && update_row(c0, info)->notes.empty(), true, "no file read, or no new version: no points");
	}
	UserConfig off = c0; off.checkUpdates = false;
	eq(update_row(off, up).has_value(), false, "no row with the check off");
	auto r0 = update_row(c0, info);
	eq(r0 && r0->label == "Проверить наличие новой версии" && r0->valueText == "Проверить", true, "with the check on and nothing found yet: Check by hand");
	SystemInfo st = info;
	st.update.checking = true;
	auto rc = update_row(c0, st);
	eq(rc && rc->label == "Ищу новую версию…" && rc->valueText.empty(), true, "looking");
	st.update.checking = false; st.update.latest = true;
	eq(update_row(c0, st)->label, std::string("Установлена последняя версия"), "looked: the latest");
	st.update.unreachable = true;
	auto ru = update_row(c0, st);
	eq(ru && ru->label == "Не удалось связаться с GitHub" && ru->valueText == "Ещё раз", true, "no network: try again");
	// without root: the rows that run commands greyed out, with why
	SystemInfo nr = info;
	nr.root = (int)Root::no; nr.root_detail = "timeout";
	S grey;
	for (auto &o : options_for("home", c0, nr)) if (!o.disabled.empty()) grey.push_back(o.id);
	eq(grey, S{"homeMethod", "wipeOnUninstall", "uninstallLauncher", "restartTv"}, "no root: How the launcher opens, Delete the data, Uninstall and Restart the TV greyed out; Reset stays (the launcher's own data)");
	bool none_grey = true;
	for (auto &o : options_for("home", c0, info)) if (!o.disabled.empty()) none_grey = false;
	eq(none_grey, true, "root not known yet: nothing greyed out");
	eq(root_reason(Root::no, "Denied method call \"exec\" for category \"/\"").find("webos26-access.sh install") != std::string::npos, true, "webOS 26: the command to run");
	eq(root_reason(Root::no, "timeout").find("служба Homebrew Channel не запущена") != std::string::npos, true, "no answer: the Homebrew Channel is not running");
	eq(root_reason(Root::no, "Permission denied"), std::string("Нужен рутованный ТВ: ТВ отклонил команду. (ответ ТВ: Permission denied)"), "another refusal: what the TV said");
	eq(root_reason(Root::yes, "").empty() && root_reason(Root::unknown, "x").empty(), true, "root, or not known: usable");
	SystemInfo nu = nr;
	nu.update.info.version = "2.0.1"; nu.update.step = UpdateState::Step::ready;
	auto rn = update_row(c0, nu);
	eq(rn && !rn->disabled.empty() && rn->valueText.empty(), true, "no root: a new version is shown, but not installed from here");
	nu.update.step = UpdateState::Step::none;
	eq(update_row(c0, nu)->disabled.empty(), true, "no root: looking by hand still works");
	eq(apply_pref(c0, "checkUpdates", Press::ok).checkUpdates == !c0.checkUpdates && c0.checkUpdates, true, "the check is on at first, OK switches it");
	eq(c0.wipeOnUninstall && !apply_pref(c0, "wipeOnUninstall", Press::ok).wipeOnUninstall, true, "Delete the data when the launcher is uninstalled: on at first, OK switches it");
	eq(parse_config(config_json(apply_pref(c0, "wipeOnUninstall", Press::ok))).wipeOnUninstall, false, "and it is kept off");
	UserConfig iv = c0; iv.wallpaper.intervalSec = 900;
	eq(apply_pref(iv, "interval", Press::ok).wallpaper.intervalSec, 1800, "the slideshow interval goes 15 minutes -> 30 minutes");
	eq(interval_text(1800), std::string("30 минут"), "the 30-minute interval reads \"30 minutes\"");
	eq(interval_text(60), std::string("1 минута"), "interval text");
	eq(interval_text(3600), std::string("1 час"), "interval text hour");
	UserConfig cf = c0;
	S fonts;
	for (int i = 0; i < 6; i++) { cf = apply_pref(cf, "clockFont", Press::ok); fonts.push_back(cf.clock.font); }
	eq(fonts, S{"tv", "poppins", "oswald", "mono", "serif", "inter"}, "OK steps through the six fonts and wraps");
	UserConfig mono = c0; mono.clock.font = "mono";
	std::string font_text;
	for (auto &o : options_for("look", mono, info)) if (o.id == "clockFont") font_text = o.valueText;
	eq(font_text, std::string("Roboto Mono (цифровой)"), "the font option (in Appearance, with the widgets) reads its name");
	UserConfig w = c0;
	w = apply_pref(w, "weatherOn", Press::ok);
	eq(w.weather.on, false, "the weather stays off without a city");
	set_lang("en");
	std::string opens;
	for (auto &o : options_for("home", c0, info)) if (o.id == "homeMethod") opens = o.valueText;
	eq(opens, std::string("Unknown"), "how the launcher opens: unknown until the TV is asked");
}

static void gallery () {
	set_lang("ru");
	auto l = parse_listing("Zeta/\nalpha/\n._a.jpg\n.hidden/\nb.JPG\na.png\nnotes.txt\nclip.mp4\nsea.webp\n\n");
	S names;
	for (auto &e : l) names.push_back(e.name + (e.dir ? "/" : ""));
	eq(names, S{"alpha/", "Zeta/", "a.png", "b.JPG"}, "listing filters and sorts (webp is not decoded here, so not listed)");
	auto m = parse_mounts("rootfs / rootfs rw 0 0\n/dev/sda1 /tmp/usb/sda/sda1 vfat rw 0 0\n/dev/mmcblk0p9 /media/internal ext4 rw 0 0\n/dev/sdb1 /tmp/usb/sdb/My\\040Stick exfat rw 0 0\n");
	S roots;
	for (auto &r : m) roots.push_back(r.label + "|" + r.path);
	eq(roots, S{"USB-накопитель 1|/tmp/usb/sda/sda1", "USB-накопитель 2|/tmp/usb/sdb/My Stick"}, "mounts parse");
	m = parse_mounts("/dev/sda1 /tmp/usb/sda/sda1 vfat rw 0 0\n");
	eq(m.size() == 1 ? m[0].label : "", std::string("USB-накопитель"), "single usb label");
	eq(safe_path("/ok/path"), true, "safe path");
	eq(safe_path("/bad\npath"), false, "newline path rejected");
	eq(safe_path("relative/path"), false, "relative rejected");
	set_lang("en");
}

static void uninstall () {
	const std::string DEV = "/media/developer/apps/usr/palm/applications/org.example.app/icon.png";
	const std::string STORE = "/media/cryptofs/apps/usr/palm/applications/netflix/icon.png";
	const std::string SYS = "/usr/palm/applications/some.system.app/icon.png";
	auto v = [] (const std::string &id, const std::string &icon, int removable) { return uninstall_verdict(id, icon, removable).ok; };
	eq(v("tld.my.simplelauncher", DEV, 1), false, "the launcher itself is never offered");
	eq(v("tld.my.simplelauncher.native", DEV, 1), false, "nor the native one");
	eq(v("com.webos.app.home", "", 1), false, "LG Home is never offered");
	eq(v("org.webosbrew.hbchannel", DEV, 1), false, "the Homebrew Channel is never offered");
	eq(v("com.webos.app.settings", "", 1), false, "system apps are never offered, even if the TV says removable");
	eq(v("com.palm.app.browser", SYS, -1), false, "old Palm system apps are not offered");
	eq(v("netflix", STORE, -1), true, "an app from the LG Content Store is offered");
	eq(v("org.example.app", DEV, -1), true, "an app installed in developer mode is offered");
	eq(v("some.system.app", SYS, -1), false, "an app in the system folder is not offered");
	eq(v("x.y", "", 1), true, "the TV saying removable is enough");
	eq(v("x.y", DEV, 0), false, "the TV saying not removable wins over the folder");
	eq(v("x.y", "", -1), false, "no evidence that the user installed it: not offered");
	eq(v("bad id;rm -rf /", "", 1), false, "an ID that is not plain text is never offered");
	int refused = 0;
	for (const char *bad : {"x'; reboot; '", "a b", "", "$(id)", "a\"b", "a;b", "a`b`"}) if (uninstall_command(bad).empty()) refused++;
	eq(refused, 7, "anything that is not a plain app ID is refused (no shell injection)");
	eq(parse_uninstall("x\nremoved\n"), std::string("removed"), "result: removed");
	eq(parse_uninstall("still-installed"), std::string("still-installed"), "result: still installed");
	eq(parse_uninstall("garbage"), std::string("failed"), "result: anything else is a failure");
	// the real command against a fake luna-send, as the web test does
	char dir[] = "/tmp/fake-uninstall-XXXXXX";
	if (!mkdtemp(dir)) { eq(false, true, "temp folder"); return; }
	std::string d = dir;
	write_file(d + "/luna-send", "#!/bin/sh\ncase \"$*\" in\n  *getAppInfo*) if [ -f \"$STATE\" ]; then echo '{\"returnValue\":true}'; else echo '{\"returnValue\":false}'; fi ;;\n"
		"  *dev/remove*) echo dev >> \"$CALLS\"; [ \"$MODE\" = dev ] && rm -f \"$STATE\"; echo '{}' ;;\n  */remove*) echo store >> \"$CALLS\"; [ \"$MODE\" = store ] && rm -f \"$STATE\"; echo '{}' ;;\nesac\n");
	std::string chmod = "chmod +x " + d + "/luna-send";
	if (system(chmod.c_str()) != 0) return;
	auto run = [&] (const char *mode, bool installed) {
		std::string cmd = uninstall_command("org.example.app");
		for (size_t p; (p = cmd.find(UNINSTALL_LOG)) != std::string::npos;) cmd.replace(p, strlen(UNINSTALL_LOG), d + "/log");
		for (size_t p; (p = cmd.find("sleep 2")) != std::string::npos;) cmd.replace(p, 7, "sleep 0");
		std::string setup = "rm -f " + d + "/calls " + d + "/installed" + (installed ? "; echo 1 > " + d + "/installed" : "");
		if (system(setup.c_str()) != 0) return std::string();
		std::string quoted = "'";
		for (char c : cmd) quoted += c == '\'' ? std::string("'\\''") : std::string(1, c);
		quoted += "'";
		std::string full = "PATH=" + d + ":$PATH STATE=" + d + "/installed MODE=" + mode + " CALLS=" + d + "/calls sh -c " + quoted + " > " + d + "/out";
		if (system(full.c_str()) != 0) return std::string();
		std::string out, calls;
		read_file(d + "/out", out);
		read_file(d + "/calls", calls);
		for (auto &c : calls) if (c == '\n') c = ',';
		return parse_uninstall(out) + "|" + calls;
	};
	eq(run("dev", true), std::string("removed|dev,"), "a developer-mode app: removed by the first call");
	eq(run("store", true), std::string("removed|dev,store,"), "a store app: the second call removes it");
	eq(run("none", true), std::string("still-installed|dev,store,"), "when the TV refuses both, it says still installed");
	eq(run("dev", false), std::string("removed|"), "an app that is already gone: nothing is called");
	std::string rm = "rm -rf " + d;
	if (system(rm.c_str()) != 0) return;
}

static void homemode () {
	set_lang("en");
	auto st = parse_mode_status("mode=default\ncan_default=yes\nrelease=10.3.2\n");
	eq(st ? st->mode + "," + show(st->can_default) + "," + st->release : "", std::string("default,true,10.3.2"), "the status of the TV is read");
	st = parse_mode_status("mode=none\r\ncan_default=no\r\nrelease=\r\n");
	eq(st ? st->mode + "," + show(st->can_default) + "," + st->release : "", std::string("none,false,"), "an unknown release stays empty (and a terminal's CR is no harm)");
	eq(parse_mode_status("sh: homemode.sh: not found").has_value(), false, "no script: unknown, not \"off\"");
	eq(show(st && !st->restart), std::string("true"), "no restart line (an older copy): no restart asked for");
	st = parse_mode_status("mode=default\ncan_default=yes\nrelease=10.3.2\nrestart=yes\n");
	eq(show(st && st->restart), std::string("true"), "the TV has not read the start-up rules yet: a restart is asked for");
	st = parse_mode_status("mode=none\r\ncan_default=yes\r\nrelease=10.3.2\r\nrestart=no\r\n");
	eq(show(st && !st->restart), std::string("true"), "restart=no is no restart");
	auto r = parse_result("ok default\n");
	eq(r ? show(r->ok) + "," + r->mode + "," + r->why : "", std::string("true,default,"), "a switch that worked");
	r = parse_result("failed default: the TV did not keep the launcher as Home (back to none)");
	eq(r ? show(r->ok) + "," + r->mode + "," + r->why : "", std::string("false,default,the TV did not keep the launcher as Home (back to none)"), "a switch that failed keeps its reason");
	eq(parse_result("").has_value(), false, "no result yet: still running");
	eq(release_major("10.3.2"), 10, "webOS 25 is release 10");
	HomeModeInfo no_choice{"none", false, "10.3.2"};
	eq(mode_note("default", no_choice).blocked, true, "the official way is blocked where the TV cannot choose a Home app");
	eq(mode_note("default", HomeModeInfo{"none", true, "10.3.2"}).blocked, false, "and open where it can");
	{
		auto old = parse_mode_status("mode=none\ncan_default=yes\ncan_mount=no\nrelease=5.6.1\nrestart=no\n");
		eq(old && mode_note("mount", old).blocked, true, "webOS 5: no Swap there");
		eq(old && !mode_note("default", old).blocked && !mode_note("default", old).text.empty(), true, "webOS 5: the Home app way, with what it does not do");
		eq(old && mode_note("helper", old).text.empty(), true, "webOS 5: nothing to say about the Helper");
		auto four = parse_mode_status("mode=none\ncan_default=yes\ncan_mount=no\nrelease=4.10.2\nrestart=no\n");
		eq(four && !mode_note("helper", four).blocked ? mode_note("helper", four).text : "", std::string("On this webOS the first way works better"), "webOS 4.5: the Helper points to the Home app way");
		auto gate = parse_mode_status("mode=none\ncan_default=no\ncan_mount=yes\nrelease=7.6.0\nrestart=no\n");
		eq(gate && !mode_note("mount", gate).blocked && mode_note("default", gate).blocked, true, "webOS 22: the Swap, and no Home app to choose");
		auto now = parse_mode_status("mode=none\ncan_default=yes\nrelease=10.3.2\n");
		eq(now && !mode_note("mount", now).blocked && mode_note("default", now).text.empty(), true, "webOS 25: both, with nothing to add");
	}
	{
		// the Home Chooser app decides what Home opens
		auto by = [] (const char *mode, const char *app) { auto i = parse_mode_status(std::string("mode=") + mode + "\ncan_default=yes\nrelease=10.3.2\nrestart=no\nchooser=" + app + "\n"); if (i) i->chooser_us = i->chooser == "tld.my.simplelauncher"; return i; };
		auto none = by("default", ""), us = by("none", "tld.my.simplelauncher"), other = by("default", "com.ecklf.luma");
		eq(S{way_on(none), way_on(us), way_on(other), way_on(std::nullopt)}, S{"default", "chooser", "chooser", ""}, "Home Chooser: with a launcher chosen there, that is what decides");
		eq(home_ways(none) == HOME_MODES && home_ways(std::nullopt) == HOME_MODES, true, "Home Chooser: with none chosen, the launcher's own ways as ever");
		eq(home_ways(us), S{"chooser", "default", "mount", "helper"}, "Home Chooser: it stands in the list in place of Off");
		eq(mode_note("default", us).blocked && mode_note("mount", us).blocked && mode_note("helper", us).blocked && !mode_note("chooser", us).blocked, true, "Home Chooser: none of the launcher's ways can be switched on beside it");
		eq(way_beside("default", other) && !mode_note("default", other).blocked && mode_note("mount", other).blocked && !way_beside("mount", other) && !way_beside("none", us), true, "Home Chooser: one that is on already can be switched off");
		eq(mode_note("chooser", other).text, std::string("Home opens com.ecklf.luma"), "Home Chooser: what it opens");
		eq(by("none", "x; rm -rf /")->chooser + by("none", "../x\"")->chooser, std::string(""), "Home Chooser: only an app's id is taken");
	}
	eq(!mode_note("mount", std::nullopt).blocked && !mode_note("helper", std::nullopt).blocked, true, "the Swap and the helper are in the native version");
	eq(run_command("x.y", "helper"), std::string("sh '/media/developer/apps/usr/palm/applications/x.y/tools/helper.sh' run"), "the helper is switched on by helper.sh");
	eq(hook_dir("x.y") + " " + alive_file("tld.my.simplelauncher"), std::string("/media/developer/launcher-native-homehook /tmp/launcher-alive"), "the helper's folders follow the id");
	bool all = true;
	for (auto &m : HOME_MODES) all = all && !mode_text(m).pros.empty() && !mode_text(m).cons.empty();
	eq(all, true, "every way has pros and cons");
	eq(result_file("tld.my.simplelauncher.native"), std::string("/tmp/launcher-native-homemode.result"), "the native launcher keeps its own state (scripts/gen-tools.sh)");
	eq(rules_mark_file("tld.my.simplelauncher") + " " + rules_mark_file("tld.my.simplelauncher.native"), std::string("/tmp/launcher-rules-loaded /tmp/launcher-native-rules-loaded"), "the mark of start-up rules in memory: the one tools/guard.sh and defaulthome.sh write, per build");
	// the scripts in the native package: its own id and its own state, nothing left that names the web version's
	char dir[] = "/tmp/gen-tools-XXXXXX";
	if (mkdtemp(dir)) {
		std::string d = dir, cmd = "sh scripts/gen-tools.sh tld.my.simplelauncher.native " + d + "/t > /dev/null && "
			"grep -h 'simplelauncher\\|launcher-' " + d + "/t/*.sh " + d + "/t/homehook/* | grep -v 'simplelauncher\\.native\\|launcher-native-' | grep -v '^ *#' | grep -v '\\[l\\]auncher-native-' | grep -v '^PROGRAM=\\|launcher-missing\\|48-launcher-homehook.off\\|^DATA=/media/developer/simplelauncher-native$' > " + d + "/left; "
			"for f in " + d + "/t/*.sh " + d + "/t/homehook/*.sh; do sh -n $f || echo bad >> " + d + "/left; done; rm -rf " + d + "/t";
		eq(system(cmd.c_str()), 0, "gen-tools.sh runs");
		std::string left;
		read_file(d + "/left", left);
		eq(left, std::string(""), "no line of the native scripts names the web version's id or state (and all parse)");
		std::string rm = "rm -rf " + d;
		if (system(rm.c_str()) != 0) {}
	}
	eq(status_command("tld.my.simplelauncher.native"), std::string("sh '/media/developer/apps/usr/palm/applications/tld.my.simplelauncher.native/tools/homemode.sh' status"), "the status comes from the installed app's own tools");
}

static void quick () {
	set_lang("ru");
	const QuickSetting *pic = find_quick("picture");
	eq(pic && pic->category == "picture" && pic->key == "pictureMode", true, "the picture mode is the TV's picture/pictureMode");
	auto next = next_values(*pic, "cinema");
	eq(next.size() == pic->values.size() - 1 && next[0] == "sports" && next.back() == "eco", true, "after Cinema: Sports first, round to Eco, Cinema itself left out");
	eq((int)next_values(*pic, "hdrStandard").size(), (int)pic->values.size(), "an unknown current mode: every one is tried");
	eq(quick_value_name("picture", "cinema"), std::string("Кино"), "a mode by its name");
	eq(quick_value_name("picture", "hdrCinemaBright"), std::string("hdrCinemaBright"), "an unknown one as the TV calls it");
	eq(setting_from_reply("{\"returnValue\":true,\"settings\":{\"pictureMode\":\"eco\"}}", "pictureMode"), std::string("eco"), "the current value from the reply");
	eq(setting_from_reply("{\"returnValue\":false}", "pictureMode"), std::string(""), "none when the TV says no");
	eq(set_command("picture", "pictureMode", "cinema"), std::string("luna-send -n 1 luna://com.webos.settingsservice/setSystemSettings '{\"category\":\"picture\",\"settings\":{\"pictureMode\":\"cinema\"}}'"), "the command");
	std::string desc = "\r\n{\"returnValue\":true,\"results\":[{\"key\":\"soundMode\",\"values\":{\"arrayExt\":[{\"visible\":true,\"active\":true,\"value\":\"standard\"},"
		"{\"visible\":false,\"active\":false,\"value\":\"aiSound\"},{\"visible\":true,\"value\":\"movie\",\"active\":true}]}}]}";
	auto vs = values_from_desc(desc, "soundMode");
	eq(vs.size() == 2 && vs[0] == "standard" && vs[1] == "movie", true, "the TV's own values: those its menu shows, in its order");
	eq(values_from_desc(desc, "pictureMode").empty() && values_from_desc("{\"returnValue\":false}", "soundMode").empty(), true, "none for another key or a refusal");
	eq(quick_value_name("sound", "movie"), std::string("Кино"), "the sound mode Movie");
	eq(reply_ok("\r\n{\"returnValue\":true}\n") && !reply_ok("{\"returnValue\":false,\"errorText\":\"key is not allowed\"}") && !reply_ok(""), true, "the TV's answer read");
	set_lang("en");
}

static void sleep_timer () {
	set_lang("ru");
	eq(sleep_payload(30) + sleep_payload(0), std::string("{\"sleepTimeMinute\":30}{\"sleepTimeMinute\":0}"), "the timer set, and cancelled with 0");
	// the TV's own replies (webOS 10.3.2)
	eq(sleep_left("{\"returnValue\":true,\"sleepTimeMinute\":29,\"sleepTimeSecond\":59}").value_or(-1), 1799, "what is left: minutes and seconds");
	eq(sleep_left("\r\n{\"returnValue\":true,\"sleepTimeSecond\":0}").value_or(-1), 0, "no timer");
	eq(sleep_left("{\"returnValue\":false,\"errorText\":\"Service does not exist\"}").has_value() || sleep_left("").has_value(), false, "a TV without it");
	eq(sleep_minutes_left(1799) == 30 && sleep_minutes_left(1740) == 29 && sleep_minutes_left(1) == 1 && sleep_minutes_left(0) == 0, true, "a minute begun counts");
	SystemInfo info;
	auto row = [&] () -> std::optional<OptionItem> {
		for (auto &o : options_for("home", fresh_config(), info)) if (o.id == "sleepTimer") return o;
		return std::nullopt;
	};
	eq(row() && row()->valueText == "Выкл." && row()->opens, true, "Settings: the timer off");
	info.sleep_at = "23:45";
	eq(row() && row()->valueText == "В 23:45", true, "and on: when the TV switches off");
	info.no_sleep_timer = true;
	eq(row().has_value(), false, "no row on a TV without it");
	set_lang("en");
}

static void idle_off () {
	using Step = IdleOff::Step;
	const double MIN = 60000;
	auto steps = [] (IdleOff &i, double since, int minutes, bool counting, std::vector<double> at) {
		std::string s;
		for (double t : at) { Step k = i.tick(t * 60000, since * 60000, minutes, counting); s += k == Step::warn ? 'w' : k == Step::off ? 'X' : '.'; }
		return s;
	};
	{ IdleOff i; eq(steps(i, 0, 15, true, {0, 13.9, 14, 14.5, 14.99, 15, 15.1, 40}), std::string("..w..X.."), "a warning a minute before, then off, once"); }
	{ IdleOff i; eq(steps(i, 0, 0, true, {0, 15, 600}), std::string("..."), "never, as it is at first"); }
	{ IdleOff i; std::string s = steps(i, 0, 15, true, {14.5}); bool w = i.warning(); s += steps(i, 14.6, 15, true, {14.6, 15.5, 28, 28.6, 29.6});
		eq(s == "w...wX" && w, true, "a key in that minute keeps the TV on, and it counts anew"); }
	{ IdleOff i; std::string s = steps(i, 0, 15, true, {14.5}) + steps(i, 0, 15, false, {14.6, 20}); bool w = i.warning(); s += steps(i, 21, 15, true, {21, 34, 35.1, 36.1});
		eq(s, std::string("w....wX"), "an app in front, or standby: not counted"); eq(w, false, "and the warning is over"); }
	{ IdleOff i; eq(steps(i, 0, 15, true, {500, 500.5, 501.1}), std::string("w.X"), "however late it is, a whole minute's warning first"); }
	{ IdleOff i; std::string s = steps(i, 0, 15, true, {14, 15, 16}); s += steps(i, 17, 15, true, {17, 31, 32}); eq(s, std::string("wX..wX"), "it did not go off: again only after a key"); }
	{ IdleOff i; i.tick(0, 0, 15, true); double a = i.next(0, 15, true); i.tick(14 * MIN, 0, 15, true); double b = i.next(0, 15, true); i.tick(15 * MIN, 0, 15, true);
		eq(a == 14 * MIN && b == 15 * MIN && i.next(0, 15, true) < 0 && i.next(0, 0, true) < 0 && i.next(0, 15, false) < 0 && i.next(5 * MIN, 15, true) == 19 * MIN, true, "when the loop has to wake for it"); }
	// the two rows in Settings, and the value kept
	set_lang("ru");
	SystemInfo info;
	auto row = [&] (const std::string &id, const UserConfig &c) { for (auto &o : options_for("home", c, info)) if (o.id == id) return o.opens ? o.valueText : "?" + o.valueText; return std::string("-"); };
	UserConfig c = fresh_config();
	std::string all;
	for (int m : IDLE_OFF_MINUTES) { c.idleOffMinutes = m; all += row("idleOff", c) + "|"; }
	eq(all, std::string("Выкл.|15 минут|30 минут|1 час|2 часа|4 часа|"), "when nothing plays: off, 15 minutes to 4 hours");
	eq(parse_config(config_json(c)).idleOffMinutes, 240, "it is kept");
	eq(parse_config(R"({"idleOffMinutes":1})").idleOffMinutes + parse_config(R"({"idleOffMinutes":"15"})").idleOffMinutes + parse_config("{}").idleOffMinutes, 0, "one not offered: off");
	std::string tv = row("tvIdleOff", c);
	info.tv_idle_hours = 4; tv += "|" + row("tvIdleOff", c);
	info.tv_idle_hours = 0; tv += "|" + row("tvIdleOff", c);
	eq(tv, std::string("-|4 часа|Выкл."), "the TV's own: only where it has it");
	// the TV's replies (webOS 10.3.2)
	const std::string now = "{\"returnValue\":true,\"settings\":{\"automaticStandBy\":\"4\"}}";
	auto desc = [] (const char *shown) { return std::string("{\"returnValue\":true,\"results\":[{\"key\":\"automaticStandBy\",\"ui\":{\"visible\":") + shown + "},\"values\":{\"arrayExt\":["
		"{\"visible\":true,\"active\":true,\"value\":\"0\"},{\"visible\":true,\"active\":true,\"value\":\"2\"},{\"visible\":true,\"active\":true,\"value\":\"4\"}]}}]}"; };
	auto own = tv_idle(now, desc("true"));
	eq(own && own->now == 4 && own->hours == std::vector<int>{2, 4}, true, "the TV's setting read");
	eq(tv_idle(now, desc("false")) || tv_idle("{\"returnValue\":false}", desc("true")) || tv_idle(now, "") || tv_idle("", ""), false, "a TV that does not have it, or does not show it");
	set_lang("en");
	eq(idle_apps_command("a.b", "c.d", 15, "Soon") + " / " + idle_apps_command("a.b", "c.d", 0, "Soon"), "sh '" + tools_dir("a.b") + "/idleoff.sh' start 15 'c.d' 'Soon' / sh '" + tools_dir("a.b") + "/idleoff.sh' stop", "the count in the apps");
	// the command, with a made-up TV
	auto run = [] (const std::string &state, const std::string &takes) {
		make_dirs("build/idle-off");
		std::string sh = "#!/bin/sh\ncase \"$3\" in *getPowerState) echo '{ \"state\": \"" + state + "\", \"returnValue\": true }';; *) echo \"$4\" >&2; case \"$4\" in *" + takes +
			"*) echo '{ \"returnValue\": true }';; *) echo '{ \"returnValue\": false }';; esac;; esac\n";
		write_file("build/idle-off/luna-send", sh);
		chmod("build/idle-off/luna-send", 0755);
		write_file("build/idle-off/run.sh", idle_off_command() + "\n");
		std::string out; char b[256];
		if (FILE *f = popen("PATH=build/idle-off:$PATH sh build/idle-off/run.sh 2>&1 >/dev/null", "r")) { while (fgets(b, sizeof b, f)) out += b; pclose(f); }
		return out;
	};
	eq(run("Active", "autoOff"), std::string("{\"reason\":\"autoOff\"}\n"), "the TV is switched off");
	eq(run("Active", "remoteKey"), std::string("{\"reason\":\"autoOff\"}\n{\"reason\":\"remoteKey\"}\n"), "a TV that does not know the reason: as the remote does");
	eq(run("Active Standby", "autoOff") + run("Suspend", "autoOff"), std::string(), "one in standby is left alone");
}

static void updates () {
	eq(sha256_hex(""), std::string("e3b0c44298fc1c149afbf4c8996fb92427ae41e4649b934ca495991b7852b855"), "sha256 of nothing");
	eq(sha256_hex("abc"), std::string("ba7816bf8f01cfea414140de5dae2223b00361a396177a9cb410ff61f20015ad"), "sha256 of abc");
	eq(sha256_hex(std::string(1000, 'a')), std::string("41edece42d63e8d9bf515a9ba6932e1c20cbc9f5a5d134645adb5db1b9737ea3"), "sha256 over several blocks");
	eq(version_newer("2.0.1", "2.0.0") && version_newer("2.0.10", "2.0.9") && version_newer("2.1", "2.0.9") && version_newer("10.0.0", "9.9.9"), true, "later versions");
	eq(version_newer("2.0.0", "2.0.0") || version_newer("2.0", "2.0.0") || version_newer("1.10.1", "2.0.0") || version_newer("2.0.0-rc", "2.0.0"), false, "not later");
	// the web version's own repository file
	std::string feed;
	read_file("repo/apps.json", feed);
	auto u = parse_update_feed(feed, "tld.my.simplelauncher");
	eq(u && !u->version.empty() && u->url.rfind("https://github.com/", 0) == 0 && u->sha256.size() == 64 && u->size > 0, true, "the repository's package read");
	eq(parse_update_feed(feed, "other.app").has_value() || parse_update_feed("{}", "tld.my.simplelauncher").has_value() || parse_update_feed("nonsense", "x").has_value(), false, "no package, no update");
	eq(parse_update_feed(R"({"packages":[{"manifest":{"id":"a","version":"2.0.1","ipkUrl":"http://x/a.ipk","ipkHash":{"sha256":"0000000000000000000000000000000000000000000000000000000000000000"}}}]})", "a").has_value(), false, "an address that is not https is not offered");
	eq(parse_update_feed(R"({"packages":[{"manifest":{"id":"a","version":"2.0.1","ipkUrl":"file:///tmp/a.ipk","ipkHash":{"sha256":"0000000000000000000000000000000000000000000000000000000000000000"}}}]})", "a", true).has_value(), true, "a test repository may name a file on the TV");
	{
		const std::string news = R"({"2.4.0":{"en":["old"]},"2.5.0":{"en":["five"],"ru":["пять"]},"2.6.0":{"en":["six a","six b"]},"2.7.0":{"en":["seven"]},"x":["bad"]})";
		eq(whats_new(news, "2.4.0", "2.6.0", "ru"), std::vector<std::string>{"six a", "six b", "пять"}, "what is new: every version after the one installed, the newest first, English where the language is missing");
		eq(whats_new(news, "2.6.0", "2.6.0", "en").empty() && whats_new("nonsense", "1", "9", "en").empty(), true, "what is new: nothing for the same version or a broken file");
		eq(whats_new_url("https://raw.githubusercontent.com/a/b/main/repo/apps.json"), std::string("https://raw.githubusercontent.com/a/b/main/repo/whatsnew.json"), "what is new lies beside the feed");
		eq(whats_new_url("file:///tmp/feed.json"), std::string(""), "a feed not named apps.json has none");
	}
	{
		// the script that installs, run with a stand-in for the TV's installer and no waiting
		char dir[] = "/tmp/launcher-install-XXXXXX";
		std::string d = mkdtemp(dir), result = d + "/r", why;
		auto run = [&] (const std::string &installer) {
			write_file(d + "/luna-send", "#!/bin/sh\ncase \"$*\" in *dev/install*) " + installer + " ;; *) echo opened >> " + d + "/opened ;; esac\n");
			write_file(d + "/sleep", "#!/bin/sh\necho x >> " + d + "/slept\nexec /bin/sleep 0.01\n");
			write_file(d + "/appinfo.json", "{\n\t\"version\": \"2.8.2\"\n}\n");
			write_file(d + "/new.ipk", "x");
			for (const char *f : {"/r", "/opened", "/slept"}) unlink((d + f).c_str());
			std::string cmd = "chmod +x " + d + "/luna-send " + d + "/sleep; PATH=" + d + ":$PATH sh -c " + "\"$S\"";
			setenv("S", install_script(d + "/new.ipk", "2.8.3", d + "/appinfo.json", result, "me").c_str(), 1);
			if (system(cmd.c_str()) != 0) return std::string("the script failed");
			std::string line, slept;
			read_file(result, line);
			read_file(d + "/slept", slept);
			int r = install_result(line, why);
			return std::to_string(r) + "|" + why + "|" + (file_exists(d + "/opened") ? "opened" : "not opened") + "|" + (file_exists(d + "/new.ipk") ? "kept" : "gone") + (slept.size() / 2 > 60 ? "|slow" : "");
		};
		const std::string set = "/usr/bin/sed 's/2.8.2/2.8.3/' " + d + "/appinfo.json > " + d + "/n; cp " + d + "/n " + d + "/appinfo.json";
		eq(run(set + "; echo '{\"state\":\"installed\"}'; exec /bin/sleep 5"), std::string("1||opened|gone"), "update: installed: the launcher is opened, the package deleted");
		eq(run("echo '{\"returnValue\":false,\"errorText\":\"not enough space\"}'"), std::string("0|not enough space|not opened|kept"), "update: refused: the installer's own reason, at once");
		// as webOS 10.3.2 says it, with the subscription going on
		eq(run("echo '{\"statusValue\":24,\"details\":{\"errorCode\":-5,\"simpleStatus\":\"install\",\"state\":\"install failed\",\"reason\":\"IPK Extraction Failure\"},\"id\":\"x\"}'; exec /bin/sleep 5"), std::string("0|IPK Extraction Failure|not opened|kept"), "update: a broken package: the reason, with no wait");
		eq(run("exit 0"), std::string("0||not opened|kept"), "update: the installer ends without a word: said after 30 s, not 4 minutes");
		eq(run("( /bin/sleep 0.1; " + set + " ) & exit 0"), std::string("1||opened|gone"), "update: luna-send ends early, the TV installs all the same");
		eq(install_result("", why), -1, "update: nothing yet");
		if (system(("rm -rf " + d).c_str()) != 0) printf("left behind: %s\n", d.c_str());
	}
	eq(update_file("/d", "2.0.1; rm"), std::string("/d/update-2.0.1rm.ipk"), "the file's name from the version, made safe");
	// a download (from a file here, through the same code)
	char dir[] = "/tmp/update-test-XXXXXX";
	if (mkdtemp(dir)) {
		std::string d = dir, src = d + "/src.bin", data;
		for (int i = 0; i < 300000; i++) data += (char)(i * 7);
		write_file(src, data);
		long last = -1, total = 0;
		HttpResult r = http_download("file://" + src, d + "/got.ipk", [&] (long done, long t) { last = done; total = t; return true; });
		eq(r.ok && sha256_file(d + "/got.ipk") == sha256_hex(data) && !file_exists(d + "/got.ipk.part"), true, "downloaded whole, the part file moved into place");
		eq(last == (long)data.size() && total == (long)data.size(), true, "progress reaches the end");
		HttpResult bad = http_download("file://" + d + "/none", d + "/x.ipk", [] (long, long) { return true; });
		HttpResult stop = http_download("file://" + src, d + "/s.ipk", [] (long, long) { return false; });
		eq(!stop.ok && stop.error == "stopped" && !file_exists(d + "/s.ipk") && !file_exists(d + "/s.ipk.part"), true, "a stopped download leaves nothing");
		eq(!bad.ok && !file_exists(d + "/x.ipk") && !file_exists(d + "/x.ipk.part"), true, "a failed download leaves nothing");
		std::string rm = "rm -rf " + d;
		if (system(rm.c_str()) != 0) {}
	}
}

// 2.1.0: the weather's hosts, the city list's order, the storage clean-up, the devices on the inputs, dimming at night
static void v210 () {
	eq(show(host_order(0)), std::string("[0,1,2]"), "weather hosts: the official one first");
	eq(show(host_order(2)), std::string("[2,0,1]"), "weather hosts: the one that answered last first");
	eq(show(host_order(9)), std::string("[0,1,2]"), "weather hosts: an unknown number is ignored");
	eq(forecast_url(1.5, 2.5, 1).rfind("https://historical-forecast-api.open-meteo.com/v1/forecast?latitude=1.500&longitude=2.500&", 0) == 0, true, "weather hosts: the same request on another host");
	eq(forecast_url(1.5, 2.5).rfind("https://api.open-meteo.com/v1/forecast?", 0) == 0, true, "weather hosts: the official one by default");
	set_weather_host(7);
	eq(weather_host(), 0, "weather hosts: a number out of the list is the first");

	set_lang("en");
	eq(region_of("ru-RU") + "," + region_of("en_gb") + "," + region_of("zh-Hans-CN") + "," + region_of("de") + "," + region_of(""), std::string("RU,GB,CN,,"), "the region of a language tag");
	auto names = [] (const std::vector<City> &list, size_t n) { std::string o; for (size_t i = 0; i < n && i < list.size(); i++) o += list[i].name + ","; return o; };
	eq(names(preset_cities("AZ", "ru"), 5), std::string("Baku,Ganja,Sumgait,Moscow,Saint Petersburg,"), "cities: the TV's country, then the language's");
	eq(names(preset_cities("IT", "ru"), 3), std::string("Rome,Milan,Moscow,"), "cities: a Russian TV in Italy starts with Italy");
	eq(names(preset_cities("AT", "de"), 4), std::string("Vienna,Berlin,Munich,Hamburg,"), "cities: the TV's country before the language's other countries");
	eq(names(preset_cities("US", "en"), 6), std::string("New York,Los Angeles,Chicago,London,Manchester,Toronto,"), "cities: English, the countries in their order");
	eq(names(preset_cities("", "ja"), 2), std::string("Tokyo,Osaka,"), "cities: without a region, the language's own");
	auto rest = preset_cities("", "ja");
	eq(rest[2].detail + "," + rest[3].detail, std::string("Armenia,Austria"), "cities: the others by the name of their country");
	eq((int)preset_cities("", "").size(), (int)preset_cities("RU", "ru").size(), "cities: the order never drops one");

	std::string dir = "/tmp/launcher-storage-test";
	system(("rm -rf " + dir + " && mkdir -p " + dir + "/icons").c_str());
	for (const char *f : {"config.json", "update-2.1.0.ipk", "update-2.1.0.ipk.part", "news.json", "weather.json", "icons/a.png", "config.json.new", "weather-host"}) write_file(dir + "/" + f, "12345");
	system(("rm -f " + dir + "/*.new.new " + dir + "/icons/*.new").c_str());
	auto short_names = [&] (std::vector<std::string> v) { for (auto &s : v) s = s.substr(dir.size() + 1); return show(v); };
	eq(short_names(rebuildable_files(dir, false)), std::string("[update-2.1.0.ipk,update-2.1.0.ipk.part,config.json.new,icons/a.png,news.json,weather.json]"), "storage: what the launcher can make again");
	eq(short_names(rebuildable_files(dir, true)), std::string("[config.json.new,icons/a.png,news.json,weather.json]"), "storage: an update being installed is kept");
	eq((int)clear_rebuildable(dir, false), 30, "storage: the bytes freed");
	eq(file_exists(dir + "/config.json") && file_exists(dir + "/weather-host") && !file_exists(dir + "/news.json"), true, "storage: the settings stay");
	eq(free_bytes(dir) > 0, true, "storage: free space is read");
	system(("rm -rf " + dir).c_str());

	auto dn = device_names(R"({"returnValue":true,"cec":{"cecDeviceList":[{"osdName":" Fire TV Stick ","portId":1},{"osdName":"PlayStation 5","physicalAddr":8192},{"osdName":"Second","portId":1},{"osdName":"","portId":3},{"portId":4}]}})");
	eq((int)dn.size(), 2, "input devices: the named ones");
	eq(dn[1] + "|" + dn[2], std::string("Fire TV Stick|PlayStation 5"), "input devices: by port id or physical address, the first on a port");
	{
		// the name in the TV's own list of inputs
		auto on = [] (const std::string &list) { return device_on(R"({"id":"HDMI_2","subList":[)" + list + "]}"); };
		const std::string bar = R"({"id":"SIMPLINK","depth":1,"cecpDevType":5,"osdName":" Soundbar "})", box = R"({"id":"SIMPLINK","depth":2,"cecpDevType":4,"osdName":"PlayStation 5"})";
		eq(on(box) + "|" + on(bar + "," + box) + "|" + on(bar), std::string("PlayStation 5|PlayStation 5|Soundbar"), "input devices: the player's name, a soundbar's only when it is alone");
		eq(on("") + on(R"(null,5,{"id":"URCU","osdName":"x"},{"id":"SIMPLINK","osdName":" "},{"id":"SIMPLINK","osdName":7},{"id":"SIMPLINK","cecpDevType":0,"osdName":"TV"},{"id":"SIMPLINK"})") + device_on("no json") + device_on(R"({"subList":5})") + device_on("{}"), std::string(), "input devices: no name");
	}
	{
		// the reply of an LG NANO916NA with a box behind a soundbar on HDMI 3, and what is made of others
		auto inputs = [] (const std::string &list) { return R"({"returnValue":true,"devices":[{"appId":"com.webos.app.hdmi1","subList":[{"id":"URCU"}]},{"appId":"com.webos.app.hdmi2","subList":[{"id":"SIMPLINK","depth":1,"cecpDevType":4,"uniqueId":8,"physicalAddress":8192}]},{"appId":"com.webos.app.hdmi3","subList":[)" + list + "]}]}"; };
		auto on3 = [&] (const std::string &list) { return player_behind(inputs(list), "com.webos.app.hdmi3"); };
		const std::string bar = R"({"id":"SIMPLINK","depth":1,"cecpDevType":5,"uniqueId":5,"physicalAddress":12288})", bar_no = R"({"id":"SIMPLINK","depth":1,"cecpDevType":5,"uniqueId":5})";
		auto box = [] (const std::string &rest) { return R"({"id":"SIMPLINK",)" + rest + "}"; };
		const std::string full = R"({"PhysicalAddress":"3100","id":"uniqueId","value":"1"})", bare = R"({"id":"uniqueId","value":"1"})", none;
		eq(on3(box(R"("depth":2,"cecpDevType":1,"uniqueId":1,"physicalAddress":12544)") + "," + bar), full, "HDMI: the one player behind a soundbar");
		eq(on3(box(R"("depth":"2","cecpDevType":"4","uniqueId":"1","physicalAddress":"0x3100")") + "," + bar), full, "HDMI: numbers given as text");
		for (const char *a : {"\"3.1.0.0\"", "\"3100\"", "\"12544\""}) eq(on3(box(std::string(R"("depth":2,"cecpDevType":4,"uniqueId":1,"physicalAddress":)") + a) + "," + bar), full, "HDMI: an address written another way");
		eq(on3(box(R"("cecpDevType":4,"uniqueId":1,"physicalAddress":12544)")), full, "HDMI: the address alone says it is behind something");
		eq(on3(bar_no + "," + box(R"("depth":2,"cecpDevType":4,"uniqueId":1)")), bare, "HDMI: no addresses, the receiver in the list");
		eq(player_behind(inputs(""), "com.webos.app.hdmi1") + player_behind(inputs(""), "com.webos.app.hdmi2") + on3("") + on3(bar), none, "HDMI: nothing behind a receiver: the plain input");
		eq(on3(bar + "," + box(R"("depth":2,"cecpDevType":4,"uniqueId":1,"physicalAddress":12544)") + "," + box(R"("depth":2,"cecpDevType":4,"uniqueId":2,"physicalAddress":12800)")), none, "HDMI: two players: not chosen between");
		for (const char *bad : {R"("depth":2,"cecpDevType":5,"uniqueId":1,"physicalAddress":12544)", R"("depth":3,"cecpDevType":4,"uniqueId":1,"physicalAddress":12544)", R"("depth":2,"cecpDevType":4,"uniqueId":5,"physicalAddress":12544)",
				R"("depth":2,"cecpDevType":4,"uniqueId":255,"physicalAddress":12544)", R"("depth":2,"cecpDevType":4,"uniqueId":-1,"physicalAddress":12544)", R"("depth":2,"cecpDevType":4,"physicalAddress":12544)", R"("depth":2,"cecpDevType":4,"uniqueId":[1],"physicalAddress":12544)",
				R"("depth":2,"cecpDevType":4,"uniqueId":1,"physicalAddress":8448)", R"("depth":2,"cecpDevType":4,"uniqueId":1,"physicalAddress":12560)", R"("depth":2,"cecpDevType":4,"uniqueId":1,"physicalAddress":"junk")", R"("depth":2,"cecpDevType":4,"uniqueId":1,"physicalAddress":65535)"})
			eq(on3(bar + "," + box(bad)), none, "HDMI: a device that is not clear: the plain input");
		eq(on3(R"(null,5,{"id":"SIMPLINK"})") + player_behind("no json", "com.webos.app.hdmi3") + player_behind(R"({"devices":5})", "com.webos.app.hdmi3") + player_behind(R"({"devices":[{"appId":"com.webos.app.hdmi3","subList":"x"}]})", "com.webos.app.hdmi3"), none, "HDMI: other replies");
		eq(hdmi_port("com.webos.app.hdmi4") * 100 + hdmi_port("com.webos.app.livetv") + hdmi_port("com.webos.app.hdmi") + hdmi_port("com.webos.app.hdmi12"), 400, "HDMI: which apps are inputs");
	}
	eq((int)device_names("** Message: something\n{\"returnValue\":false}").size() + (int)device_names("").size() + (int)device_names("{\"cec\":5}").size(), 0, "input devices: another reply gives none");

	// 21 June 2026 12:00 UTC and 21 December 2026 00:00 UTC over Berlin; the equinox at noon on the equator
	double june = 1782043200, december = 1797811200, equinox = 1773964800 + 12 * 3600;
	eq(std::fabs(sun_elevation(june, 52.52, 13.405) - 58.9) < 1.5, true, "sun: high at a summer noon");
	eq(sun_elevation(december, 52.52, 13.405) < -55, true, "sun: far under the horizon on a winter night");
	eq(sun_elevation(equinox, 0, 0) > 87, true, "sun: overhead at the equator at the equinox");
	eq(night_level(10) == 0 && night_level(-3) == 0.5 && night_level(-20) == 1, true, "night: from the horizon down to 6 degrees under it");
	std::tm t{};
	t.tm_hour = 18; double six = night_level_by_clock(t);
	t.tm_hour = 19; double seven = night_level_by_clock(t);
	t.tm_hour = 6; double morning = night_level_by_clock(t);
	t.tm_hour = 7; double day = night_level_by_clock(t);
	eq(six == 0 && seven == 1 && morning == 1 && day == 0, true, "night by the clock: 19:00 to 7:00");

	UserConfig c = parse_config(R"({"wallpaper":{"mode":"image","path":"/a.jpg","dim":"night","dimStrength":57}})");
	eq(c.wallpaper.dim + "|" + std::to_string(c.wallpaper.dimStrength), std::string("night|60"), "dimming is read, its strength on a step");
	eq(parse_config(R"({"wallpaper":{"dim":"dusk"}})").wallpaper.dim + "|" + std::to_string(parse_config("{}").wallpaper.dimStrength), std::string("off|40"), "dimming: off and 40% by default");
	eq(parse_config(config_json(c)).wallpaper.dim, std::string("night"), "dimming is saved");
}

void collection () {
	std::string h64(64, 'a');
	auto photo = [&] (const std::string &id, const std::string &group, const std::string &url, const std::string &sum) {
		return "{\"id\":\"" + id + "\",\"group\":\"" + group + "\",\"title\":\"T " + id + "\",\"author\":\"A\",\"licence\":\"CC BY 4.0\",\"url\":\"" + url +
			"\",\"sha256\":\"" + sum + "\",\"thumb\":\"https://x/t.jpg\",\"thumbSha256\":\"" + h64 + "\",\"size\":700000}";
	};
	std::string list = "{\"version\":1,\"photos\":[" + photo("m1", "mountains", "https://x/m1.jpg", h64) + "," + photo("n1", "nature", "http://x/n1.jpg", h64) + "," +
		photo("s1", "space", "https://x/s1.jpg", "abc") + "," + photo("../x", "space", "https://x/x.jpg", h64) + "," + photo("c1", "cities", "https://x/c1.jpg", h64) + "," +
		photo("m1", "mountains", "https://x/again.jpg", h64) + "," + photo("s2", "space", "file:///tmp/s2.jpg", h64) + "," +
		photo("s3", "space", "http://127.0.0.1:8765/s3.jpg", h64) + "," + photo("s4", "space", "http://example.com/s4.jpg", h64) + "]}";
	auto ids = [] (const std::vector<CollectionPhoto> &v) { std::string o; for (auto &p : v) o += p.id + ","; return o; };
	eq(ids(parse_collection(list)), std::string("m1,"), "collection: only photos that can be checked, once each, in a known group");
	eq(ids(parse_collection(list, true)), std::string("m1,s2,s3,"), "collection: a test list may name files or a server on the TV, nothing else without https");
	auto c = parse_collection(list);
	eq(c[0].title + "|" + c[0].licence + "|" + std::to_string(c[0].size), std::string("T m1|CC BY 4.0|700000"), "collection: the photo's details");
	eq((int)parse_collection("").size() + (int)parse_collection("{\"photos\":5}").size(), 0, "collection: a broken list gives none");

	std::string dir = "/tmp/launcher-collection-test";
	system(("rm -rf " + dir + " && mkdir -p " + dir + "/collection " + dir + "/collection-thumbs").c_str());
	for (const char *f : {"collection/m1.jpg", "collection/n1.jpg", "collection/s1.jpg.part", "collection-thumbs/m1.jpg", "config.json"}) write_file(dir + "/" + f, "12345");
	auto unused = unused_collection_files(dir, {collection_file(dir, "m1")});
	std::sort(unused.begin(), unused.end());
	for (auto &u : unused) u = u.substr(dir.size() + 1);
	eq(show(unused), std::string("[collection/n1.jpg,collection/s1.jpg.part]"), "collection: what is not the wallpaper goes");
	auto rb = rebuildable_files(dir, false);
	eq(std::find(rb.begin(), rb.end(), dir + "/collection-thumbs/m1.jpg") != rb.end() && std::find(rb.begin(), rb.end(), dir + "/collection/m1.jpg") == rb.end(), true,
		"storage: the previews of the collection can be made again, its photos in use are kept");
	system(("rm -rf " + dir).c_str());

	// the store: wanted pictures download in the background (here, from files), the unwanted are deleted when asked
	std::string data = "/tmp/launcher-store-test", src = "/tmp/launcher-store-src";
	system(("rm -rf " + data + " " + src + " && mkdir -p " + data + " " + src).c_str());
	write_file(src + "/a.jpg", "picture a");
	write_file(src + "/b.jpg", "picture b");
	auto entry = [&] (const std::string &id) {
		return "{\"id\":\"" + id + "\",\"group\":\"space\",\"url\":\"file://" + src + "/" + id + ".jpg\",\"sha256\":\"" + sha256_file(src + "/" + id + ".jpg") +
			"\",\"thumb\":\"file://" + src + "/" + id + ".jpg\",\"thumbSha256\":\"" + h64 + "\",\"size\":9}";
	};
	write_file(data + "/list.json", "{\"photos\":[" + entry("a") + "," + entry("b") + "]}");
	write_file(data + "/collection-feed", "file://" + data + "/list.json\n");
	make_dirs(collection_dir(data));
	write_file(collection_file(data, "old"), "an old one");
	CollectionStore store;
	store.set_data_dir(data);
	std::vector<std::string> arrived;
	store.on_arrived = [&] (const std::string &path) { arrived.push_back(base_name(path)); };
	store.set_wanted({collection_file(data, "a")});
	store.set_ticked({collection_file(data, "b")});
	eq(store.missing(), 2, "store: two wanted, none on the TV");
	for (int i = 0; i < 5; i++) run_posted();
	eq(show(arrived), std::string("[b.jpg,a.jpg]"), "store: the list is read, then the gallery's ticks come first, one at a time");
	eq(store.missing() == 0 && file_exists(collection_file(data, "a")) && store.state("a") == CollectionStore::State::none, true, "store: all on the TV");
	store.set_ticked({});
	store.prune();
	run_posted();
	eq(!file_exists(collection_file(data, "b")) && !file_exists(collection_file(data, "old")) && file_exists(collection_file(data, "a")), true,
		"store: what is not wanted is deleted, the wallpaper's picture stays");

	// a photo made again (another size in the list) is downloaded again at the next start; the others stay as they are
	write_file(src + "/a.jpg", "picture a, sharper");
	std::string again = entry("a");
	again.replace(again.find("\"size\":9"), 8, "\"size\":18");
	write_file(data + "/list.json", "{\"photos\":[" + again + "," + entry("b") + "]}");
	CollectionStore next;
	next.set_data_dir(data);
	arrived.clear();
	next.on_arrived = [&] (const std::string &path) { arrived.push_back(base_name(path)); };
	next.set_wanted({collection_file(data, "a")});
	eq(next.missing(), 0, "store: the wallpaper's picture is on the TV");
	for (int i = 0; i < 5; i++) run_posted();
	std::string got;
	read_file(collection_file(data, "a"), got);
	eq(show(arrived) + " " + got, std::string("[a.jpg] picture a, sharper"), "store: the list is read even so, and a photo that changed in it comes again");
	{
		// the list kept from the last time: read from the TV for a day (here nothing could be downloaded)
		const std::string kept = "/tmp/launcher-kept-list-test";
		system(("rm -rf " + kept + " && mkdir -p " + kept).c_str());
		write_file(collection_list_file(kept), "{\"photos\":[" + photo("m1", "mountains", "https://x/m1.jpg", h64) + "]}");
		CollectionStore s;
		s.set_data_dir(kept);
		s.read_list();
		run_posted();
		eq(s.listed() && s.photo("m1") != nullptr, true, "store: the list kept on the TV is used for a day");
		auto rebuilt = rebuildable_files(kept, false);
		eq((int)rebuilt.size(), 1, "storage: the kept list can be read again");
		system(("rm -rf " + kept).c_str());
	}
	// just installed: all the mountains of the list, the one in the package on the screen at once, the others downloaded after it,
	// also when the network comes later than the launcher
	std::string real;
	read_file("repo/wallpapers.json", real);
	std::set<std::string> listed, first;
	auto photos = parse_collection(real);
	for (auto &p : photos) if (p.group == "mountains") listed.insert(collection_file(data, p.id));
	auto paths = first_wallpaper(data);
	first.insert(paths.begin(), paths.end());
	eq(!listed.empty() && first == listed && paths.size() == listed.size(), true, "first start: the wallpaper is every mountain of the collection's list, once");
	std::string packed_id = base_name(paths[0]).substr(0, base_name(paths[0]).size() - 4);
	auto packed = std::find_if(photos.begin(), photos.end(), [&] (const CollectionPhoto &p) { return p.id == packed_id; });
	eq(packed != photos.end() && sha256_file("assets/app/first-wallpaper.jpg") == packed->sha256, true, "first start: the package's photo is the list's own");
	UserConfig fresh = fresh_config();
	fresh.wallpaper.mode = "pictures"; fresh.wallpaper.paths = paths; fresh.wallpaper.path = paths[0];
	UserConfig back = parse_config(config_json(fresh));
	eq(back.wallpaper.mode == "pictures" && back.wallpaper.paths == paths && back.glassKind == "liquid" && back.frost == 20 && back.plates == "neutral", true, "first start: the settings are the same at the next start");

	system(("rm -rf " + data + "/collection").c_str());
	eq(place_first_photo("assets/app/first-wallpaper.jpg", data) && file_exists(paths[0]), true, "first start: the package's photo is put in place");
	std::string mountains = "{\"photos\":[";
	for (auto &path : paths) {
		std::string id = base_name(path).substr(0, base_name(path).size() - 4);
		if (path == paths[0]) system(("cp assets/app/first-wallpaper.jpg " + src + "/" + id + ".jpg").c_str());
		else write_file(src + "/" + id + ".jpg", "picture " + id);
		std::string e = entry(id);
		e.replace(e.find("\"size\":9"), 8, "\"size\":" + std::to_string(file_size(src + "/" + id + ".jpg")));
		mountains += (path == paths[0] ? "" : ",") + e;
	}
	system(("rm -f " + data + "/list.json").c_str());         // no network yet
	CollectionStore fresh_store;
	fresh_store.set_data_dir(data);
	arrived.clear();
	fresh_store.on_arrived = [&] (const std::string &path) { arrived.push_back(base_name(path)); };
	fresh_store.set_wanted(paths);
	fresh_store.prune();
	for (int i = 0; i < 3; i++) run_posted();
	eq(fresh_store.missing(), (int)paths.size() - 1, "first start, no network: only the package's photo is there, and it stays");
	write_file(data + "/list.json", mountains + "]}");
	fresh_store.tick();
	for (int i = 0; i < 3; i++) run_posted();
	eq((int)arrived.size(), 0, "first start: not asked again at once");
	fresh_store.tick(60000);
	for (int i = 0; i < 80; i++) run_posted();
	eq(fresh_store.missing() == 0 && arrived.size() == paths.size() - 1, true, "first start: a minute later all the others come, and the package's is not downloaded again");
	system(("rm -rf " + data + " " + src).c_str());
}

/** The page for a phone: what may ask, and what its changes do to the settings. */
void phone () {
	WebRequest r;
	eq(parse_request("GET /photo?name=a%20b.jpg&s HTTP/1.1\r\nHost: 192.168.1.5:8788\r\nX-Launcher:  1 ", r), true, "phone: a request is read");
	eq(r.path + "|" + r.query["name"] + "|" + r.headers["x-launcher"], std::string("/photo|a b.jpg|1"), "phone: its path, query and headers");
	eq(parse_request("PUT / HTTP/1.1", r) || parse_request("GET http://x/ HTTP/1.1", r) || parse_request("nonsense", r), false, "phone: anything else is refused");
	auto from = [] (const std::string &host, const std::string &origin) { WebRequest q; q.headers["host"] = host; if (!origin.empty()) q.headers["origin"] = origin; return same_site(q); };
	eq(from("192.168.1.5:8788", "") && from("192.168.1.5:8788", "http://192.168.1.5:8788"), true, "phone: its own page is answered");
	eq(from("tv.evil.example:8788", "") || from("192.168.1.5:8788", "https://evil.example") || from("192.168.1.5:8788", "null"), false, "phone: another site's is not");
	eq(private_address(0xC0A80105) && private_address(0x0A000001) && private_address(0xAC1F0001) && !private_address(0xAC200001) && !private_address(0x08080808), true, "phone: only the home network");

	const std::string data = "/tmp/launcher-phone-test";
	system(("rm -rf " + data + " && mkdir -p " + data + "/photos " + data + "/own-icons").c_str());
	CollectionStore store;
	UserConfig c = fresh_config();
	auto ask = [&] (const std::string &body) { return phone_change(body, c, store, data); };
	std::string link = "https://calendar.google.com/calendar/ical/x/private-1/basic.ics";
	eq(ask("{\"op\":\"calendar.add\",\"url\":\" webcal" + link.substr(5) + "\"}") + c.calendar.sources[0], link, "phone: a calendar's link is added, webcal:// as https://");
	eq(c.calendar.on, true, "phone: and the calendar shows");
	eq(ask("{\"op\":\"calendar.add\",\"url\":\"/media/developer/x.ics\"}").empty(), false, "phone: a file on the TV is not added from the phone");
	eq(ask("{\"op\":\"nope\"}").empty() || ask("[]").empty() || ask("{").empty(), false, "phone: an unknown change is refused");
	ask(R"({"op":"app.name","key":"netflix","name":" Кино\n ","original":"Netflix"})");
	eq(c.names["netflix"], std::string("Кино"), "phone: a tile's own name");
	ask(R"({"op":"app.name","key":"netflix","name":"Netflix","original":"Netflix"})");
	eq((int)c.names.count("netflix"), 0, "phone: the TV's name typed again is not one's own");
	eq(ask(R"({"op":"link.add","url":"www.site.example/x","name":""})") + c.links[0].title + " " + c.links[0].url, std::string("site.example https://www.site.example/x"), "phone: a web page, named after its site");
	eq(ask(R"j({"op":"link.add","url":"javascript:alert(1)","name":"x"})j").empty(), false, "phone: not any address");

	// the icon style, and a tile that keeps its own colours
	eq(ask(R"({"op":"icons.style","id":"glass"})") + c.iconStyle, std::string("glass"), "phone: the icon style");
	eq(ask(R"({"op":"icons.style","id":"neon"})").empty() || c.iconStyle != "glass", false, "phone: not one there is none of");
	ask(R"({"op":"app.plain","key":"now.tv","on":true})"); ask(R"({"op":"app.plain","key":"now.tv","on":true})");
	eq(show(c.plainIcons), std::string("[now.tv]"), "phone: a tile keeps its own colours");
	ask(R"({"op":"app.plain","key":"now.tv","on":false})");
	eq(show(c.plainIcons), std::string("[]"), "phone: and no longer");

	// one's own photo joins what is chosen, whatever that is
	std::string own = own_photos_dir(data) + "/photo-1.jpg";
	write_file(own, "x");
	set_wallpaper_pictures(c.wallpaper, {"/media/a.jpg"});
	eq(c.wallpaper.mode, std::string("image"), "phone: one picture");
	ask(R"({"op":"wall.own","name":"photo-1.jpg","on":true})");
	eq(show(c.wallpaper.paths) + c.wallpaper.mode, "[/media/a.jpg," + own + "]pictures", "phone: a photo joins the picture that was there");
	ask(R"({"op":"wall.other"})");
	eq(c.wallpaper.mode + c.wallpaper.path, "image" + own, "phone: the pictures from elsewhere go, one's own stays");
	eq(ask(R"({"op":"wall.delete","name":"../config.json"})").empty(), false, "phone: a photo's name is no path");
	ask(R"({"op":"wall.own","name":"photo-1.jpg","on":false})");
	eq(c.wallpaper.mode, std::string("gradient"), "phone: none left: the default background");

	// Outlook names the zones as Windows does: 10:00 in Berlin in winter is 09:00 UTC, whatever the TV's own zone
	for (const char *zone : {"W. Europe Standard Time", "\"W. Europe Standard Time\"", "Europe/Berlin"}) {
		std::string ics = std::string("BEGIN:VCALENDAR\r\nBEGIN:VEVENT\r\nUID:1\r\nDTSTART;TZID=") + zone + ":20270112T100000\r\nDTEND;TZID=" + zone + ":20270112T110000\r\nSUMMARY:x\r\nEND:VEVENT\r\nEND:VCALENDAR\r\n";
		auto found = expand_ics(ics, 1799700000000LL, 1799800000000LL);
		eq(found.size() == 1 ? found[0].start : 0, 1799744400000LL, "calendar: an event in Outlook's name of a zone is at its hour");
	}
	auto feed = [] (const std::string &href, const std::string &page) { return feed_of_page("<html><LINK rel=\"alternate\" type=\"application/rss+xml\" " + href + "></html>", page); };
	eq(feed("href=\"/rss?a=1&amp;b=2\"", "https://site.example/news/"), std::string("https://site.example/rss?a=1&b=2"), "news: the feed a page names, from the site's root");
	eq(feed("href='feed.xml'", "https://site.example/blog/"), std::string("https://site.example/blog/feed.xml"), "news: beside the page");
	eq(feed("href=//cdn.example/f", "https://site.example"), std::string("https://cdn.example/f"), "news: on another host");
	eq(feed_of_page("<link rel=\"stylesheet\" href=\"/a.css\">", "https://site.example") + feed("href=\"javascript:x\"", ""), std::string(""), "news: a page with no feed");

	// the copy and back
	std::string png = std::string("\x89PNG\r\n\x1A\n", 8) + std::string(100, '\0');
	write_file(data + "/own-icons/0123456789abcdef.png", png);
	c.icons["netflix"] = "0123456789abcdef.png";
	UserConfig back;
	std::map<std::string, std::string> icons;
	eq(read_backup(backup_json(c, data, "1"), back, icons) && same_config(back, c) && icons["0123456789abcdef.png"] == png, true, "phone: the settings and the icons come back from a copy");
	eq(read_backup("{\"config\":{}}", back, icons) || read_backup("x", back, icons), false, "phone: another file is not a copy");
	UserConfig odd = parse_config(R"({"icons":{"a":"../../x.png"},"links":[{"id":"netflix","url":"https://a.b","title":"x"},{"id":"link:abcdef12","url":"file:///etc","title":"x"}],"names":{"a":5}})");
	eq(odd.icons.empty() && odd.links.empty() && odd.names.empty(), true, "phone: nothing odd gets in through the settings file");
	system(("rm -rf " + data).c_str());
}

/** The logo alone out of an icon (Icon style). */
void logos () {
	auto icon = [] (std::array<int, 4> ground) { Pixels p; p.w = p.h = 100; for (int i = 0; i < 10000; i++) for (int v : ground) p.rgba.push_back((unsigned char)v); return p; };
	auto box = [] (Pixels &p, int x, int y, int w, int h, std::array<int, 3> c) { for (int j = y; j < y + h; j++) for (int i = x; i < x + w; i++) { for (int k = 0; k < 3; k++) p.rgba[(j * 100 + i) * 4 + k] = (unsigned char)c[k]; p.rgba[(j * 100 + i) * 4 + 3] = 255; } };
	auto alpha = [] (const std::shared_ptr<Pixels> &p, int x, int y) { return p ? (int)p->rgba[((size_t)y * p->w + x) * 4 + 3] : -1; };
	auto size = [] (const std::shared_ptr<Pixels> &p) { return p ? std::to_string(p->w) + "x" + std::to_string(p->h) : std::string("none"); };

	Pixels red = icon({255, 255, 255, 255});          // a white triangle's place in a red button on white, a dark word beside it
	box(red, 10, 30, 40, 40, {255, 0, 0}); box(red, 25, 45, 10, 10, {255, 255, 255}); box(red, 60, 30, 30, 40, {30, 30, 30});
	auto a = logo_shape(red);
	eq(size(a), std::string("82x42"), "logo: cut to its edges");
	eq(alpha(a, 6, 6) > 250 && alpha(a, 60, 20) > 250 && alpha(a, 20, 20) < 5 && alpha(a, 45, 20) < 5, true, "logo: both its colours are of it, the hole in it and the gap are not");

	Pixels clear = icon({0, 0, 0, 0});
	box(clear, 30, 30, 40, 40, {0, 0, 0});
	eq(size(logo_shape(clear)), std::string("42x42"), "logo: on a see-through icon, a black one too");

	Pixels glow = icon({0, 20, 20, 255});             // a bright bar in a soft glow
	for (int y = 0; y < 100; y++) for (int x = 0; x < 100; x++) { int v = std::max(0, 90 - 3 * std::max(std::abs(x - 50), std::abs(y - 50))); box(glow, x, y, 1, 1, {v, 20 + v, 20 + v}); }
	box(glow, 25, 42, 50, 16, {255, 255, 255});
	eq(size(logo_shape(glow)), std::string("52x18"), "logo: a glow round it is left out");

	Pixels photo = icon({40, 80, 120, 255});
	box(photo, 4, 4, 92, 92, {200, 180, 60});
	eq(size(logo_shape(photo)) + size(logo_shape(icon({9, 9, 9, 255}))), std::string("nonenone"), "logo: a picture has none, nor has one plain colour");
	float w, h, w2, h2;
	logo_size(100, 100, 200, w, h); logo_size(400, 100, 200, w2, h2);
	eq(w2 > w && h2 < h && w2 <= 152 && h <= 120, true, "logo: a wide one is wider and lower than a square one, all within the tile");
	eq(shape_png(*a).substr(1, 3), std::string("PNG"), "logo: as a PNG file");
}

/** The slideshow's order (ui/deck.h). */
void deck () {
	std::mt19937 rng(7);
	S files = {"a", "b", "c", "d", "e"}, got;
	std::string last;
	Deck d;
	for (int i = 0; i < 6; i++) got.push_back(last = d.next(files, last, false, rng));
	eq(got, S{"a", "b", "c", "d", "e", "a"}, "slideshow: in the list's order");
	bool all = true, twice = false, listed = true;
	for (int round = 0; round < 200; round++) {
		S seen;
		for (int i = 0; i < 5; i++) { std::string n = d.next(files, last, true, rng); twice = twice || n == last; seen.push_back(last = n); }
		listed = listed && seen == files;
		std::sort(seen.begin(), seen.end());
		all = all && seen == files;
	}
	eq(S{show(all), show(twice), show(listed)}, S{"true", "false", "false"}, "shuffled: every one once before any again, none twice in a row");
	// the saver shuffles by turns with a slideshow in the list's order: still never the same one again
	for (int i = 0; i < 500; i++) { std::string n = d.next(files, last, i / 3 % 2, rng); twice = twice || n == last; last = n; }
	eq(show(twice), std::string("false"), "in order and shuffled by turns: none twice in a row");
	eq(d.next({"x"}, "x", true, rng) + d.next({}, "x", true, rng), std::string("x"), "one picture, and none");
}

int main () {
	deck();
	logos();
	phone();
	v210();
	collection();
	updates();
	quick();
	sleep_timer();
	idle_off();
	homemode();
	gallery();
	uninstall();
	settings();
	quote();
	feeds();
	calendar();
	weather();
	plates();
	rows();
	apporder();
	tileorder();
	boardlayout();
	arrange();
	row_plate();
	config();
	dates();
	printf("%d passed, %d failed\n", passes, fails);
	return fails ? 1 : 0;
}
