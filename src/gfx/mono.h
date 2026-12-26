// An app's icon turned into its logo's shape alone (Settings → Appearance → Icon style): the background goes, what is left is one
// colour, and all the logos come out about as large. The idea is Hearth's (src/lib/monoicon.ts); the way is this version's own.
#pragma once

#include "gfx/image.h"

#include <memory>
#include <string>

/** The logo of an icon as white with its shape in the alpha, cut to its edges; null when there is none to be told (a photo, a picture
 *  that fills the whole icon): the icon is better left as it is. */
std::shared_ptr<Pixels> logo_shape (const Pixels &icon);
/** The room a shape of this size takes in a tile of `side`: wide ones wider, tall ones lower, so that they look the same size. */
void logo_size (int w, int h, float side, float &out_w, float &out_h);
/** A shape as a PNG file's bytes (grey and alpha, not compressed: it only goes over the home network). */
std::string shape_png (const Pixels &shape);
