#include "ui/clock.h"
#include "ui/icons.h"
#include "ui/theme.h"

#include "data/apps.h"
#include "gfx/text.h"
#include "i18n/dates.h"
#include "i18n/i18n.h"
#include "sys/fs.h"

#include <algorithm>
#include <cmath>
#include <cstring>

namespace {

struct FontInfo { const char *id; Face face; double capTop; };
// lib/clockfont.ts: where the tops of the digits are below the top of a line of the font (the date lines up with it)
const FontInfo FONTS[] = {
	{"inter", Face::inter, 0.137}, {"tv", Face::tv, 0.14}, {"poppins", Face::poppins, 0.15},
	{"oswald", Face::oswald, 0.14}, {"mono", Face::mono, 0.178}, {"serif", Face::serif, 0.19}
};

const FontInfo &font_info (const std::string &id) {
	for (const auto &f : FONTS) if (id == f.id) return f;
	return FONTS[0];
}

// The y of a line's texture inside a CSS line box `line` px tall (the font's own content area centred in it).
float in_line (float top, float line, const TextLine &l) { return top + (line - l.h) / 2; }

struct Shadow { float dy, blur; Color c; };

// `to`: a gradient fill; its soft shadow is then the one drop shadow of .clock--gradient
void with_shadows (const std::string &s, const TextStyle &st, float x, float y, const Shadow *sh, int n, Color c, float opacity, const Color *to) {
	if (to) text::draw_shadow(s, st, x, y, 2, 6, {0, 0, 0, 0.3f * opacity});
	else for (int i = 0; i < n; i++) text::draw_shadow(s, st, x, y, sh[i].dy, sh[i].blur, sh[i].c.with_alpha(sh[i].c.a * opacity));
	text::draw(s, st, x, y, c, opacity, to);
}

struct Fit { int size; bool under; };

// How wide the time is per px of the size, on the widest digits: four of them and the colon, the letter-spacing after each of the
// five (0.03em), and AM or PM
double time_ratio (const ClockConfig &cfg, Face face, bool period) {
	const int R = 100;
	TextStyle ts{face, R, cfg.weight, 0};
	int digit = 0;
	for (char c = '0'; c <= '9'; c++) digit = std::max(digit, text::width(std::string(1, c), ts));
	double k = (4.0 * digit + text::width(":", ts)) / R + 5 * 0.03;
	if (period) {
		TextStyle ps{face, 27, 300, 3};
		k += 0.12 + std::max(text::width("AM", ps), text::width("PM", ps)) / (double)R;
	}
	return k;
}

// Placed by hand, the clock's card decides the digits' size: the biggest that fit it, with the date beside the time or under it,
// whichever lets them be bigger (beside unless under is clearly bigger: the usual look). Measured on the widest digits and the
// longest weekday and date, so that the size does not change with the time or the day.
// `instead`: what stands in the date's place is this wide (the sleep timer, with the date off); -1: the date itself.
Fit fit_clock (const BoardCard &card, const ClockConfig &cfg, Face face, const std::string &lang, bool period, const std::tm &now, int instead = -1) {
	const int SIDE = 40, PAD = 12;
	double k = time_ratio(cfg, face, period);
	int date_size = (int)std::lround(32.0 * cfg.dateSize / 100), date_line = (int)std::lround(date_size * 1.2);
	int date_w = std::max(0, instead);
	if (cfg.showDate && instead < 0) {
		TextStyle day_st{face, date_size, 500, 0}, date_st{face, date_size, 400, 0};
		std::tm t = now;
		for (int d = 0; d < 7; d++) { t.tm_wday = d; date_w = std::max(date_w, text::width(day_name(lang, t), day_st)); }
		t = now;
		t.tm_mday = 28;
		for (int m = 0; m < 12; m++) { t.tm_mon = m; date_w = std::max(date_w, text::width(date_year(lang, t), date_st)); }
	}
	double room = card.w - 2 * SIDE;
	// a card as tall as the launcher's own layout makes it (whole cells) keeps the digits' size of the settings: nothing changes when
	// the edit mode opens on it
	ClockShape shape{cfg.size, cfg.showDate, cfg.dateSize, period};
	double beside_h = card.h == clock_height(shape, false) ? cfg.size : card.h - 2 * PAD;
	double under_h = card.h == clock_height(shape, true) ? narrow_clock_size(shape) : card.h - 2 * PAD - date_line - 8;
	double beside = std::min<double>(beside_h, (room - date_w) / (k + (cfg.showDate ? 0.2 : 0)));
	double under = cfg.showDate ? std::min<double>(under_h, room / k) : -1;
	bool u = under > beside * 1.05;
	int size = (int)std::floor(u ? under : beside);
	return {std::max(40, std::min(400, size)), u};
}

}  // namespace

Face clock_face (const std::string &font) { return font_info(font).face; }

void draw_clock (const BoardCard &card, const std::tm &now, const ClockConfig &cfg, const std::string &lang, bool h24, bool narrow, bool fit, bool moving, int sleep) {
	const FontInfo &fi = font_info(cfg.font);
	// the same colour as the rest of the text on the cards: the colour theme's
	Color color = current_theme().textPrimary;
	const Color *to = nullptr;
	float opacity = cfg.opacity / 100.f;
	TimeParts tp = time_parts(now, h24);
	bool period = !h24 && cfg.showPeriod;
	ClockShape shape{cfg.size, cfg.showDate, cfg.dateSize, period};
	int size = narrow ? narrow_clock_size(shape) : cfg.size;
	if (fit) { Fit f = fit_clock(card, cfg, fi.face, lang, period, now); size = f.size; narrow = f.under; }
	int date_size = (int)std::lround(32.0 * cfg.dateSize / 100);
	int date_line = (int)std::lround(date_size * 1.2);
	std::string day = day_name(lang, now), date = date_year(lang, now);
	TextStyle day_st{fi.face, date_size, 500, 0};      // (the 0.02em letter-spacing is under a pixel: left out)
	TextStyle date_st{fi.face, date_size, 400, 0};

	// The sleep timer: a moon and the minutes left. A third line under the weekday and the date where the card is tall enough; else at
	// the card's right end where there is room for it (by the widest digits, so it does not jump from minute to minute), else in the
	// date's place, and with no date either the digits leave room for it.
	std::string left = sleep > 0 ? fmt(tr("{0} min", "{0} мин"), std::to_string(sleep)) : "";
	const float moon = std::round(date_size * 1.1f), moon_gap = std::round(date_size * 0.3f);
	const int left_w = sleep > 0 ? (int)(moon + moon_gap) + text::width(left, day_st) : 0;
	bool at_end = false, alone = false;
	if (sleep > 0) {
		double time_end = time_ratio(cfg, fi.face, period) * size;
		if (!narrow) {
			double end = 40 + time_end + (cfg.showDate ? size * 0.2 + std::max(text::width(day, day_st), text::width(date, date_st)) : 0);
			at_end = end + 40 + left_w + 40 <= card.w;
		} else at_end = !cfg.showDate && (card.w - time_end) / 2 >= 32 + left_w + 32;
		if (!at_end && !cfg.showDate) {
			alone = true;
			ClockConfig with = cfg;
			with.showDate = true;
			Fit f = fit_clock(card, with, fi.face, lang, period, now, left_w);
			size = std::min(size, f.size);
			narrow = f.under;
		}
	}
	const bool line = cfg.showDate || alone;      // something stands beside the digits, or under them
	auto draw_left = [&] (float x, float y, float h) {
		if (TexturePtr g = icons::get(join_path(package_dir(), "glyphs/moon.png"), 48))
			gfx::image(*g, {std::round(x), std::round(y + (h - moon) / 2), moon, moon}, opacity, 0, color);
		const Shadow sh[2] = {{2, 6, {0, 0, 0, 0.35f}}, {2, 24, {0, 0, 0, 0.5f}}};
		with_shadows(left, day_st, std::round(x + moon + moon_gap), std::round(in_line(y, h, text::line(left, day_st))), sh, 2, color, opacity, nullptr);
	};

	// .clock__time and the others' soft shadows
	Shadow time_sh[2] = {{2, 6, {0, 0, 0, 0.28f}}, {4, 44, {0, 0, 0, 0.5f}}};
	Shadow date_sh[2] = {{2, 6, {0, 0, 0, 0.35f}}, {2, 24, {0, 0, 0, 0.5f}}};

	// While the card changes size its digits are the picture of the size they last stood at, drawn bigger or smaller: a font, the
	// digits and their two shadows made anew at every step took 30 ms of each frame on the TV. At rest they are made at their size.
	static int made = 0;
	if (!moving || made <= 0 || size < made * 0.6f || size > made * 1.5f) made = size;
	const float z = size / (float)made;
	TextStyle ts{fi.face, made, cfg.weight, (float)std::lround(made * 0.03)};
	TextStyle ps{fi.face, (int)std::lround(made * 0.27), 300, 0};
	ps.spacing = (float)std::lround(ps.size * 0.1);
	const TextLine &made_line = text::line(tp.time, ts);
	struct { float w, h, ascent, ink_top, ink_bottom; } tl{made_line.w * z, made_line.h * z, made_line.ascent * z, made_line.ink_top * z, made_line.ink_bottom * z};
	int period_w = period ? (int)std::lround(size * 0.12) + (int)std::lround(text::width(tp.period, ps) * z) : 0;
	// CSS letter-spacing comes after every character, the last one too
	int time_w = (int)std::lround(tl.w + ts.spacing * z) + period_w;

	float top = card.y + 12;
	float time_x, date_x = 0, date_y = 0;
	if (!narrow) {
		time_x = card.x + 40;
		date_x = time_x + (float)std::ceil(time_w) + (float)std::lround(size * 0.2);
		int digits_top = (int)std::lround(size * fi.capTop);
		date_y = top + std::max(0, digits_top - (int)std::lround(date_size * 0.24));
	} else {
		// in a card taller than the digits and the date need: the two in its middle
		top = card.y + std::max(12.f, std::round((card.h - (size + (line ? 8 + date_line : 0))) / 2.f));
		time_x = card.x + (card.w - time_w) / 2.f;
		date_y = top + size + 8;
	}
	float time_y = top + (size - tl.h) / 2;
	// the digits centred in the card by what the font really draws, time and date moved together by whole pixels
	bool date_taller = !narrow && cfg.showDate && (date_y - top) + 2 * date_line > size;
	if (!narrow && !date_taller && tl.ink_bottom > tl.ink_top) {
		float above = time_y + tl.ink_top - card.y, below = card.y + card.h - (time_y + tl.ink_bottom);
		float shift = std::round((below - above) / 2);
		time_y += shift;
		date_y += shift;
	}
	time_y = std::round(time_y);
	text::set_zoom(z);
	with_shadows(tp.time, ts, time_x, time_y, time_sh, 2, color, opacity, to);
	if (period) {
		const TextLine &pl = text::line(tp.period, ps);
		float px = time_x + tl.w + (float)std::lround(size * 0.12);
		float py = std::round(time_y + tl.ascent - pl.ascent * z);
		with_shadows(tp.period, ps, px, py, date_sh, 2, color, opacity * 0.75f, to);
	}
	text::set_zoom(1);
	const bool third = sleep > 0 && cfg.showDate && !narrow && date_y + 3 * date_line <= card.y + card.h - 12;
	if (third) draw_left(date_x, date_y + 2 * date_line, date_line);
	else if (at_end) draw_left(card.x + card.w - 40 - left_w, card.y, card.h);
	if (alone) {
		if (narrow) draw_left(card.x + (card.w - left_w) / 2.f, date_y, date_line);
		else draw_left(date_x, card.y, card.h);
	}
	if (!cfg.showDate) return;
	const bool in_date = sleep > 0 && !third && !at_end;       // the timer where the date is; the weekday stays
	if (!narrow) {
		const TextLine &dl = text::line(day, day_st), &yl = text::line(date, date_st);
		with_shadows(day, day_st, date_x, std::round(in_line(date_y, (float)date_line, dl)), date_sh, 2, color, opacity, to);
		if (in_date) draw_left(date_x, date_y + date_line, date_line);
		else with_shadows(date, date_st, date_x, std::round(in_line(date_y + date_line, (float)date_line, yl)), date_sh, 2, color, opacity * 0.75f, to);
	} else {
		std::string rest = ", " + date;
		const int gap = (int)std::lround(date_size * 0.6);
		int dw = text::width(day, day_st), rw = in_date ? gap + left_w : text::width(rest, date_st);
		float x = card.x + (card.w - dw - rw) / 2.f;
		const TextLine &dl = text::line(day, day_st);
		float y = std::round(in_line(date_y, (float)date_line, dl));
		with_shadows(day, day_st, x, y, date_sh, 2, color, opacity, to);
		if (in_date) draw_left(x + dw + gap, date_y, date_line);
		else with_shadows(rest, date_st, x + dw, y, date_sh, 2, color, opacity * 0.75f, to);
	}
}
