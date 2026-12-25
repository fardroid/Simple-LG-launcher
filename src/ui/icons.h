// Icons of the apps and inputs: decoded off the main thread, made into textures a few per frame, kept while they are used.
#pragma once

#include "gfx/gfx.h"

#include <string>

namespace icons {

/** Where icons read through the Homebrew Channel are kept (they load from there next time). */
void set_cache_dir (const std::string &dir);

/** An icon file's bytes, also from a folder only root may read (then kept). Worker threads. */
bool bytes (const std::string &path, std::string &data);
/** The texture for a picture file, or null while it is loading (or could not be read). `size`: the largest side it is shown at. */
TexturePtr get (const std::string &path, int size);
/** The icon's logo alone, white, to be tinted (gfx/mono.h). False: it has none, and is better drawn as it is; true with a null
 *  `out`: not known yet. */
bool shape (const std::string &path, TexturePtr &out);
/** The same logo as a PNG file, for the phone. Worked out on the spot: not on the main thread. */
bool logo_png (const std::string &path, std::string &data);
/** The colour the icon stands on (gfx/ground.h); false while it is loading, or when it is see-through there. */
bool ground (const std::string &path, Color &out);
/** Uploads what has been decoded meanwhile (at most a few per call); true when anything new can be drawn. */
bool upload_ready ();

}  // namespace icons
