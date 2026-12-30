#include "ui/card.h"

#include <algorithm>

namespace {

Color color (const Rgba &c) { return {c.r, c.g, c.b, c.a}; }

// The liquid glass's shape (Settings → Appearance → Glass: Liquid): archisvaze/liquid-glass's default, picked on a page of sliders
// on 2026-11-23: a squircle bevel as wide as the cards' corners round (60 px; the shader keeps it a pixel under), 80 px thick, the
// colours parted fully, index 3.
const gfx::LiquidGlass LIQUID{60, 80, 1, 3};

bool liquid_on (const UserConfig &cfg) { return cfg.glass && cfg.glassKind == "liquid" && gfx::liquid_available(); }

// One layer of the plate: the glass (when there is one), then the colour over it, at `opacity`.
void layer (Rect card, float radius, const TexturePtr &frost, const PlateLook &look, float opacity, float dim, bool liquid, bool shadow, const gfx::LiquidGlass &shape = LIQUID, const gfx::GlassView *view = nullptr) {
	if (opacity <= 0) return;
	if (frost && liquid) gfx::liquid(*frost, card, radius, opacity, 1 - dim, shape, view);
	else if (frost && view && gfx::liquid_available()) gfx::liquid(*frost, card, radius, opacity, 1 - dim, gfx::FLAT_GLASS, view);
	else if (frost) {
		// the 960 x 540 glass is stretched over the whole screen; the card shows the part behind where it is on the screen now (a
		// card growing in focus does not grow the picture behind it)
		float kx = frost->w / 1920.f, ky = frost->h / 1080.f;
		Rect at = gfx::grown(card);
		// a dimmed wallpaper: its glass is as much darker
		gfx::image(*frost, card, opacity, radius, {1, 1, 1, 1}, 1 - dim, {at.x * kx, at.y * ky, at.w * kx, at.h * ky});
	}
	// the card's shadow falls on the picture behind it, which shows through: under the card too, not only round it (a light card
	// in a dark frame looked lit from inside). Even all over, as dark as it is at the card's sides: a shadow that thinned out
	// towards the card's edges, as it does under a real card, made the edges light, like sanded glass (seen on a page of sliders)
	if (shadow) gfx::rect(card, radius, {0, 0, 0, 0.45f * 0.5f * opacity});
	Color c = color(look.bg);
	gfx::rect(card, radius, c.with_alpha(c.a * opacity));
}

// The rim: a bright edge along the top and a faint one all round (inset box-shadows). Liquid glass has none: only the lens, no
// rim of light (it showed the glass's volume).
void rim (Rect card, bool liquid, float radius = CARD_RADIUS) {
	if (liquid) return;
	gfx::ring({card.x + 1, card.y + 1, card.w - 2, card.h - 2}, radius - 1, 1, {1, 1, 1, 0.07f});
	gfx::push_clip({card.x, card.y, card.w, radius * 0.6f});
	gfx::ring({card.x + 1, card.y + 1, card.w - 2, card.h + 40}, radius - 1, 1, {1, 1, 1, 0.28f});
	gfx::pop_clip();
}

}  // namespace

void draw_plate (Rect card, const Wallpaper &wp, const UserConfig &cfg, const PlateLook &look, const PlateLook &old_look, float focus, float f, float radius, const gfx::GlassView *view) {
	if (card.w <= 0 || card.h <= 0) return;
	// no plate: the text lies on the picture, the card the remote is on too (it only grows); no glass of any kind
	if (cfg.plates == "none") return;
	if (cfg.shadows) gfx::shadow(card, radius, 34, 70, {0, 0, 0, 0.45f});
	const TexturePtr &frost = cfg.glass ? wp.glass().frost : nullptr;
	const TexturePtr &old_frost = cfg.glass ? wp.old_glass().frost : nullptr;
	bool liquid = liquid_on(cfg);
	// The new layer fades in over the old one. With glass the old one stays whole until it is covered (the sharp wallpaper never
	// shows through half-way); with the colour alone both fade.
	if (f < 1) layer(card, radius, old_frost, old_look, frost || old_frost ? 1 : 1 - f, wp.dim(), liquid, cfg.shadows, LIQUID, view);
	layer(card, radius, frost, look, f < 1 ? f : 1, wp.dim(), liquid, cfg.shadows, LIQUID, view);
	if (focus > 0) gfx::rect(card, radius, color(look.focus).with_alpha(look.focus.a * focus));
	rim(card, liquid, radius);
}

void draw_glass_tile (Rect tile, float radius, const Wallpaper &wp, const UserConfig &cfg, const PlateLook &look, const PlateLook &old_look, float focus, float f) {
	const TexturePtr &frost = cfg.glass ? wp.glass().frost : nullptr;
	const TexturePtr &old_frost = cfg.glass ? wp.old_glass().frost : nullptr;
	bool liquid = liquid_on(cfg);
	// the cards' lens, as much smaller as the corners are
	const gfx::LiquidGlass lens{radius, LIQUID.thickness * radius / LIQUID.bevel, LIQUID.dispersion, LIQUID.ior};
	// what a card is made of, the shade under the glass too, or the tiles are lighter than the cards
	if (f < 1) layer(tile, radius, old_frost, old_look, frost || old_frost ? 1 : 1 - f, wp.dim(), liquid, cfg.shadows, lens);
	layer(tile, radius, frost, look, f < 1 ? f : 1, wp.dim(), liquid, cfg.shadows, lens);
	// lit up: the chosen one, and a little all of them on the row's own plate, which is the same glass
	float rest = cfg.rowPlate ? 0.1f : 0, light = rest + (0.22f - rest) * focus;
	if (light > 0) gfx::rect(tile, radius, {1, 1, 1, light});
	rim(tile, liquid, radius);
}

namespace { TexturePtr under_glass; }

float under_blur (const UserConfig &cfg, bool popup) {
	if (!cfg.glass) return 0;
	// at least as blurred as 80 % frost: under a dialog lie the cards' words and lines, not a picture, and at the cards' own
	// strength (20 % on the TV) they could be read through it, mixed with the dialog's own (seen on the TV)
	return popup ? std::max(frost_blur(cfg.frost), frost_blur(80)) : frost_blur(cfg.frost);
}
void set_under_glass (const TexturePtr &glass) { under_glass = glass; }
bool have_under_glass () { return under_glass != nullptr; }

void draw_plate_over (Rect card, const UserConfig &cfg, float dim, float dim_open, float radius) {
	if (card.w <= 0 || card.h <= 0) return;
	if (cfg.shadows) gfx::shadow(card, radius, 34, 70, {0, 0, 0, 0.45f});
	bool liquid = liquid_on(cfg);
	// the glass (and the shadow under the plate), then the colour: in "auto" the light or the dark one, as the GPU measured it
	std::string mode = plate_mode_for_popups(cfg.plates);
	bool by_under = mode != "neutral" && mode != "light" && mode != "dark";
	PlateLook glass_only = plate_look_at(mode, cfg.theme, 0);
	if (by_under) glass_only.bg.a = 0;
	layer(card, radius, cfg.glass ? under_glass : nullptr, glass_only, 1, dim, liquid, cfg.shadows);
	if (by_under)
		gfx::under_rect(card, radius, color(plate_look_at(mode, cfg.theme, 0).bg), color(plate_look_at(mode, cfg.theme, 1).bg),
			LIGHT_PLATE_BELOW / std::max(0.01f, 1 - dim_open));
	rim(card, liquid, radius);
}

void draw_popup_plate (Rect box, float radius, const UserConfig &cfg, Color base, float dim, float dim_open) {
	// opaque under the glass: with Glass off the plate's colour alone does not hide what is under it
	gfx::rect(box, radius, base);
	draw_plate_over(box, cfg, dim, dim_open, radius);
}
