// Icons of the apps and inputs: decoded off the main thread, made into textures a few per frame, kept while they are used.
#pragma once

#include "gfx/gfx.h"

#include <functional>
#include <string>
#include <vector>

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
/** Looks in the background whether these icons are newer on the TV than their kept copies (an app was updated), and puts those in
 *  their place, in the copies and on the screen; the ones shown stay until then. `done`, on the main thread: false when it could
 *  not be asked now (the Homebrew Channel does not answer yet, or it is being asked already). */
void refresh (const std::vector<std::string> &paths, std::function<void(bool)> done);
/** Uploads what has been decoded meanwhile (at most a few per call); true when anything new can be drawn. */
bool upload_ready ();

}  // namespace icons
