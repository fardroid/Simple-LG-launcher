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

// A position on the grid lines (the size as it is).
ARect on_grid (ARect r, const Area &a) {
	double sx = col_step(a), sy = row_step(a);
	r.x = (int)std::lround(a.x + std::round((r.x - a.x) / sx) * sx);
	r.y = (int)std::lround(a.y + std::round((r.y - a.y) / sy) * sy);
	return r;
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

// the size a card is put at when it gets a place of its own
ARect wanted (CardId id, const Area &a, const CardSizes &s) {
	int w = id == CardId::weather ? 880 : id == CardId::clock ? 640 : id == CardId::calendar ? 600 : 560;
	int h = id == CardId::calendar ? a.h : id == CardId::news ? 420 : id == CardId::quote ? 176 : 0;
	int f = fixed_height(id, w, s);
	return {a.x, a.y, w, f > 0 ? f : h};
}

}  // namespace

Area widget_area (int bottom) {
	Area a;
	a.h = std::max(200, bottom - AREA_TOP);
	return a;
}

double col_step (const Area &a) { return (a.w + ARRANGE_GAP) / (double)ARRANGE_COLS; }
double row_step (const Area &a) { return (a.h + ARRANGE_GAP) / (double)ARRANGE_ROWS; }

int arranged_weather_height (int detail, int card_size) {
	if (detail < 2) return weather_height(detail, card_size);
	// as draw_weather lays it out: 26 above, the now line, 6, the hours' curve (150), 6, the days, 26 below
	double k = card_size / 100.0;
	return (int)std::lround(26 + 68 * k + 6 + 150 + 6 + 92 * k + 13 + 28 + 26);
}

int fixed_height (CardId id, int width, const CardSizes &s) {
	if (id == CardId::clock) return clock_height(s.clock, width < CLOCK_WIDE_FROM);
	if (id == CardId::weather) return arranged_weather_height(s.weatherDetail, s.cardSize);
	return -1;
}

int min_width (CardId id) {
	switch (id) {
		case CardId::weather: return 520;
		case CardId::calendar: return 480;
		case CardId::news: return 440;
		case CardId::clock: return 520;      // the digits with the date under them (narrow_clock_size) and the card's sides
		default: return 400;
	}
}

int min_height (CardId id, const CardSizes &s) {
	int f = fixed_height(id, min_width(id), s);
	if (f > 0) return f;
	return id == CardId::calendar ? 300 : id == CardId::news ? 260 : 160;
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

ARect snap (const ARect &r, const Area &a) {
	double sx = col_step(a), sy = row_step(a);
	ARect o = on_grid(r, a);
	o.w = (int)std::lround(std::max(1L, std::lround((r.w + ARRANGE_GAP) / sx)) * sx - ARRANGE_GAP);
	o.h = (int)std::lround(std::max(1L, std::lround((r.h + ARRANGE_GAP) / sy)) * sy - ARRANGE_GAP);
	return clamp_into(o, a);
}

Placement snapped (const Placement &p, const Area &a, const CardSizes &s) {
	Placement out;
	for (auto &c : p) {
		ARect r = snap(c.second, a);
		int f = fixed_height(c.first, r.w, s);
		if (f > 0) r.h = f;
		out[c.first] = clamp_into(r, a);
	}
	return valid(out, a) ? out : p;
}

Placement placement_of (const BoardLayout &l, const Area &a) {
	Placement p;
	for (auto &col : l.columns)
		for (auto &c : col.cards) p[c.id] = clamp_into({c.x, c.y, c.w, c.h}, a);
	return p;
}

ARect place_card (const Placement &others, CardId id, const Area &a, const CardSizes &s) {
	double sx = col_step(a), sy = row_step(a);
	ARect want = wanted(id, a, s);
	bool fixed = fixed_height(id, want.w, s) > 0;
	auto free = [&] (const ARect &r) {
		if (!inside(r, a)) return false;
		for (auto &o : others) if (o.first != id && near(r, o.second)) return false;
		return true;
	};
	for (double h = std::min(want.h, a.h); h >= min_height(id, s) - 0.5; h -= sy) {
		for (double w = want.w; w >= min_width(id) - 0.5; w -= sx)
			for (double y = a.y; y + h <= a.y + a.h + 1; y += sy)
				for (double x = a.x; x + w <= a.x + a.w + 1; x += sx) {
					ARect r = snap({(int)std::lround(x), (int)std::lround(y), (int)std::lround(w), (int)std::lround(h)}, a);
					if (fixed) r.h = fixed_height(id, r.w, s);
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

Placement resolve (const Placement &saved, int saved_h, const std::vector<CardId> &on, const Area &a, const CardSizes &s) {
	Placement out;
	double k = saved_h > 0 ? (double)a.h / saved_h : 1;
	auto clash = [&] (const ARect &r) { for (auto &o : out) if (near(r, o.second)) return true; return false; };
	// the heights a card may take: the weather shows less where all of it does not fit
	auto heights = [&] (CardId id, const ARect &r) {
		std::vector<int> hs;
		if (id == CardId::weather) for (int d = s.weatherDetail; d >= 0; d--) hs.push_back(arranged_weather_height(d, s.cardSize));
		else { int f = fixed_height(id, r.w, s); hs.push_back(f > 0 ? f : std::max(min_height(id, s), (int)std::lround(r.h * k))); }
		return hs;
	};
	for (CardId id : ORDER) {
		if (!has(on, id)) continue;
		auto it = saved.find(id);
		if (it == saved.end()) continue;
		ARect r = it->second;
		r.y = (int)std::lround(a.y + (r.y - a.y) * k);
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
	ARect c = cur;
	c.x = (int)std::lround(cur.x + dx * col_step(a));
	c.y = (int)std::lround(cur.y + dy * row_step(a));
	c = on_grid(c, a);
	if (c.x == cur.x && c.y == cur.y) { c.x = cur.x + dx * (int)std::ceil(col_step(a)); c.y = cur.y + dy * (int)std::ceil(row_step(a)); }
	if (!inside(c, a)) return std::nullopt;
	std::vector<CardId> in_way;
	for (auto &o : p) if (o.first != id && near(c, o.second)) in_way.push_back(o.first);
	if (in_way.empty()) { Placement out = p; out[id] = c; return out; }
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
	if (!p.count(id)) return out;
	const ARect r = p.at(id);
	ARect c = r;
	double sx = col_step(a), sy = row_step(a);
	if (dx) c.w = (int)std::lround((std::lround((r.w + ARRANGE_GAP) / sx) + dx) * sx - ARRANGE_GAP);
	if (dy && id == CardId::weather) {
		int d = std::max(0, std::min(2, s.weatherDetail + dy));
		if (d == s.weatherDetail) return out;
		out.sizes.weatherDetail = d;
	} else if (dy && id == CardId::clock) {
		int size = std::max(ranges::clockSize.min, std::min(ranges::clockSize.max, s.clock.size + dy * ranges::clockSize.step));
		if (size == s.clock.size) return out;
		out.sizes.clock.size = size;
	} else if (dy) c.h = (int)std::lround((std::lround((r.h + ARRANGE_GAP) / sy) + dy) * sy - ARRANGE_GAP);
	int f = fixed_height(id, c.w, out.sizes);
	if (f > 0) c.h = f;
	if (c.w < min_width(id) || c.h < min_height(id, out.sizes) || c == r) return out;
	if (!inside(c, a)) return out;
	for (auto &o : p) if (o.first != id && near(c, o.second)) return out;
	out.rect = c;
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
