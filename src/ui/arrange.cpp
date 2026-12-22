#include "ui/arrange.h"

#include "data/config.h"

#include <algorithm>
#include <cmath>
#include <numeric>

namespace {

const CardId ORDER[] = {CardId::clock, CardId::weather, CardId::calendar, CardId::news, CardId::quote};

ARect bbox (const Placement &p, const std::vector<CardId> &ids) {
	int x0 = 1 << 30, y0 = 1 << 30, x1 = -(1 << 30), y1 = -(1 << 30);
	for (auto id : ids) {
		const ARect &r = p.at(id);
		x0 = std::min(x0, r.x); y0 = std::min(y0, r.y); x1 = std::max(x1, r.x + r.w); y1 = std::max(y1, r.y + r.h);
	}
	return {x0, y0, x1 - x0, y1 - y0};
}

bool has (const std::vector<CardId> &v, CardId id) { return std::find(v.begin(), v.end(), id) != v.end(); }

// How far `r` can go that way (dx, dy): to the area's edge, or to 40 px from the nearest card ahead of it in its band (closer than
// the gap the other way); `touching`: the cards it is already a gap from that way.
int room_toward (const Placement &p, CardId id, const ARect &r, int dx, int dy, const Area &a, std::vector<CardId> *touching = nullptr) {
	int room = dx > 0 ? a.x + a.w - (r.x + r.w) : dx < 0 ? r.x - a.x : dy > 0 ? a.y + a.h - (r.y + r.h) : r.y - a.y;
	room = std::max(0, room);
	for (auto &o : p) {
		if (o.first == id) continue;
		const ARect &b = o.second;
		bool band = dx ? b.y < r.y + r.h + ARRANGE_GAP && r.y < b.y + b.h + ARRANGE_GAP : b.x < r.x + r.w + ARRANGE_GAP && r.x < b.x + b.w + ARRANGE_GAP;
		if (!band) continue;
		int d = dx > 0 ? b.x - (r.x + r.w) : dx < 0 ? r.x - (b.x + b.w) : dy > 0 ? b.y - (r.y + r.h) : r.y - (b.y + b.h);
		if (d < 0) continue;          // behind it
		d -= ARRANGE_GAP;
		if (d <= 0) { if (touching) touching->push_back(o.first); d = 0; }
		room = std::min(room, d);
	}
	return room;
}

// The blocks trade sides: `mine` (the picked-up card and what goes with it) and `theirs` (what is in its way).
Placement swap_blocks (const Placement &p, const std::vector<CardId> &mine, const std::vector<CardId> &theirs, int dx, int dy) {
	ARect gm = bbox(p, mine), gt = bbox(p, theirs);
	int mo = 0, to = 0;
	if (dx > 0) { to = gm.x - gt.x; mo = gt.w + ARRANGE_GAP; }
	if (dx < 0) { to = gm.x + gm.w - (gt.x + gt.w); mo = -(gt.w + ARRANGE_GAP); }
	if (dy > 0) { to = gm.y - gt.y; mo = gt.h + ARRANGE_GAP; }
	if (dy < 0) { to = gm.y + gm.h - (gt.y + gt.h); mo = -(gt.h + ARRANGE_GAP); }
	Placement out = p;
	auto shift = [&] (CardId id, int d) { ARect &r = out[id]; if (dx) r.x += d; else r.y += d; };
	for (auto id : mine) shift(id, mo);
	for (auto id : theirs) shift(id, to);
	return out;
}

ARect clamp_into (ARect r, const Area &a) {
	r.w = std::min(r.w, a.w);
	r.h = std::min(r.h, a.h);
	r.x = std::max(a.x, std::min(r.x, a.x + a.w - r.w));
	r.y = std::max(a.y, std::min(r.y, a.y + a.h - r.h));
	return r;
}

// the size a card is put at when it gets a place of its own (the clock: as in the automatic layout)
ARect wanted (CardId id, const Area &a, const CardSizes &s) {
	int w = id == CardId::weather || id == CardId::clock ? 880 : id == CardId::calendar ? 600 : 560;
	int h = id == CardId::calendar ? a.h : id == CardId::news ? 400 : id == CardId::quote ? 160
		: id == CardId::clock ? clock_height(s.clock, false) : arranged_weather_height(s.weatherDetail, s.cardSize);
	return {a.x, a.y, w, h};
}

// `id` at `c`: the cards in its way that way (dx, dy) move on just far enough, and the ones they then reach too; none when that
// takes any of them out of the area
std::optional<Placement> push_aside (const Placement &p, CardId id, const ARect &c, int dx, int dy, const Area &a) {
	Placement m = p;
	m[id] = c;
	std::vector<CardId> moved{id};
	for (int round = 0; round < 8; round++) {
		bool any = false;
		for (size_t i = 0; i < moved.size(); i++) {
			const ARect b = m.at(moved[i]);
			for (auto &o : m) {
				if (o.first == id || o.first == moved[i] || !near(b, o.second)) continue;
				ARect &r = o.second;
				int d = dx > 0 ? b.x + b.w + ARRANGE_GAP - r.x : dx < 0 ? r.x + r.w + ARRANGE_GAP - b.x
					: dy > 0 ? b.y + b.h + ARRANGE_GAP - r.y : r.y + r.h + ARRANGE_GAP - b.y;
				if (d <= 0) continue;
				if (dx) r.x += dx * d; else r.y += dy * d;
				if (!has(moved, o.first)) moved.push_back(o.first);
				any = true;
			}
		}
		if (!any) break;
	}
	if (!valid(m, a)) return std::nullopt;
	return m;
}

}  // namespace

Area widget_area (int row_top) {
	Area a;
	int top = (int)std::lround((row_top - BOARD_HEIGHT) / 2.0);      // as board_top
	if (top >= BOARD_MIN_TOP) {
		int more = std::max(0, top - BOARD_CELL) / BOARD_CELL;
		a.y = top - more * BOARD_CELL;
		a.h = BOARD_HEIGHT + 2 * more * BOARD_CELL;
	} else {
		a.y = BOARD_MIN_TOP;
		a.h = std::max(5, (row_top - 2 * BOARD_MIN_TOP) / BOARD_CELL) * BOARD_CELL;
	}
	return a;
}

ARect on_grid (const ARect &r, const Area &a) {
	auto line = [] (int v) { return (int)std::lround(v / (double)BOARD_CELL) * BOARD_CELL; };
	int x0 = line(r.x - a.x), y0 = line(r.y - a.y);
	int x1 = line(r.x + r.w + ARRANGE_GAP - a.x), y1 = line(r.y + r.h + ARRANGE_GAP - a.y);
	return clamp_into({a.x + x0, a.y + y0, std::max(BOARD_CELL, x1 - x0 - ARRANGE_GAP), std::max(BOARD_CELL, y1 - y0 - ARRANGE_GAP)}, a);
}

int arranged_weather_height (int detail, int card_size) {
	if (detail < 2) return weather_height(detail, card_size);
	// as draw_weather lays it out: 26 above, the now line, 6, the hours' curve (150), 6, the days, 26 below
	double k = card_size / 100.0;
	return (int)std::ceil((26 + 68 * k + 6 + 150 + 6 + 92 * k + 13 + 28 + 26) / BOARD_CELL - 1e-6) * BOARD_CELL;
}

int min_width (CardId id) {
	switch (id) {
		case CardId::weather: return 520;
		case CardId::calendar: return 480;
		case CardId::news: return 440;
		case CardId::clock: return 400;      // its digits fit the card (ui/clock.cpp: fit_clock)
		default: return 400;
	}
}

int min_height (CardId id, const CardSizes &s) {
	if (id == CardId::weather) return arranged_weather_height(0, s.cardSize);
	return id == CardId::calendar ? 320 : id == CardId::news ? 280 : id == CardId::clock ? 120 : 160;
}

bool inside (const ARect &r, const Area &a) {
	return r.x >= a.x - 1 && r.y >= a.y - 1 && r.x + r.w <= a.x + a.w + 1 && r.y + r.h <= a.y + a.h + 1;
}

bool near (const ARect &a, const ARect &b) {
	const int g = ARRANGE_GAP - 1;
	return a.x - g < b.x + b.w && b.x < a.x + a.w + g && a.y - g < b.y + b.h && b.y < a.y + a.h + g;
}

bool valid (const Placement &p, const Area &a) {
	for (auto i = p.begin(); i != p.end(); ++i) {
		if (!inside(i->second, a)) return false;
		for (auto j = std::next(i); j != p.end(); ++j) if (near(i->second, j->second)) return false;
	}
	return true;
}

Placement placement_of (const BoardLayout &l, const Area &a) {
	// taller than the area (or moved up by the line over the row): it moves as a whole, then what still reaches under the area is
	// made shorter (a card moved alone came into the one above it)
	int top = 1 << 30, bottom = -(1 << 30);
	for (auto &col : l.columns) for (auto &c : col.cards) { top = std::min(top, c.y); bottom = std::max(bottom, c.y + c.h); }
	int up = top < a.y ? top - a.y : std::max(0, std::min(bottom - (a.y + a.h), top - a.y));
	Placement p;
	for (auto &col : l.columns)
		for (auto &c : col.cards) {
			ARect r{c.x, c.y - up, c.w, c.h};
			if (r.y + r.h > a.y + a.h) r.h = std::max(1, a.y + a.h - r.y);
			p[c.id] = on_grid(r, a);
		}
	return p;
}

ARect place_card (const Placement &others, CardId id, const Area &a, const CardSizes &s) {
	const int S = BOARD_CELL;
	ARect want = wanted(id, a, s);
	bool fixed = id == CardId::weather;      // its height is its detail (resolve tries the smaller ones)
	auto free = [&] (const ARect &r) {
		if (!inside(r, a)) return false;
		for (auto &o : others) if (o.first != id && near(r, o.second)) return false;
		return true;
	};
	for (int h = std::min(want.h, a.h); h >= min_height(id, s); h -= S) {
		for (int w = std::min(want.w, a.w); w >= min_width(id); w -= S)
			for (int y = a.y; y + h <= a.y + a.h; y += S)
				for (int x = a.x; x + w <= a.x + a.w; x += S) {
					ARect r{x, y, w, fixed ? want.h : h};
					if (free(r)) return r;
				}
		if (fixed) break;
	}
	int bottom = a.y - ARRANGE_GAP;
	for (auto &o : others) bottom = std::max(bottom, o.second.y + o.second.h);
	return clamp_into({a.x, bottom + ARRANGE_GAP, want.w, want.h}, a);
}

int weather_detail_for (int height, int card_size) {
	for (int d = 2; d > 0; d--) if (height >= arranged_weather_height(d, card_size) - 1) return d;
	return 0;
}

Placement resolve (const Placement &saved, const Area &was, const std::vector<CardId> &on, const Area &a, const CardSizes &s) {
	Placement out;
	double k = was.h > 0 ? (double)(a.h + ARRANGE_GAP) / (was.h + ARRANGE_GAP) : 1;
	auto clash = [&] (const ARect &r) { for (auto &o : out) if (near(r, o.second)) return true; return false; };
	// the heights a card may take: the weather's by its detail (with all of it, as tall as it was put, if taller), and less where
	// that does not fit
	auto heights = [&] (CardId id, const ARect &r) {
		std::vector<int> hs;
		if (id == CardId::weather) {
			if (s.weatherDetail >= 2) hs.push_back(std::max(arranged_weather_height(2, s.cardSize), r.h));
			for (int d = s.weatherDetail; d >= 0; d--) hs.push_back(arranged_weather_height(d, s.cardSize));
		} else hs.push_back(std::max(min_height(id, s), r.h));
		return hs;
	};
	for (CardId id : ORDER) {
		if (!has(on, id)) continue;
		auto it = saved.find(id);
		if (it == saved.end()) continue;
		ARect r = it->second;
		int top = (int)std::lround((r.y - was.y) * k), under = (int)std::lround((r.y + r.h + ARRANGE_GAP - was.y) * k);
		r.y = a.y + top;
		r.h = std::max(1, under - top - ARRANGE_GAP);
		r = on_grid(r, a);
		r.w = std::max(r.w, min_width(id));
		for (int h : heights(id, r)) {
			ARect q = r;
			q.h = h;
			q = clamp_into(q, a);
			if (!clash(q)) { out[id] = q; break; }
			// just under the cards it would touch
			int below = q.y;
			for (auto &o : out) if (near(q, o.second)) below = std::max(below, o.second.y + o.second.h + ARRANGE_GAP);
			q.y = below;
			if (inside(q, a) && !clash(q)) { out[id] = q; break; }
		}
	}
	// turned on with no place of their own, or none left for it
	for (CardId id : ORDER) {
		if (!has(on, id) || out.count(id)) continue;
		ARect r = place_card(out, id, a, s);
		for (int d = s.weatherDetail - 1; id == CardId::weather && d >= 0 && (clash(r) || !inside(r, a)); d--) {
			CardSizes less = s;
			less.weatherDetail = d;
			r = place_card(out, id, a, less);
		}
		out[id] = r;
	}
	return out;
}

BoardLayout layout_of (const Placement &p) {
	// cards whose widths overlap stand in one column
	std::vector<std::pair<CardId, ARect>> cards(p.begin(), p.end());
	std::sort(cards.begin(), cards.end(), [] (auto &a, auto &b) { return a.second.x < b.second.x; });
	BoardLayout l;
	l.custom = true;
	int right = -1;
	for (auto &c : cards) {
		const ARect &r = c.second;
		if (l.columns.empty() || r.x >= right) { l.columns.push_back({r.x, r.w, {}}); right = r.x + r.w; }
		BoardColumn &col = l.columns.back();
		right = std::max(right, r.x + r.w);
		col.w = right - col.x;
		col.cards.push_back({c.first, r.x, r.y, r.w, r.h});
	}
	for (auto &col : l.columns) std::sort(col.cards.begin(), col.cards.end(), [] (auto &a, auto &b) { return a.y < b.y; });
	return l;
}

std::optional<Placement> arrange_step (const Placement &p, CardId id, int dx, int dy, const Area &a) {
	if (!p.count(id) || (!dx && !dy)) return std::nullopt;
	const ARect cur = p.at(id);
	std::vector<CardId> in_way;
	int room = room_toward(p, id, cur, dx, dy, a, &in_way);
	if (room >= ARRANGE_STEP) {
		Placement out = p;
		out[id].x += dx * ARRANGE_STEP;
		out[id].y += dy * ARRANGE_STEP;
		return out;
	}
	if (in_way.empty()) return std::nullopt;      // at the area's edge
	// 1. the ones in the way go behind it as a block; a card they would land on goes along with the picked-up one (and one the
	//    picked-up block would land on, with them): what was done one way can be undone the other
	std::vector<CardId> mine{id}, theirs = in_way;
	for (int round = 0; round < 4; round++) {
		Placement m = swap_blocks(p, mine, theirs, dx, dy);
		if (valid(m, a)) return m;
		std::vector<CardId> to_mine, to_theirs;
		for (auto &o : m) {
			if (has(mine, o.first) || has(theirs, o.first)) continue;
			bool by_theirs = false, by_mine = false;
			for (auto t : theirs) by_theirs = by_theirs || near(m.at(t), o.second);
			for (auto t : mine) by_mine = by_mine || near(m.at(t), o.second);
			if (by_theirs) to_mine.push_back(o.first);
			else if (by_mine) to_theirs.push_back(o.first);
		}
		if (to_mine.empty() && to_theirs.empty()) break;
		mine.insert(mine.end(), to_mine.begin(), to_mine.end());
		theirs.insert(theirs.end(), to_theirs.begin(), to_theirs.end());
	}
	// 2. the one in the way trades places with it, each keeping its size
	if (in_way.size() != 1) return std::nullopt;
	CardId o = in_way[0];
	const ARect &b = p.at(o);
	std::vector<std::pair<ARect, ARect>> tries;
	if (dx) {
		int ax = dx > 0 ? b.x + b.w - cur.w : b.x, bx = dx > 0 ? cur.x : cur.x + cur.w - b.w;
		tries.push_back({{ax, b.y, cur.w, cur.h}, {bx, cur.y, b.w, b.h}});
		tries.push_back({{ax, cur.y, cur.w, cur.h}, {bx, b.y, b.w, b.h}});
	} else {
		int ay = dy > 0 ? b.y + b.h - cur.h : b.y, by = dy > 0 ? cur.y : cur.y + cur.h - b.h;
		tries.push_back({{b.x, ay, cur.w, cur.h}, {cur.x, by, b.w, b.h}});
		tries.push_back({{cur.x, ay, cur.w, cur.h}, {b.x, by, b.w, b.h}});
	}
	for (auto &t : tries) {
		Placement m = p;
		m[id] = clamp_into(t.first, a);
		m[o] = clamp_into(t.second, a);
		if (valid(m, a)) return m;
	}
	return std::nullopt;
}

Resized arrange_resize (const Placement &p, CardId id, int dx, int dy, const Area &a, const CardSizes &s) {
	Resized out{std::nullopt, s};
	if (!p.count(id) || (!dx && !dy)) return out;
	const ARect r = p.at(id);
	const int S = ARRANGE_STEP;
	ARect c = r;
	if (dx) c.w = std::max(std::min(r.w, min_width(id)), r.w + dx * S);       // narrower: down to its smallest at most
	if (dy && id == CardId::weather) {
		// brief, usual, full; taller than full by steps (and back down to full)
		int h0 = arranged_weather_height(0, s.cardSize), h1 = arranged_weather_height(1, s.cardSize), h2 = arranged_weather_height(2, s.cardSize);
		int d = weather_detail_for(r.h, s.cardSize);
		if (dy > 0) c.h = d == 0 ? h1 : d == 1 ? h2 : r.h + S;
		else if (d == 2 && r.h > h2) c.h = std::max(h2, r.h - S);
		else if (d == 2) c.h = h1;
		else if (d == 1) c.h = h0;
		else return out;
	} else if (dy) c.h = std::max(std::min(r.h, min_height(id, s)), r.h + dy * S);
	if (id == CardId::weather) out.sizes.weatherDetail = weather_detail_for(c.h, s.cardSize);
	if (c == r) return out;
	// smaller: from the right or the bottom, nothing in the way
	if (c.w <= r.w && c.h <= r.h) { out.placement = p; (*out.placement)[id] = c; return out; }
	// bigger: to the right or down, the cards there moving on; with no room for them, the other way
	int gx = c.w > r.w ? 1 : 0, gy = c.h > r.h ? 1 : 0;
	for (int side : {1, -1}) {
		ARect o = c;
		if (side < 0) { if (gx) o.x = r.x + r.w - c.w; else o.y = r.y + r.h - c.h; }
		if (auto m = push_aside(p, id, o, side * gx, side * gy, a)) { out.placement = m; return out; }
	}
	return out;
}

std::optional<CardId> card_toward (const Placement &p, CardId id, int dx, int dy) {
	if (!p.count(id)) return std::nullopt;
	const ARect &a = p.at(id);
	double ax = a.x + a.w / 2.0, ay = a.y + a.h / 2.0, best = 1e18;
	std::optional<CardId> out;
	for (auto &o : p) {
		if (o.first == id) continue;
		double bx = o.second.x + o.second.w / 2.0 - ax, by = o.second.y + o.second.h / 2.0 - ay;
		double along = dx ? bx * dx : by * dy, across = std::fabs(dx ? by : bx);
		if (along <= 0) continue;
		double score = along + across * 2;
		if (score < best) { best = score; out = o.first; }
	}
	return out;
}

const char *card_name (CardId id) {
	switch (id) {
		case CardId::clock: return "clock";
		case CardId::weather: return "weather";
		case CardId::calendar: return "calendar";
		case CardId::news: return "news";
		default: return "quote";
	}
}

std::optional<CardId> card_named (const std::string &name) {
	for (CardId id : ORDER) if (name == card_name(id)) return id;
	return std::nullopt;
}
