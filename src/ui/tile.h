// A tile of an app or an input (components/Tile.tsx): its box with the artwork, an input's glyph, a built-in symbol or a
// monogram. The home row and the grids of Settings frame it each in their own way.
#pragma once

#include "gfx/gfx.h"
#include "ui/theme.h"

#include <string>

struct TileModel {
	std::string key, label;
	std::string imagePath;       // full-bleed artwork (app icons)
	std::string glyphPath;       // LG's grey line-art input icons, drawn smaller and lightened
	std::string glyph;           // a built-in symbol: "house", "tv", "gear"
	std::string color;           // the monogram's background when there is no artwork
	bool dimmed = false;         // an input with nothing plugged in: drawn faded
	std::string note;            // a second line under the name, in the muted colour (the device on an input)
	bool smallArt = false;       // the artwork may be a site's small icon: then it stands in the middle, on the tile's colour
	bool plain = false;          // it keeps its own icon and colour in any icon style (last: tiles are made field by field)
};

/** Settings → Appearance → Icon style, for all the tiles drawn from now on (the home screen sets it, as it does the theme). */
void set_icon_style (const std::string &style);
/** Is this tile drawn in one colour? */
bool one_colour (const TileModel &m);
bool glass_tile (const TileModel &m);
/** The colour of a tile's box, in the style. A glass tile's is what it has where there is no glass: on the dark screens. */
Color tile_box (const TileModel &m, const Theme &t, bool focused);
/** The box at `frame` (radius `r`, grown by `s` from a tile of `ts` px) in colour `box` (a monogram's own colour wins), with what
 *  is in it. `icon_scale`: the icon size setting, in %. */
void draw_tile_art (const TileModel &m, Rect frame, float r, float s, int ts, int icon_scale, const Theme &t, Color box);
