#include "ui/saver_plate.h"

#include "data/apps.h"
#include "gfx/text.h"
#include "i18n/dates.h"
#include "i18n/i18n.h"
#include "sys/fs.h"
#include "ui/card.h"
#include "ui/clock.h"
#include "ui/icons.h"
#include "ui/theme.h"
#include "ui/weather_card.h"

#include <algorithm>
#include <cmath>
#include <vector>

namespace {
const float HEIGHT = 160, PAD = 50, PAD_Y = 34, MARGIN = 56, STEP = 8;      // STEP: px it moves by, one of 5 places across and 4 up
const float LINE = 46, ICON = 36, ICON_GAP = 14, BESIDE = 42;                // the small lines, and their distance from the time
const int TIME = 76, SMALL = 30;

struct Line { enum Kind { plain, weather, moon } kind; std::string text; };

// The words' soft shadows, the clock widget's: with no colour on the plate (Neutral) they keep white words apart from a white picture.
void words (const std::string &s, const TextStyle &st, float x, float y, Color c, float opacity) {
	text::draw_shadow(s, st, x, y, 2, 6, {0, 0, 0, 0.35f * opacity});
	text::draw_shadow(s, st, x, y, 2, 24, {0, 0, 0, 0.5f * opacity});
	text::draw(s, st, x, y, c, opacity);
}
}  // namespace

Rect saver_plate_box (const std::tm &now, float w, float h) {
	int m = now.tm_hour * 60 + now.tm_min;
	return {1920 - MARGIN - w - m % 5 * STEP, 1080 - MARGIN - h - m / 5 % 4 * STEP, w, h};
}

void draw_saver_plate (const SaverPlate &p, const UserConfig &cfg, const Wallpaper &wp, const PlateLook &look, const PlateLook &old_look, float fade, const gfx::GlassView &view, float opacity) {
	if (opacity <= 0) return;
	const ClockConfig &clock = cfg.clock;
	const Theme &theme = theme_named(cfg.theme);
	const Color ink = theme.textPrimary;
	const float faint = clock.opacity / 100.f;           // the clock's own opacity (Settings → Clock) is the time's and the date's
	const Face face = clock_face(clock.font);
	TimeParts tp = time_parts(p.now, p.h24);
	if (!clock.showPeriod) tp.period.clear();
	// (the thinnest digits of the widget are too thin at this size)
	const TextStyle big{face, TIME, std::max(300, clock.weight), 0}, small{face, SMALL, 500, 0};

	std::vector<Line> lines;
	if (clock.showDate) lines.push_back({Line::plain, day_name(p.lang, p.now) + ", " + date_text(p.lang, p.now)});
	if (!p.weather_icon.empty()) lines.push_back({Line::weather, p.weather_temp + "  " + p.weather_text});
	if (p.sleep > 0) lines.push_back({Line::moon, fmt(tr("{0} min", "{0} мин"), std::to_string(p.sleep))});

	const float time_w = (float)text::width(tp.time, big), period_w = tp.period.empty() ? 0 : 10 + (float)text::width(tp.period, small);
	float beside = 0;
	for (auto &l : lines) beside = std::max(beside, (l.kind == Line::plain ? 0 : ICON + ICON_GAP) + (float)text::width(l.text, small));
	const float h = std::max(HEIGHT, lines.size() * LINE + 2 * PAD_Y);
	const Rect box = saver_plate_box(p.now, std::ceil(PAD + time_w + period_w + (beside > 0 ? BESIDE + beside : 0) + PAD), h);

	const float before = gfx::alpha_now();
	gfx::set_alpha(before * opacity);
	draw_plate(box, wp, cfg, look, old_look, 0, fade, CARD_RADIUS, &view);
	text::set_halo(cfg.plates == "none");

	float x = box.x + PAD;
	// the digits in the middle by what the font really draws
	const TextLine digits = text::line(tp.time, big);
	const float ink_h = (float)(digits.ink_bottom - digits.ink_top);
	const float time_y = std::round(box.y + (ink_h > 0 ? (h - ink_h) / 2 - digits.ink_top : (h - digits.h) / 2));
	words(tp.time, big, x, time_y, ink, faint);
	x += time_w;
	if (!tp.period.empty()) {
		const TextLine period = text::line(tp.period, small);
		words(tp.period, small, x + 10, time_y + digits.ascent - period.ascent, ink, faint * 0.75f);      // on the digits' baseline
		x += period_w;
	}
	x = std::round(x + BESIDE);
	float y = std::round(box.y + (h - LINE * lines.size()) / 2);
	for (auto &l : lines) {
		const Rect icon{x, y + (LINE - ICON) / 2, ICON, ICON};
		if (l.kind == Line::weather) draw_weather_icon(p.weather_icon, icon);
		else if (l.kind == Line::moon)
			if (TexturePtr g = icons::get(join_path(package_dir(), "glyphs/moon.png"), 48)) gfx::image(*g, icon, 1, 0, ink);
		words(l.text, small, x + (l.kind == Line::plain ? 0 : ICON + ICON_GAP), std::round(y + (LINE - text::line(l.text, small).h) / 2), ink, l.kind == Line::plain ? faint : 1);
		y += LINE;
	}
	text::set_halo(false);
	gfx::set_alpha(before);
}
