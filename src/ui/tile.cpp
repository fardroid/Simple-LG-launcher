#include "ui/tile.h"

#include "data/apps.h"
#include "gfx/mono.h"
#include "gfx/text.h"
#include "sys/fs.h"
#include "ui/icons.h"
#include "ui/tokens.h"

#include <algorithm>
#include <cmath>

namespace {
std::string style = "original";
Color mix (Color a, Color b, float t) { return {a.r + (b.r - a.r) * t, a.g + (b.g - a.g) * t, a.b + (b.b - a.b) * t, 1}; }
/** The logos' colour. */
Color ink (const Theme &t) { return style == "light" ? t.bg : style == "accent" ? t.accent : t.textPrimary; }
}  // namespace

void set_icon_style (const std::string &s) { style = s; }
bool one_colour (const TileModel &m) { return style != "original" && !m.plain; }
bool glass_tile (const TileModel &m) { return style == "glass" && !m.plain; }

Color tile_box (const TileModel &m, const Theme &t, bool focused) {
	if (glass_tile(m)) return {1, 1, 1, focused ? 0.24f : 0.13f};
	if (one_colour(m) && style == "light") return focused ? t.textPrimary : mix(t.textPrimary, t.bg, 0.16f);
	return focused ? t.tileBgFocus : t.tileBg;
}

void draw_tile_art (const TileModel &m, Rect frame, float r, float s, int ts, int icon_scale, const Theme &t, Color box) {
	bool one = one_colour(m);
	if (one && !m.imagePath.empty()) {
		TexturePtr logo;
		if (icons::shape(m.imagePath, logo)) {
			gfx::rect(frame, r, box);
			if (!logo) return;                    // on its way
			float w, h;
			logo_size(logo->w, logo->h, frame.w, w, h);
			// a site's icon is small: enlarged more than this it would be a blur
			float most = std::min(1.f, 1.7f * frame.w / ts * logo->w / w);
			w *= most;
			h *= most;
			gfx::image(*logo, {frame.x + (frame.w - w) / 2, frame.y + (frame.h - h) / 2, w, h}, 1, 0, ink(t));
			return;
		}
		one = false;                              // a picture with no logo in it: as it is
	}
	TexturePtr art = !m.imagePath.empty() ? icons::get(m.imagePath, (int)(ts * motion::FOCUS_SCALE)) : nullptr;
	if (!art) one = one_colour(m);                 // no picture at all: the letter, in the style
	bool small = art && m.smallArt && std::max(art->w, art->h) < ts * 0.8f;
	if (!m.color.empty() && !one && (!art || small)) box = Color::hex(m.color.c_str());
	gfx::rect(frame, r, box);
	if (small) {
		// a site's icon (16 to 64 px as a rule): whole, in the middle 44% of the tile
		float k = std::min(frame.w * 0.44f / art->w, frame.h * 0.44f / art->h);
		float aw = art->w * k, ah = art->h * k;
		gfx::image(*art, {frame.x + (frame.w - aw) / 2, frame.y + (frame.h - ah) / 2, aw, ah});
	} else if (art) {
		// object-fit: cover
		float k = std::max(frame.w / art->w, frame.h / art->h);
		float sw = frame.w / k, sh = frame.h / k;
		gfx::image(*art, frame, 1, r, {1, 1, 1, 1}, 1, {(art->w - sw) / 2, (art->h - sh) / 2, sw, sh});
	} else if (!m.glyphPath.empty()) {
		TexturePtr g = icons::get(m.glyphPath, (int)(ts * 0.64f * motion::FOCUS_SCALE));
		if (g) {
			// object-fit: contain in the middle 64%, lightened (filter: brightness(2.4))
			Rect in{frame.x + frame.w * 0.18f, frame.y + frame.h * 0.18f, frame.w * 0.64f, frame.h * 0.64f};
			float k = std::min(in.w / g->w, in.h / g->h);
			float gw = g->w * k, gh = g->h * k;
			gfx::image(*g, {in.x + (in.w - gw) / 2, in.y + (in.h - gh) / 2, gw, gh}, 1, 0, {1, 1, 1, 1}, 2.4f);
		}
	} else if (!m.glyph.empty()) {
		// .tile__glyph: the line icon in the middle half, in the text colour
		TexturePtr g = icons::get(join_path(package_dir(), "glyphs/" + m.glyph + ".png"), (int)(ts * 0.5f * motion::FOCUS_SCALE));
		// white on a tile of its own colour (the system tiles, the inputs), else in the text colour
		if (g) gfx::image(*g, {frame.x + frame.w * 0.25f, frame.y + frame.h * 0.25f, frame.w * 0.5f, frame.h * 0.5f}, 1, 0, one ? ink(t) : m.color.empty() ? t.textPrimary : Color{1, 1, 1, 1});
	} else {
		// the monogram, drawn at the focused size and scaled down
		std::string letter;
		if (!m.label.empty()) {
			unsigned char c = (unsigned char)m.label[0];
			size_t n = c < 0x80 ? 1 : (c >> 5) == 6 ? 2 : (c >> 4) == 14 ? 3 : 4;
			letter = m.label.substr(0, n);
			if (letter.size() == 1) letter[0] = (char)toupper((unsigned char)letter[0]);
		}
		TextStyle st{Face::ui, (int)std::lround(64 * motion::FOCUS_SCALE * icon_scale / 100.0), 600, 0};
		const TextLine &l = text::line(letter, st);
		if (l.tex) {
			float k = s / (float)motion::FOCUS_SCALE;
			float lw = l.tex->w * k, lh = l.tex->h * k;
			gfx::image(*l.tex, {frame.x + (frame.w - lw) / 2, frame.y + (frame.h - lh) / 2, lw, lh}, 1, 0, one ? ink(t) : t.textPrimary);
		}
	}
}
