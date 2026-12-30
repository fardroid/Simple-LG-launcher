// The apps' pictures for the card that goes back into a tile (Home::draw_open), as on a phone:
//  - the app's screen as Home is pressed, taken with the TV's own screenshot service. It is for this one time and never kept;
//  - when there is none (the app closed by itself), its start-up picture (appinfo.json's splashBackground). A small copy of each is
//    kept in the launcher's folder, as most apps' folders may not be read without root.
// Everything here is called on the main thread.
#pragma once

#include "gfx/gfx.h"

#include <functional>
#include <string>
#include <vector>

namespace pictures {

/** `splash_dir`: where the start-up pictures' copies are kept. `shot_dir`: a folder of the launcher's own in the TV's memory (/tmp),
 *  through which a screenshot passes: it is deleted as soon as it is read. */
void set_dirs (const std::string &splash_dir, const std::string &shot_dir);
/** Looks up the start-up pictures of these apps, one after another, and makes the copies that are missing. */
void prepare (const std::vector<std::string> &ids);
/** This app comes to the front, over the launcher: its start-up picture is loaded, the only one kept (2 MB of video memory). */
void want (const std::string &id);
/** That picture has come (it is read off the main thread, after the app is already in front). */
extern std::function<void()> on_kept;
/** The launcher is in front again: none is kept. */
void drop ();
/** The app's start-up picture; null: it has none, or it is not loaded yet. */
TexturePtr splash (const std::string &id);

/** False once the TV refused a screenshot (webOS 26 may): it is not asked again. */
bool can_shoot ();
/** What is on the screen now, or null. */
void shoot (std::function<void(TexturePtr)> done);

}  // namespace pictures
