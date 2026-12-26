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
 *  plate has come (Wallpaper::fade on the picture of the board, Wallpaper::change on a card drawn over it every frame). */
void draw_plate (Rect card, const Wallpaper &wallpaper, const UserConfig &cfg, const PlateLook &look, const PlateLook &old_look,
	float focus, float fade, float radius = CARD_RADIUS);
/** A tile of the same glass (Settings → Appearance → Icon style: Glass): the plates' colour, glass and shade, as their settings
 *  say, so that it looks as the cards do; on the row's own plate with a little light over it, or it would not stand out. */
void draw_glass_tile (Rect tile, float radius, const Wallpaper &wallpaper, const UserConfig &cfg, const PlateLook &look, const PlateLook &old_look, float focus, float fade);
/** A plate over `glass`: what is under it on the screen made into glass (gfx::frost_under), already as dark as it shows there.
 *  Its colour, in "auto" (Settings → Card background), is chosen on the GPU for how bright it is under rects[band] of
 *  gfx::measure_under, in the same frame. The banners, which come over any screen. */
void draw_plate_over (Rect card, const TexturePtr &glass, const UserConfig &cfg, int band, float radius = CARD_RADIUS);
/** A popup's glass (the dialogs, the list over a quick setting), as the banners': what is on the screen under `box` now, made into
 *  glass and measured for its colour. Call before anything is drawn over that part (the dimming round a dialog), then
 *  draw_popup_plate. Null where the screen cannot be copied: the caller draws its own plain box. */
TexturePtr popup_glass (Rect box, const UserConfig &cfg);
/** The plate of a popup over popup_glass's picture, with the cards' shadow, glass, colour and rim. */
void draw_popup_plate (Rect box, float radius, const TexturePtr &glass, const UserConfig &cfg, Color base);
