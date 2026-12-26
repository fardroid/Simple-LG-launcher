// What the page on the phone can see and change (Settings → Home screen → Set up from a phone; assets/app/phone.html is the page,
// sys/web_server.h serves it). The page works only while that screen is open on the TV: closed, everything but the page itself is
// refused, and the page says how to open the screen again.
// The calendars' links are secret: the phone gets only their site and last characters, but for the copy it asks for (Backup).
#pragma once

#include "data/collection_store.h"
#include "data/config.h"
#include "data/homemode.h"
#include "data/prefs.h"
#include "sys/web_server.h"

#include <atomic>
#include <functional>
#include <optional>
#include <string>
#include <vector>

/** A tile of the home row as the phone lists it. */
struct PhoneTile {
	std::string key, label, original;      // the name shown, and the TV's own
	std::string kind;                      // app input own link
	std::string image, glyph, color;       // its picture (a file), or a symbol, on a colour
	bool small = false;                    // a site's small icon, in the middle of the tile
	bool shown = true;
};

/** A question open on the TV (Restart the TV?), or its "please wait" (`yes` empty): the phone shows the same, and either answers. */
struct PhoneQuestion {
	std::string title, text, yes, points_title;
	std::vector<std::string> points;
	bool danger = false;
};
/** The last banner of the TV; `n` counts them, so that the phone shows each once. */
struct PhoneNotice { int n = 0; std::string kind, title, text; };

/** What the launcher gives the page. All called on the main thread but `icon`. */
struct PhoneHost {
	std::string data_dir, package_dir, version;
	CollectionStore *store = nullptr;
	std::function<UserConfig()> config;
	std::function<void(const UserConfig &)> save;
	/** The row's tiles in their order, then the hidden ones. */
	std::function<std::vector<PhoneTile>()> tiles;
	std::function<void(const std::vector<std::string> &)> order;
	std::function<void(const std::string &key, bool shown)> show;
	/** The picture on the TV's screen now (empty: the theme's gradient), and how much it is darkened. */
	std::function<std::string()> picture;
	std::function<float()> dim;
	/** Puts a picture just added on the TV's screen. */
	std::function<void(const std::string &)> show_picture;
	/** An icon file's bytes, from a folder only root may read too. On a thread of the server. */
	std::function<bool(const std::string &path, std::string &data)> icon;
	/** The logo of an icon alone, a PNG file (gfx/mono.h); false when it has none. On a thread of the server. */
	std::function<bool(const std::string &path, std::string &png)> logo;
	/** The calendar's own name, once it was read; else "". */
	std::function<std::string(const std::string &source)> calendar_name;
	/** A web page was added: its icon may be fetched. */
	std::function<void(const WebLink &)> link_added;
	// Settings → Home screen, as on the TV: its rows, and what they do
	std::function<SystemInfo()> system;
	/** A row pressed, as OK on it on the TV. */
	std::function<void(const std::string &id)> press;
	std::function<std::vector<std::string>()> languages;           // the settings of the language, in the TV's order
	std::function<std::optional<HomeModeInfo>()> home_mode;        // how the launcher opens (none: not read yet)
	std::function<void(const std::string &mode)> pick_mode;        // asks first
	std::function<std::optional<PhoneQuestion>()> question;
	std::function<void(bool yes)> answer;
	std::function<PhoneNotice()> notice;
	/** Runs on the main thread; false when it did not come to it in time. Called on the server's threads. */
	std::function<bool(std::function<void()>)> on_main;
};

class PhoneApi {
public:
	explicit PhoneApi (PhoneHost host) : host_(std::move(host)) {}
	WebResponse handle (const WebRequest &r);
	void set_open (bool open) { open_ = open; if (open) seen_ = 0; }
	/** When a phone last asked for anything (steady clock, ms; 0: not since the screen opened). */
	double seen () const { return seen_; }

private:
	WebResponse page ();
	WebResponse state (const WebRequest &r);
	WebResponse change (const WebRequest &r);
	WebResponse add_link (const WebRequest &r);
	WebResponse add_photo (const WebRequest &r);
	WebResponse add_icon (const WebRequest &r);
	WebResponse backup ();
	WebResponse restore (const WebRequest &r);
	WebResponse file (const WebRequest &r);

	PhoneHost host_;
	std::atomic<bool> open_{false};
	std::atomic<double> seen_{0};
};

// --- the parts below work on the settings alone (main thread)

/** Where the photos sent from the phone are kept, and their previews. */
std::string own_photos_dir (const std::string &data_dir);
std::string own_icons_dir (const std::string &data_dir);
/** The pictures of the wallpaper, whatever its mode (a folder's: the pictures in it). */
std::vector<std::string> wallpaper_pictures (const WallpaperConfig &w);
/** The wallpaper made of these: the default background, one picture or a slideshow. The interval and the shuffle stay. */
void set_wallpaper_pictures (WallpaperConfig &w, std::vector<std::string> paths);
/** Applies one change the page asked for (its JSON). Returns why not, in the launcher's language; empty when it is done. */
std::string phone_change (const std::string &body, UserConfig &c, const CollectionStore &store, const std::string &data_dir);
/** The copy of the settings the phone keeps, the tiles' own icons in it; and the settings read back from one (false: not a copy).
 *  `icons`: the icon files in it, by name. */
std::string backup_json (const UserConfig &c, const std::string &data_dir, const std::string &version);
bool read_backup (const std::string &text, UserConfig &c, std::map<std::string, std::string> &icons);
std::string base64 (const std::string &data);
std::string from_base64 (const std::string &text);
