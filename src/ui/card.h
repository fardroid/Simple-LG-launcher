// The plate under a card (.card, .frost and components/Frost.tsx): its soft shadow, the frosted glass (the blurred wallpaper,
// lined up with the picture behind the card), the plate's colour over it, the focus layer, and the rim.
#pragma once

#include "data/config.h"
#include "gfx/gfx.h"
#include "ui/plates.h"
#include "ui/wallpaper.h"

/** The cards' corners: 60 px (36 before 2.2.7), so that liquid glass's bevel, never wider than the corner's radius, can be wide
 *  (archisvaze/liquid-glass's default, chosen on a page of sliders: radius 60, bevel 60, thickness 80, index 3); the same with
 *  every kind of glass, so that the cards keep their shape when it is changed. */
constexpr float CARD_RADIUS = 60;

/** `look` / `old_look`: the plates' colour for the current and the previous picture (they change in the wallpaper's fade).
 *  `focus`: 0-1, the stronger layer of a card the remote is on. `fade`: 0-1, how far the change from the previous picture's
 *  plate has come (`view`: where the wallpaper is, while it moves) (Wallpaper::fade on the picture of the board, Wallpaper::change on a card drawn over it every frame). */
void draw_plate (Rect card, const Wallpaper &wallpaper, const UserConfig &cfg, const PlateLook &look, const PlateLook &old_look,
	float focus, float fade, float radius = CARD_RADIUS, const gfx::GlassView *view = nullptr);
/** A tile of the same glass (Settings → Appearance → Icon style: Glass): the plates' colour, glass and shade, as their settings
 *  say, so that it looks as the cards do; on the row's own plate with a little light over it, or it would not stand out. */
void draw_glass_tile (Rect tile, float radius, const Wallpaper &wallpaper, const UserConfig &cfg, const PlateLook &look, const PlateLook &old_look, float focus, float fade);
/** How much the glass under the dialogs, the lists and the banners is blurred. `popup`: a dialog or a list is there. */
float under_blur (const UserConfig &cfg, bool popup);
/** The glass of what is under them (gfx::end_under), for the plates below; null: there is none, and they draw their own plain box. */
void set_under_glass (const TexturePtr &glass);
bool have_under_glass ();
/** A plate over that glass. Its colour, in "auto" (Settings → Card background), is chosen on the GPU for how bright it is there.
 *  `dim`: how much darker the screen under it is drawn now than the glass is (a dialog dims the screen as it opens), `dim_open`: and
 *  when it is open, for the colour. The banners, which come over any screen. */
void draw_plate_over (Rect card, const UserConfig &cfg, float dim, float dim_open, float radius = CARD_RADIUS);
/** The plate of a dialog or a list: the same, opaque under the glass. */
void draw_popup_plate (Rect box, float radius, const UserConfig &cfg, Color base, float dim = 0, float dim_open = 0);
