// The apps and inputs on the TV (lib/apps.ts, lib/inputs.ts, lib/launch.ts). Up to webOS 25 a native app may
// ask the TV for the lists itself; webOS 26 refuses it, and they are read as root through the Homebrew Channel (apps.cpp).
#pragma once

#include "data/config.h"

#include <functional>
#include <optional>
#include <string>
#include <vector>

struct AppEntry {
	std::string id, title;
	std::string iconPath;       // a file on the TV (the app's own icon) or in the package (icons/apps/); empty: a monogram
	std::string color;          // the monogram's background
	int removable = -1;         // LG's "can be removed" flag: 1, 0, or -1 when the TV did not say
	// A web page pinned from the TV's browser: the TV lists each one under the browser's id, told apart by its launch point.
	// `id` is that launch point's then (so each is moved and hidden by itself), and these say how to open it; empty for an app.
	std::string appId;          // the app that opens it (com.webos.app.browser)
	std::string params;         // what the app is given (the page's address), as JSON
	bool bookmark () const { return !appId.empty(); }
	bool link () const { return id.rfind("link:", 0) == 0; }      // added from the phone: the launcher's own, not the TV's
};

struct InputSource {
	std::string id;          // HDMI_1
	std::string appId;       // com.webos.app.hdmi1: launching it switches to the input
	std::string label;
	int port = 0;
	bool connected = true;   // something is plugged in (the TV's own flag; true when it does not say)
	std::string device;      // the name the device plugged in announces over HDMI, when the TV knows it
	std::string icon;        // file name in icons/inputs/
};

/** The live list from the app manager; `done` on the main thread (an empty list when the TV did not answer). */
void list_apps (std::function<void(std::vector<AppEntry>)> done);
/** The webOS release (10 is webOS 25), known once a list has been read; 0 or less: not known. */
int tv_release ();
/** Live TV (when the TV has a tuner) and the external inputs, by port; none when the TV did not answer. */
void list_inputs (const std::string &live_tv_label, const std::string &launcher_label, std::function<void(std::optional<std::vector<InputSource>>)> done);
/** The list with the web pages added from the phone after the TV's apps (those that were in it are replaced). */
std::vector<AppEntry> with_links (std::vector<AppEntry> apps, const std::vector<WebLink> &links);
/** The list as last seen (for an instant first paint), and keeping it. */
std::vector<AppEntry> cached_apps (const std::string &file);
void cache_apps (const std::string &file, const std::vector<AppEntry> &apps);

/** Opens an app or an input; `done(ok)` on the main thread. For an HDMI input the TV is first asked what is plugged in (400 ms at
 *  most, 700 on webOS 26), to name the player behind a soundbar or receiver (player_behind in inputs.h). */
void launch_app (const std::string &id, std::function<void(bool)> done = nullptr);
/** Opens an app of the list, or a pinned web page in its app, as LG Home does. */
void launch_entry (const AppEntry &a, std::function<void(bool)> done = nullptr);
/** The TV's own Settings app: it opens over the launcher, which stays in sight round it (an overlay, not a full-screen app). */
bool opens_over (const std::string &id);
/** The TV's own Settings app: the first of its ids that exists. */
void launch_system_settings (std::function<void(bool)> done = nullptr);

/** Where the package's own files are (icons/apps, icons/inputs...). */
void set_package_dir (const std::string &dir);
const std::string &package_dir ();
