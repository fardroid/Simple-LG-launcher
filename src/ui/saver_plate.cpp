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
const int ACROSS = 5, UP = 4, PLACES = ACROSS * UP;
const double GLIDE_MS = 4000;                        // how long it is on its way to the next place
const float LINE = 46, ICON = 36, ICON_GAP = 14, BESIDE = 42;                // the small lines, and their distance from the time
const int TIME = 76, SMALL = 30;

struct Line { enum Kind { plain, weather, moon } kind; std::string text; };

// The words' soft shadows, the clock widget's: with no colour on the plate (Neutral) they keep white words apart from a white picture.
void words (const std::string &s, const TextStyle &st, float x, float y, Color c, float opacity) {
	text::draw_shadow(s, st, x, y, 2, 6, {0, 0, 0, 0.35f * opacity});
	text::draw_shadow(s, st, x, y, 2, 24, {0, 0, 0, 0.5f * opacity});
	text::draw(s, st, x, y, c, opacity);
}

// The place of a minute, in steps from the corner: left along the first row, one up, right along the next…, then the same way back.
struct Place { int left, up; };
Place place_at (long long minute) {
	const int way = 2 * (PLACES - 1), at = (int)((minute % way + way) % way), i = at < PLACES ? at : way - at;
	const int up = i / ACROSS, along = i % ACROSS;
	return {up % 2 ? ACROSS - 1 - along : along, up};
}

// How wide the time is on its widest digits, so that the plate does not change its width from minute to minute.
float time_width (std::string time, const TextStyle &st) {
	static std::string last;
	static float width = 0;
	for (char &c : time) if (c >= '0' && c <= '9') c = '0';
	const std::string key = time + ' ' + std::to_string((int)st.face) + ' ' + std::to_string(st.weight);
	if (key == last) return width;
	width = 0;
	for (char d = '0'; d <= '9'; d++) {
		std::string s = time;
		for (char &c : s) if (c == '0') c = d;
		width = std::max(width, (float)text::width(s, st));
	}
	last = key;
	return width;
}
}  // namespace

bool saver_shifting (long long wall) { return wall % 60000 < GLIDE_MS; }

void saver_shift (long long wall, float &left, float &up) {
	const long long minute = wall / 60000;
	const Place from = place_at(minute - 1), to = place_at(minute);
	const double t = std::min(1.0, (wall - minute * 60000) / GLIDE_MS);
	const float k = (float)((1 - std::cos(M_PI * t)) / 2);
	left = (from.left + (to.left - from.left) * k) * STEP;
	up = (from.up + (to.up - from.up) * k) * STEP;
}

Rect saver_plate_box (long long wall, bool shift, float w, float h) {
	float left = 0, up = 0;
	if (shift) saver_shift(wall, left, up);
	return {1920 - MARGIN - w - left, 1080 - MARGIN - h - up, w, h};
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

	const float time_w = std::max(time_width(tp.time, big), (float)text::width(tp.time, big)), period_w = tp.period.empty() ? 0 : 10 + (float)text::width(tp.period, small);
	float beside = 0;
	for (auto &l : lines) beside = std::max(beside, (l.kind == Line::plain ? 0 : ICON + ICON_GAP) + (float)text::width(l.text, small));
	const float h = std::max(HEIGHT, lines.size() * LINE + 2 * PAD_Y);
	const Rect box = saver_plate_box(p.wall, p.shift, std::ceil(PAD + time_w + period_w + (beside > 0 ? BESIDE + beside : 0) + PAD), h);

	const float before = gfx::alpha_now();
	gfx::set_alpha(before * opacity);
	draw_plate(box, wp, cfg, look, old_look, 0, fade, CARD_RADIUS, &view);
	text::set_halo(cfg.plates == "none");

	// everything on it stands whole pixels from its corner, so that all of it glides as one
	float x = box.x + PAD;
	// the digits in the middle by what the font really draws
	const TextLine digits = text::line(tp.time, big);
	const float ink_h = (float)(digits.ink_bottom - digits.ink_top);
	const float time_y = box.y + std::round(ink_h > 0 ? (h - ink_h) / 2 - digits.ink_top : (h - digits.h) / 2);
	words(tp.time, big, x, time_y, ink, faint);
	x += time_w;
	if (!tp.period.empty()) {
		const TextLine period = text::line(tp.period, small);
		words(tp.period, small, x + 10, time_y + digits.ascent - period.ascent, ink, faint * 0.75f);      // on the digits' baseline
		x += period_w;
	}
	x += BESIDE;
	float y = box.y + std::round((h - LINE * lines.size()) / 2);
	for (auto &l : lines) {
		const Rect icon{x, y + (LINE - ICON) / 2, ICON, ICON};
		if (l.kind == Line::weather) draw_weather_icon(p.weather_icon, icon);
		else if (l.kind == Line::moon)
			if (TexturePtr g = icons::get(join_path(package_dir(), "glyphs/moon.png"), 48)) gfx::image(*g, icon, 1, 0, ink);
		words(l.text, small, x + (l.kind == Line::plain ? 0 : ICON + ICON_GAP), y + std::round((LINE - text::line(l.text, small).h) / 2), ink, l.kind == Line::plain ? faint : 1);
		y += LINE;
	}
	text::set_halo(false);
	gfx::set_alpha(before);
}
