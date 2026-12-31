// Simple LG launcher, native: the window, the main loop and the pieces put together (app.tsx of the web version).
// Draws only when something changed or moves (the compositor shows at most 48 frames a second here anyway), with vsync on.

#include "appid.h"          // build/inc, from the Makefile
#include "core/log.h"
#include "core/tasks.h"
#include "gfx/image.h"
#include "data/apps.h"
#include "data/config.h"
#include "data/order.h"
#include "data/phone.h"
#include "data/prefs.h"
#include "data/homemode.h"
#include "data/idle_off.h"
#include "data/inputs.h"
#include "data/quick.h"
#include "data/sleep_timer.h"
#include "data/uninstall.h"
#include "data/running_apps.h"
#include "data/storage.h"
#include "data/collection.h"
#include "data/collection_store.h"
#include "data/sun.h"
#include "data/update.h"
#include "data/weather.h"
#include "data/calendar.h"
#include "data/cities.h"
#include "data/feeds.h"
#include "data/quote.h"
#include "gfx/gfx.h"
#include "gfx/text.h"
#include "i18n/dates.h"
#include "i18n/i18n.h"
#include "sys/fs.h"
#include "core/sha256.h"
#include "sys/http.h"
#include "sys/luna.h"
#include "sys/web_server.h"
#include "sys/sound.h"
#include "ui/anim.h"
#include "ui/home.h"
#include "ui/app_menu.h"
#include "ui/gallery.h"
#include "ui/home_method.h"
#include "ui/quick_panel.h"
#include "ui/icons.h"
#include "ui/phone_screen.h"
#include "ui/pickers.h"
#include "ui/settings.h"
#include "ui/notices.h"
#include "ui/passage.h"
#include "ui/under_glass.h"
#include "ui/pictures.h"
#include "ui/card.h"
#include "ui/saver.h"
#include "ui/saver_plate.h"
#include "ui/wallpaper.h"

#include <SDL.h>
#include <nlohmann/json.hpp>

#include <signal.h>
#include <sys/prctl.h>
#include <sys/stat.h>
#include <sys/wait.h>
#include <unistd.h>
#include <utime.h>

#include <algorithm>
#include <chrono>
#include <condition_variable>
#include <cmath>
#include <map>
#include <set>
#include <mutex>
#include <regex>
#include <thread>
#include <cstring>
#include <deque>
#include <ctime>

using json = nlohmann::json;

namespace {

const char *APP_ID = APP_ID_TEXT;                 // make ID=…: the development id, or the web version's (build/inc/appid.h)
// The id it runs under: its own, or LG Home's while the Swap has put it in LG Home's place (the app manager starts it with
// {"appId":"com.webos.app.home"}). It registers under this one; the tools and the data stay its own (APP_ID).
std::string RUN_ID = APP_ID;
bool AS_HOME = false;                             // RUN_ID is LG Home's: the Swap is on
const std::string DATA_DIR = DATA_DIR_TEXT;
const std::string WEB_CONFIG = "/media/developer/launcher-config.json";

struct App {
	SDL_Window *win = nullptr;
	UserConfig cfg;
	std::string lang = "en", tv_lang = "en", tv_tag;
	bool tv_told = false;                      // the TV has said its language (or did not answer): what is fetched in it may be
	std::string tv_country;                    // the country set on the TV ("IT"), for the order of the cities
	bool h24 = true, tv_h24 = true;
	std::vector<AppEntry> apps;
	std::vector<InputSource> inputs;
	std::map<int, std::string> device_names;   // HDMI port -> the name of the device on it (read_device_names)
	std::string devices_for;                   // the plugged-in inputs those names were read for
	bool devices_busy = false;
	Home home;
	Wallpaper wallpaper;
	// what is on the screen: the home screen, Settings, or a sheet opened from Settings over it
	enum class Screen { home, settings, picker, gallery, home_method, phone } screen = Screen::home;
	PhoneScreen phone_screen;
	PhoneApi *phone = nullptr;                 // the page for a phone: made when its screen first opens, and kept (its server runs on)
	int phone_port = 0;
	double phone_opened = 0, phone_checked = 0;
	PhoneNotice notice;                        // the last banner, which the phone shows too
	HomeMethod home_method;
	bool told_chooser = false;                 // the banner about a way on beside Home Chooser has been shown
	std::optional<HomeModeInfo> home_mode;     // how the launcher opens on Home (tools/homemode.sh), read when Settings opens
	std::string mode_busy;                     // the way being switched to
	double name_at = -1;                       // the Swap and the Helper: when to name it the last input (it came to the front)
	bool default_home = false;                 // the official way is on (defaulthome.sh refresh said so, or a switch to it)
	bool helper_on = false;                    // the helper is on (helper.sh refresh said so, or a switch to it)
	bool helper_known = false;                 // ... and that has been read
	UpdateState update;                        // a new version of the launcher (data/update.h)
	// the banner at the top is shown once: for each new version, and once each time the TV comes to need a restart (file "banners")
	std::string banner_version;                // the version it was shown for
	bool banner_restart = false;               // shown for the restart needed now
	Root root = Root::unknown;                 // can the TV run commands as root (told when Settings opens: read_mode)
	std::string root_detail;                   // what it said when it could not
	double update_next = -1;                   // when to look for one next (-1: not while the setting is off)
	bool update_busy = false;
	std::string front_app;                     // the app in front (getForegroundAppInfo), "" between two
	double lg_home_by_us = -1;                 // when the launcher itself last opened LG Home (its tile)
	Settings settings;
	Picker picker;
	Gallery gallery;
	CollectionStore collection;      // the wallpaper collection: its list and its downloads, which go on in the background
	AppMenu menu;                    // confirmations and tile actions
	AppMenu running_menu;            // Running Apps in Quick settings
	std::optional<std::vector<std::string>> running_apps;     // Running Apps: what it lists (none: not read)
	bool reading_running_apps = false;
	QuickPanel quick;                // over the home screen: Down from the row
	double sleep_end = 0;            // the TV's sleep timer: when it ends (wall_ms), 0: it is off
	int sleep_minutes = 0;           // the minutes left, as shown (show_sleep: every minute)
	bool no_sleep_timer = false;     // the TV did not say what is left of it: it has none
	bool sleep_busy = false;         // it is being read or set
	double sleep_at = -1;            // when it is read next: as the launcher starts, and comes to the front (it can be changed elsewhere)
	std::string menu_key;            // the tile it is for
	Notices notices;                 // the banners at the top, over every screen
	Saver saver;                     // the screen saver over the home screen
	double last_input = 0;           // the last key, pointer move or click (the screen saver and idle_off count from it)
	IdleOff idle_off;                // the TV switched off after a while without one
	std::optional<TvIdle> tv_idle;   // the TV's own switching off without the remote (none: it has none, or it is not read yet)
	bool idle_busy = false;          // it is being set
	bool tv_on = true;               // the TV is not in standby (getPowerState), where the launcher stays loaded and its clock runs on
	bool wallpaper_chosen = false;   // the wallpaper was just chosen: a picture of it that cannot be shown is said, once
	bool mode_asking = false;        // Home Chooser's choice is being asked for (watch_mode)
	double mode_watch = 0;           // and when it is next
	std::set<int> swallowed;         // keys that woke the screen saver: their repeats and release do nothing else
	std::string version;
	bool closing_app = false;
	bool first_start = false;        // just installed: never started before
	bool manual_refresh = false;     // the "Refresh list" button: say what was found
	bool over_dirty = false;         // to be drawn again too, but nothing under the dialogs and the quick settings changed
	bool dirty = true, running = true, front = true;
	Passage passage;             // the motion of opening an app and of coming back
	std::string behind;          // the app over the launcher: it closes into its tile; "" once the launcher is back, and when the TV goes off
	std::string opened_app, opened_tile;      // the app opened last from a tile, and that tile's key (a pinned web page's is not its app's)
	std::string over;            // what the TV says is in front now (empty: nothing)
	double raise_at = -1;        // Home was pressed and the app's last screen is being taken: the window comes to the front by then
	bool raise_next = false;     // ... after the next frame, which has it
	double icons_at = -1, icons_checked = -1;        // when the kept icons are compared with the apps' own, and when they last were
	int icons_tries = 0;
	double pictures_at = 8000;   // when the apps' start-up pictures are looked up: after the start's own work
	bool wipe_on_exit = false;   // Settings → Reset the launcher without root: its data goes as it closes
	int last_minute = -1;
	// the weather: what is shown, when to fetch next, and how many tries have failed in a row
	std::optional<WeatherData> weather;
	double weather_next = 0;
	int weather_fails = 0;
	bool weather_busy = false;
	int weather_host_saved = 0;      // the Open-Meteo host in the file weather-host (the one that answered last)
	std::optional<CalendarData> calendar;
	double cal_next = 0;
	int cal_fails = 0;
	bool cal_busy = false;
	bool cal_partial = false;        // some calendars could not be read last time: not fresh, whatever its age
	std::optional<NewsData> news;
	double news_next = 0;
	int news_fails = 0;
	bool news_busy = false;
	std::optional<Quote> quote;
	double quote_next = 0;
	int quote_fails = 0;
	bool quote_busy = false;
};

// a widget that could not fetch tries again after these waits (the last one repeats); short at first, as right after the TV
// starts its network takes a while to come up (TIMING.retryMs)
const double RETRY_MS[] = {15000, 30000, 60000, 120000, 600000, 1800000};

double wall_ms () {
	return (double)std::chrono::duration_cast<std::chrono::milliseconds>(std::chrono::system_clock::now().time_since_epoch()).count();
}

App app;

AppMenu *active_menu () {
	if (app.menu.open()) return &app.menu;
	return app.running_menu.open() ? &app.running_menu : nullptr;
}

/** A banner at the top of the screen (ui/notices.h), over whatever screen is open. */
void notify (NoticeKind kind, const std::string &title, const std::string &text = "") {
	app.notices.show(kind, title, text, now_ms());
	app.notice = {app.notice.n + 1, kind == NoticeKind::done ? "done" : kind == NoticeKind::error || kind == NoticeKind::restart ? "error" : "info", title, text};
	app.dirty = true;
}

void apply_lang () {
	std::string was = app.lang;
	app.lang = app.cfg.language == "auto" ? app.tv_lang : app.cfg.language;
	set_lang(app.lang);
	// the quote is in the launcher's language: another one (the TV's language read only now, after a start in English) is
	// fetched at once, and the one in the old language is not shown meanwhile
	if (app.lang != was) {
		app.quote_next = 0;
		app.quote_fails = 0;
		app.home.set_quote(app.quote && app.quote->lang == app.lang ? app.quote : std::nullopt, app.cfg.quote.on);
	}
	app.h24 = app.cfg.clockFormat == "tv" ? app.tv_h24 : app.cfg.clockFormat == "24h";
	app.home.set_lang(app.lang, app.h24);
}

/** A tile with the name and the icon given to it on the phone, if any. */
TileModel dressed (TileModel m) {
	if (auto n = app.cfg.names.find(m.key); n != app.cfg.names.end()) m.label = n->second;
	if (auto i = app.cfg.icons.find(m.key); i != app.cfg.icons.end()) {
		m.imagePath = join_path(own_icons_dir(DATA_DIR), i->second);
		m.glyph.clear();
		m.glyphPath.clear();
		m.smallArt = false;
	}
	if (std::find(app.cfg.plainIcons.begin(), app.cfg.plainIcons.end(), m.key) != app.cfg.plainIcons.end()) m.plain = true;
	return m;
}

TileModel app_tile (const AppEntry &a) { return dressed({a.id, a.title, a.iconPath, "", "", a.color, false, "", a.bookmark()}); }
// An input's picture from the kind of device the TV names for it (the name of LG's own icon file): the native version's own line
// icons on one colour for all the inputs
std::string input_glyph (const std::string &lg_icon) {
	std::string n = lg_icon.substr(0, lg_icon.find('.'));
	if (n == "tv" || n == "antenna" || n == "satellite") return "in-antenna";
	if (n == "gameconsole") return "in-gamepad";
	if (n == "streamingbox" || n == "settopbox" || n == "bluray" || n == "dvd" || n == "vcr" || n == "portaltv") return "in-settop";
	if (n == "hometheater" || n == "sound") return "in-soundbar";
	if (n == "pc") return "in-pc";
	return "in-hdmi";
}

const char *INPUT_COLOR = "#1B8FA6";
TileModel input_tile (const InputSource &in) {
	TileModel m{in.appId, in.label, "", "", input_glyph(in.icon), INPUT_COLOR, false, ""};
	m.dimmed = !in.connected;
	// the device's own name, unless the TV's label for the input already says it
	m = dressed(m);
	if (in.connected && !in.device.empty() && in.device != m.label) m.note = in.device;
	return m;
}

/** LG Home and the TV's settings: tiles of the launcher's own that are moved and hidden as the apps are (the last ones in Settings →
 *  Apps), each on its own colour. They end the row until they are moved. */
std::vector<TileModel> own_tiles () {
	std::vector<TileModel> out;
	// with the Swap on, LG Home's id opens the launcher itself: no tile for it then
	// (on webOS 6 to 24 the launcher runs under its own id then too: the Swap's file says it is on)
	if (!AS_HOME && !file_exists(takeover_flag_file(APP_ID))) out.push_back({LG_HOME_TILE, "LG Home", "", "", "sys-home", "#A50034", false, ""});
	out.push_back({TV_SETTINGS_TILE, tr("TV settings", "Настройки ТВ"), "", "", "sys-gear", "#636366", false, ""});
	for (auto &t : out) t = dressed(t);
	return out;
}

/** The hide-list in use: settings from an older version listed the apps to show instead. */
std::vector<std::string> hidden_ids () {
	std::function<std::string(const AppEntry &)> app_id = [] (const AppEntry &a) { return a.id; };
	return app.cfg.hiddenIds ? *app.cfg.hiddenIds : hidden_after_upgrade(app.apps, app.cfg.appIds, app_id);
}

/** An app of the TV's list that is one of the inputs: Live TV, or an input the TV also lists as an app (com.webos.app.hdmi2, named
 *  after the device switched on over HDMI-CEC). It is that input's tile only, shown and hidden as the input (Settings → Inputs). */
bool input_twin (const std::string &id) {
	for (auto &in : app.inputs) if (in.appId == id) return true;
	// before the inputs are read
	static const std::regex hdmi(R"(com\.webos\.app\.hdmi[0-9]+)");
	return app.inputs.empty() && (id == "com.webos.app.livetv" || std::regex_match(id, hdmi));
}

/** The TV's apps without the inputs' twins. */
std::vector<AppEntry> listed_apps () {
	std::vector<AppEntry> out;
	for (auto &a : app.apps) if (!input_twin(a.id)) out.push_back(a);
	return out;
}

std::vector<AppEntry> shown_apps () {
	std::function<std::string(const AppEntry &)> app_id = [] (const AppEntry &a) { return a.id; };
	return visible_apps(listed_apps(), app.cfg.appIds, std::optional<std::vector<std::string>>(hidden_ids()), app_id);
}

/** The hide-list with `id` in it (Hide always hides: it never brings back). */
std::vector<std::string> with_hidden (const std::string &id) {
	std::vector<std::string> out = hidden_ids();
	if (std::find(out.begin(), out.end(), id) == out.end()) out.push_back(id);
	return out;
}

/** The inputs on the row: the ones chosen in Settings, in their order, then an input that the TV lists as an app as well (a
 *  device switched on over HDMI-CEC comes by itself, as its app did) unless it was hidden. */
std::vector<InputSource> shown_inputs () {
	std::vector<InputSource> out;
	for (auto &id : app.cfg.sourceIds)
		for (auto &in : app.inputs)
			if (in.appId == id && std::none_of(out.begin(), out.end(), [&] (const InputSource &o) { return o.appId == id; })) out.push_back(in);
	std::vector<std::string> hidden = hidden_ids();
	for (auto &in : app.inputs) {
		if (std::any_of(out.begin(), out.end(), [&] (const InputSource &o) { return o.appId == in.appId; })) continue;
		if (std::find(hidden.begin(), hidden.end(), in.appId) != hidden.end()) continue;
		if (std::any_of(app.apps.begin(), app.apps.end(), [&] (const AppEntry &a) { return a.id == in.appId; })) out.push_back(in);
	}
	return out;
}

/** Shows or hides an input everywhere: on the row, in Settings → Inputs, and its twin in the TV's app list (which would bring it
 *  back by itself otherwise). */
void set_input_shown (UserConfig &next, const std::string &id, bool shown) {
	auto &ids = next.sourceIds;
	ids.erase(std::remove(ids.begin(), ids.end(), id), ids.end());
	std::vector<std::string> hidden = hidden_ids();
	hidden.erase(std::remove(hidden.begin(), hidden.end(), id), hidden.end());
	if (shown) ids.push_back(id);
	else hidden.push_back(id);
	next.hiddenIds = hidden;
}

/** Apps, inputs, LG Home and the TV's settings share one order (Move to start / left / right / end). */
std::vector<TileModel> ordered_tiles () {
	std::vector<TileModel> tiles;
	for (auto &a : shown_apps()) tiles.push_back(app_tile(a));
	for (auto &in : shown_inputs()) tiles.push_back(input_tile(in));
	std::vector<std::string> hidden = hidden_ids();
	for (auto &t : own_tiles()) if (std::find(hidden.begin(), hidden.end(), t.key) == hidden.end()) tiles.push_back(t);
	std::function<std::string(const TileModel &)> key = [] (const TileModel &t) { return t.key; };
	return order_tiles(tiles, key, app.cfg.tileOrder);
}

void refresh_settings ();
void rebuild_items ();

void rebuild_items () {
	std::vector<TileModel> tiles = ordered_tiles();
	// the fixed tiles at the end: each on its own colour, as the sections of Settings
	// a new version of the launcher: its tile opens Settings on the update row (and starts the download)
	// (not on a TV that cannot install it: the row says to update in the Homebrew Channel)
	if (app.cfg.checkUpdates && app.update.step != UpdateState::Step::none && app.root != Root::no) tiles.push_back({"update", tr("Update the launcher", "Обновить лаунчер"), "", "", "sys-update", "#248A3D", false, ""});
	tiles.push_back({"settings", tr("Launcher settings", "Настройки лаунчера"), "", "", "sys-launcher", "#5245D0", false, ""});      // the app icon's colour
	app.home.set_items(tiles);
	refresh_settings();
	app.dirty = true;
}

// ---------- the start-up picture ----------
// What the TV shows while the launcher starts is appinfo.json's splashBackground: always the packaged logo card
// (splash-wallpaper.jpg, a copy of splash-default.jpg). Builds before 2.0.0 could put the wallpaper or black there, a choice
// in Settings; an update brings the package's picture back, and their note of what was written is removed.

void forget_splash () { remove(join_path(DATA_DIR, "splash.key").c_str()); remove(join_path(DATA_DIR, "splash.jpg").c_str()); }

// How much the wallpaper is dimmed now (Settings → Wallpaper → Dim the picture): the chosen strength, always or by how far into the
// night it is: by the sun over the weather's city, or by the clock (19:00 to 7:00) when no city is chosen.
float wallpaper_dim () {
	const WallpaperConfig &w = app.cfg.wallpaper;
	if (w.mode == "gradient" || w.dim == "off") return 0;
	double level = 1;
	if (w.dim == "night") {
		if (app.cfg.weather.city) level = night_level(sun_elevation(wall_ms() / 1000.0, app.cfg.weather.city->lat, app.cfg.weather.city->lon));
		else {
			std::time_t tt = std::time(nullptr);
			std::tm lt;
			localtime_r(&tt, &lt);
			level = night_level_by_clock(lt);
		}
	}
	return (float)(std::round(w.dimStrength * level) / 100.0);
}

void apply_dim () {
	if (!app.wallpaper.set_dim(wallpaper_dim())) return;
	app.home.mark_board();
	app.dirty = true;
}

/** The collection's pictures the wallpaper shows are wanted: the ones not on the TV are downloaded in the background (also after
 *  a restart), and, with `prune`, the ones it no longer shows are deleted. A slideshow of the collection's folder keeps them all. */
void sync_collection (bool prune) {
	const WallpaperConfig &w = app.cfg.wallpaper;
	std::vector<std::string> wanted;
	if (w.mode == "image") wanted.push_back(w.path);
	if (w.mode == "pictures") wanted = w.paths;
	app.collection.set_wanted(wanted);
	if (prune && !(w.mode == "folder" && w.path == collection_dir(DATA_DIR))) app.collection.prune();
}

void load_config () {
	std::string raw;
	if (read_file(join_path(DATA_DIR, "config.json"), raw)) logf("config: own");
	else if (read_file(WEB_CONFIG, raw)) logf("config: from the web version");
	else logf("config: defaults");
	// never started before: no settings, and no list of apps kept from an earlier start (it is kept at the first one)
	app.first_start = raw.empty() && !file_exists(join_path(DATA_DIR, "apps.json"));
	// config.json is written only when the person changes something (a setting, the row, the city...): without it the
	// launcher has the defaults, the new look included, whether it is new or was never changed
	app.cfg = raw.empty() ? fresh_config() : parse_config(raw);
	if (app.first_start) {
		// just installed: the collection's mountains, one of them from the package at once and the others downloaded in the background.
		// Kept as settings now, as the next start is not the first. A launcher that was there before keeps its background.
		WallpaperConfig &w = app.cfg.wallpaper;
		w.mode = "pictures";
		w.paths = first_wallpaper(DATA_DIR);
		w.path = w.paths[0];
		bool placed = place_first_photo(join_path(package_dir(), "first-wallpaper.jpg"), DATA_DIR);
		bool saved = write_file(join_path(DATA_DIR, "config.json"), config_json(app.cfg));
		logf("first start: the mountains are the wallpaper (the first photo %s, settings %s)", placed ? "in place" : "NOT in place", saved ? "saved" : "NOT saved");
	}
	// taken over from the web version: kept as this version's own at once (that file is the web version's, and stays as it was)
	if (!file_exists(join_path(DATA_DIR, "config.json")) && !raw.empty() && !write_file(join_path(DATA_DIR, "config.json"), config_json(app.cfg)))
		logf("config: could not save");
	app.home.set_config(app.cfg);
	app.wallpaper.configure(app.cfg.wallpaper, app.cfg.theme, app.cfg.glass ? app.cfg.frost : Wallpaper::NO_GLASS);
	apply_dim();
	apply_lang();
	sync_collection(true);
}

// The names the devices on the HDMI inputs announce (HDMI-CEC), where the TV's list of inputs does not have them (older webOS):
// its list of devices is asked through the root shell, only when what is plugged in has changed. webOS 25 and newer have no such
// service. A TV that cannot be asked (no root) shows no names.
void read_device_names (const std::string &plugged) {
	if (app.devices_busy || plugged == app.devices_for || tv_release() >= 10) return;
	app.devices_busy = true;
	run_background([plugged] {
		bool ok = false;
		std::string why;
		std::string reply = hbc_exec(std::string("luna-send -n 1 ") + CEC_LIST_URI + " '{}'", 6000, &ok, &why);
		post_main([plugged, ok, why, reply] {
			app.devices_busy = false;
			app.devices_for = plugged;
			auto names = ok ? device_names(reply) : std::map<int, std::string>();
			// the reply's start goes to the log once per change: what this TV answers is how the names are known to work on it
			logf("input devices: %s%s -> %d named", ok ? "" : "not read: ", (ok ? reply : why).substr(0, 300).c_str(), (int)names.size());
			if (names == app.device_names) return;
			app.device_names = names;
			for (auto &in : app.inputs) {
				auto it = in.id.rfind("HDMI", 0) == 0 ? names.find(in.port) : names.end();
				if (it != names.end()) in.device = it->second;
			}
			rebuild_items();
		});
	});
}

// The inputs with what is plugged in: read at the start and each time the launcher comes back to the front (a console switched
// on meanwhile). The row is built again only when something changed.
void read_lists_again ();

void refresh_inputs () {
	list_inputs(tr("Live TV", "Прямой эфир"), tr("Launcher", "Лаунчер"), [] (std::optional<std::vector<InputSource>> read) {
		if (!read) { read_lists_again(); return; }        // the inputs read before stay
		std::vector<InputSource> inputs = *read;
		std::string plugged, now_text, was_text;
		for (auto &in : inputs) {
			bool hdmi = in.id.rfind("HDMI", 0) == 0;
			auto it = hdmi ? app.device_names.find(in.port) : app.device_names.end();
			if (in.connected && in.device.empty() && it != app.device_names.end()) in.device = it->second;
			if (hdmi && in.connected && in.device.empty()) plugged += in.id + " ";
			now_text += in.appId + "|" + in.label + "|" + in.icon + "|" + (in.connected ? "1" : "0") + "|" + in.device + "\n";
		}
		for (auto &in : app.inputs) was_text += in.appId + "|" + in.label + "|" + in.icon + "|" + (in.connected ? "1" : "0") + "|" + in.device + "\n";
		if (now_text != was_text) {
			std::string there;
			for (auto &in : inputs) if (in.id.rfind("HDMI", 0) == 0 && in.connected) there += " " + in.id + (in.device.empty() ? "" : " (" + in.device + ")");
			logf("inputs: %d, plugged in:%s", (int)inputs.size(), there.empty() ? " none" : there.c_str());
			app.inputs = inputs;
			rebuild_items();
		}
		if (plugged.empty()) app.devices_for.clear();
		else read_device_names(plugged);
	});
}

// The icons are drawn from their kept copies at once; the apps' own are looked at behind that, and the new ones take their place.
// Just after a full start the Homebrew Channel may not answer yet: asked again every 5 s, for a minute at most.
void refresh_icons () {
	std::vector<std::string> paths;
	for (auto &a : app.apps) if (!a.iconPath.empty()) paths.push_back(a.iconPath);
	icons::refresh(paths, [] (bool ok) {
		if (ok) { app.icons_checked = now_ms(); app.icons_tries = 0; }
		else if (app.root != Root::no && ++app.icons_tries <= 12) app.icons_at = now_ms() + 5000;
	});
}

void refresh_apps () {
	list_apps([] (std::vector<AppEntry> apps) {
		if (!apps.empty()) apps = with_links(apps, app.cfg.links);
		bool manual = app.manual_refresh;
		app.manual_refresh = false;
		if (apps.empty()) {
			if (manual) notify(NoticeKind::error, tr("Could not read the app list", "Не удалось прочитать список приложений"));
			read_lists_again();
			return;
		}
		if (manual) {
			long added = 0;
			for (auto &a : apps) {
				bool known = false;
				for (auto &b : app.apps) known = known || a.id == b.id;
				if (!known) added++;
			}
			notify(NoticeKind::done, added > 0 ? fmt(tr("Found: {0}", "Найдено: {0}"), count(added, "new app", "new apps", "новое приложение", "новых приложения", "новых приложений")) : tr("The app list is up to date", "Список приложений актуален"));
		}
		// read again each time the launcher comes back to the front: the row is built again only when the list changed
		auto same = [] (const AppEntry &a, const AppEntry &b) { return a.id == b.id && a.title == b.title && a.iconPath == b.iconPath && a.removable == b.removable && a.appId == b.appId && a.params == b.params; };
		if (!manual && std::equal(apps.begin(), apps.end(), app.apps.begin(), app.apps.end(), same)) return;
		if (!manual) logf("apps: %d (the list changed)", (int)apps.size());
		app.apps = apps;
		cache_apps(join_path(DATA_DIR, "apps.json"), apps);
		if (app.pictures_at < 0) app.pictures_at = now_ms() + 1000;      // an app installed since
		app.icons_at = now_ms();                                         // or updated with it
		rebuild_items();
	});
	refresh_inputs();
}

// The apps or the inputs did not come: just after a full start the Homebrew Channel, which webOS 26 needs for them, starts later
// than the launcher. Asked again every 5 s, for a minute at most in one run of the launcher.
void read_lists_again () {
	static int left = 12;
	static bool waiting = false;
	if (waiting || left <= 0) return;
	waiting = true;
	left--;
	std::thread([] {
		std::this_thread::sleep_for(std::chrono::seconds(5));
		post_main([] { waiting = false; refresh_apps(); });
	}).detach();
}

void show_news ();

void ask_tv () {
	// the TV's language (for "auto") and its 12/24-hour setting (for "TV")
	luna_call("luna://com.webos.settingsservice/getSystemSettings", R"({"keys":["localeInfo"]})", [] (const std::string &r) {
		json j = json::parse(r, nullptr, false);
		std::string ui;
		if (j.is_object() && j["settings"].is_object() && j["settings"]["localeInfo"].is_object() && j["settings"]["localeInfo"]["locales"].is_object())
			ui = j["settings"]["localeInfo"]["locales"].value("UI", std::string());
		if (!ui.empty()) { app.tv_tag = ui; app.tv_lang = lang_from_tag(ui); logf("TV language %s -> %s", ui.c_str(), app.tv_lang.c_str()); }
		app.tv_told = true;
		apply_lang();
		show_news();         // the headlines kept from before are in this language and country
		rebuild_items();
	});
	// the country the TV is set to (it can differ from its language's: a Russian TV in Italy)
	luna_call("luna://com.webos.settingsservice/getSystemSettings", R"({"category":"option","keys":["smartServiceCountryCode2"]})", [] (const std::string &r) {
		json j = json::parse(r, nullptr, false);
		std::string c = j.is_object() && j["settings"].is_object() ? j["settings"].value("smartServiceCountryCode2", std::string()) : "";
		if (c.size() == 2 && isalpha((unsigned char)c[0]) && isalpha((unsigned char)c[1])) {
			app.tv_country = {(char)toupper((unsigned char)c[0]), (char)toupper((unsigned char)c[1])};
			logf("TV country %s", app.tv_country.c_str());
		}
	});
	// an OLED panel? its model name says so (OLED65C1PUB…), lib/panel.ts
	luna_call("luna://com.webos.service.tv.systemproperty/getSystemInfo", R"({"keys":["modelName"]})", [] (const std::string &r) {
		json j = json::parse(r, nullptr, false);
		std::string model = j.is_object() ? j.value("modelName", std::string()) : "";
		size_t a = model.find_first_not_of(' ');
		bool oled = a != std::string::npos && strncasecmp(model.c_str() + a, "OLED", 4) == 0;
		logf("model %s: %s", model.c_str(), oled ? "OLED" : "not OLED");
		app.home.set_oled(oled);
		app.dirty = true;
	});
	luna_call("luna://com.webos.service.systemservice/getPreferences", R"({"keys":["timeFormat"]})", [] (const std::string &r) {
		json j = json::parse(r, nullptr, false);
		std::string f = j.is_object() ? j.value("timeFormat", std::string()) : "";
		app.tv_h24 = f != "HH12";
		apply_lang();
		app.dirty = true;
	});
}

/** What the cards show is read only while someone can see it: not under an app nor in standby. What got old meanwhile is read as the
 *  launcher comes back. */
bool cards_seen () { return app.tv_on && !app.passage.away(); }
/** The same for the news and the quote, which are in the TV's language: not before it is known. */
bool words_seen () { return app.tv_told && cards_seen(); }

// Fetches the weather when it is due (on a worker); the card shows the saved reading meanwhile.
void weather_tick (double now) {
	if (!cards_seen() || !app.cfg.weather.on || !app.cfg.weather.city || app.weather_busy || now < app.weather_next) return;
	City city = *app.cfg.weather.city;
	if (weather_fresh(app.weather, city.lat, city.lon, wall_ms())) { app.weather_next = now + WEATHER_FRESH_MS; return; }
	app.weather_busy = true;
	run_background([city] {
		std::string why;
		auto d = fetch_weather(city, &why);
		post_main([d, why] {
			app.weather_busy = false;
			double now = now_ms();
			if (!d) {
				logf("weather: %s", why.c_str());
				app.weather_next = now + RETRY_MS[std::min(app.weather_fails, 5)];
				app.weather_fails++;
				return;
			}
			if (app.weather_fails) logf("weather: read after %d failed tries", app.weather_fails);
			app.weather_fails = 0;
			app.weather = d;
			app.weather_next = now + WEATHER_FRESH_MS;
			write_file(join_path(DATA_DIR, "weather.json"), weather_json(*d));
			// the host that answered is tried first after a restart too
			if (weather_host() != app.weather_host_saved) {
				logf("weather: from %s", FORECAST_HOSTS[weather_host()].c_str());
				app.weather_host_saved = weather_host();
				write_file(join_path(DATA_DIR, "weather-host"), std::to_string(app.weather_host_saved));
			}
			app.home.set_weather(app.weather);
			app.dirty = true;
		});
	});
}

// the calendars as the settings list them: a different list means different data
std::string calendar_key () {
	std::string k;
	for (auto &s : app.cfg.calendar.sources) k += s + "\n";
	return k;
}

void calendar_tick (double now) {
	if (!cards_seen() || !app.cfg.calendar.on || app.cal_busy || now < app.cal_next) return;
	std::string key = calendar_key();
	if (!app.cal_partial && calendar_fresh(app.calendar, key, wall_ms())) { app.cal_next = now + CAL_FRESH_MS; return; }
	app.cal_busy = true;
	app.home.set_calendar(app.calendar, !app.calendar);
	auto sources = app.cfg.calendar.sources;
	auto known = app.calendar;
	run_background([sources, key, known] {
		std::string why;
		auto d = fetch_calendars(sources, key, known, &why);
		post_main([d, why] {
			app.cal_busy = false;
			double now = now_ms();
			if (!d) {
				logf("calendar: %s", why.c_str());
				app.cal_next = now + RETRY_MS[std::min(app.cal_fails, 5)];
				app.cal_fails++;
			} else {
				app.calendar = d;
				app.cal_partial = !why.empty();
				if (!why.empty()) {
					// some could not be read (they keep what they had): those are tried again soon
					logf("calendar: %s", why.c_str());
					app.cal_next = now + RETRY_MS[std::min(app.cal_fails, 5)];
					app.cal_fails++;
				} else {
					app.cal_fails = 0;
					app.cal_next = now + CAL_FRESH_MS;
				}
				write_file(join_path(DATA_DIR, "calendar.json"), calendar_json(*d));
				logf("calendar: %zu events from %zu calendars", d->events.size(), d->sources.size());
			}
			app.home.set_calendar(app.calendar, false);
			app.dirty = true;
		});
	});
}

void load_calendar () {
	std::string raw;
	if (!read_file(join_path(DATA_DIR, "calendar.json"), raw)) return;
	app.calendar = usable_calendar(calendar_from_json(raw), calendar_key(), wall_ms());
	app.home.set_calendar(app.calendar, false);
}

// the news: Google News for the country in use, then the user's own feeds
std::vector<std::string> news_sources () {
	std::vector<std::string> out;
	if (app.cfg.news.google) out.push_back(google_news_url(country_of(app.cfg.news.country, app.tv_tag, app.lang), app.lang));
	out.insert(out.end(), app.cfg.news.feeds.begin(), app.cfg.news.feeds.end());
	return out;
}

std::string news_key () {
	std::string k;
	for (auto &s : news_sources()) k += s + "\n";
	return k;
}

/** The headlines there are, when they are the ones asked for now. */
void show_news () {
	bool have = app.news && app.news->key == news_key();
	app.home.set_news(have ? app.news : std::nullopt, app.cfg.news.on && !have && app.news_busy);
	app.dirty = true;
}

void news_tick (double now) {
	if (!words_seen() || !app.cfg.news.on || app.news_busy || now < app.news_next) return;
	std::string key = news_key();
	if (news_fresh(app.news, key, wall_ms())) { app.news_next = now + NEWS_FRESH_MS; return; }
	app.news_busy = true;
	bool have = app.news && app.news->key == key;
	app.home.set_news(have ? app.news : std::nullopt, !have);
	auto urls = news_sources();
	run_background([urls, key] {
		std::string why;
		auto d = fetch_news(urls, key, &why);
		post_main([d, why, key] {
			app.news_busy = false;
			double now = now_ms();
			// the language, the country or the feeds changed meanwhile: these are not the ones asked for any more
			if (key != news_key()) { app.news_next = now; app.news_fails = 0; show_news(); return; }
			if (!d) {
				logf("news: %s", why.c_str());
				app.news_next = now + RETRY_MS[std::min(app.news_fails, 5)];
				app.news_fails++;
			} else {
				app.news_fails = 0;
				app.news = d;
				app.news_next = now + NEWS_FRESH_MS;
				write_file(join_path(DATA_DIR, "news.json"), news_json(*d));
				logf("news: %zu headlines", d->items.size());
			}
			show_news();
		});
	});
}

// ms until the next local midnight (the quote of the day changes then)
double until_midnight () {
	std::time_t t = std::time(nullptr);
	std::tm lt;
	localtime_r(&t, &lt);
	return ((23 - lt.tm_hour) * 3600 + (59 - lt.tm_min) * 60 + (60 - lt.tm_sec)) * 1000.0 + 2000;
}

void quote_tick (double now) {
	if (!words_seen() || !app.cfg.quote.on || app.quote_busy || now < app.quote_next) return;
	long long wall = (long long)wall_ms();
	if (app.quote && app.quote->lang == app.lang && app.quote->day == day_key(wall)) { app.quote_next = now + until_midnight(); return; }
	app.quote_busy = true;
	bool shown = app.quote && app.quote->lang == app.lang;      // yesterday's stays until today's is in
	app.home.set_quote(shown ? app.quote : std::nullopt, !shown);
	std::string lang = app.lang;
	run_background([lang, wall] {
		std::string why;
		auto q = fetch_quote(lang, wall, join_path(DATA_DIR, "quote-authors.json"), &why);
		post_main([q, why, lang] {
			app.quote_busy = false;
			double now = now_ms();
			if (lang != app.lang) { app.quote_next = now; return; }        // the language changed meanwhile: the new one's is asked for
			if (!q) {
				logf("quote: %s", why.c_str());
				app.quote_next = now + RETRY_MS[std::min(app.quote_fails, 5)];
				app.quote_fails++;
			} else {
				app.quote_fails = 0;
				app.quote = q;
				app.quote_next = now + until_midnight();
				write_file(join_path(DATA_DIR, "quote.json"), quote_json(*q));
				logf("quote: %s (%s)", q->author.c_str(), q->kind.c_str());
			}
			bool shown = app.quote && app.quote->lang == app.lang;
			app.home.set_quote(shown ? app.quote : std::nullopt, false);
			app.dirty = true;
		});
	});
}

void load_news_and_quote () {
	std::string raw;
	if (read_file(join_path(DATA_DIR, "news.json"), raw)) app.news = news_from_json(raw);
	if (read_file(join_path(DATA_DIR, "quote.json"), raw)) app.quote = quote_from_json(raw);
	app.home.set_news(app.news && app.news->key == news_key() ? app.news : std::nullopt, false);
	app.home.set_quote(app.quote && app.quote->lang == app.lang ? app.quote : std::nullopt, false);
}

void load_weather () {
	std::string raw;
	if (read_file(join_path(DATA_DIR, "weather-host"), raw, 16)) { set_weather_host(atoi(raw.c_str())); app.weather_host_saved = weather_host(); }
	if (!app.cfg.weather.city || !read_file(join_path(DATA_DIR, "weather.json"), raw)) return;
	app.weather = usable_weather(weather_from_json(raw), app.cfg.weather.city->lat, app.cfg.weather.city->lon, wall_ms());
	app.home.set_weather(app.weather);
}

// The TV's time zone for this process (localtime and mktime), from the TV's own setting: a native app may start with another
// zone than the one the TV shows. Logged both ways, so the log tells whether it was needed.
void apply_tv_zone () {
	std::time_t t = std::time(nullptr);
	std::tm before;
	localtime_r(&t, &before);
	std::string r = luna_call_sync("luna://com.webos.service.systemservice/time/getSystemTime", "{}", 4000);
	logf("system time: %s", r.substr(0, 300).c_str());
	json j = json::parse(r, nullptr, false);
	std::string zone = j.is_object() ? j.value("timezone", std::string()) : "";
	if (!zone.empty() && file_exists(join_path("/usr/share/zoneinfo", zone))) {
		setenv("TZ", (":" + zone).c_str(), 1);
		tzset();
	} else if (j.is_object() && j["offset"].is_object() && j["offset"]["value"].is_number()) {
		// minutes east of UTC; a POSIX zone counts west
		int m = j["offset"]["value"].get<int>();
		char posix[32];
		snprintf(posix, sizeof posix, "UTC%c%d:%02d", m > 0 ? '-' : '+', std::abs(m) / 60, std::abs(m) % 60);
		setenv("TZ", posix, 1);
		tzset();
	}
	std::tm after;
	localtime_r(&t, &after);
	logf("time zone: %s, local time %02d:%02d before, %02d:%02d after", zone.c_str(), before.tm_hour, before.tm_min, after.tm_hour, after.tm_min);
}

// ---------- Settings (app.tsx: the tabs, changeOption, onToggle, onReorder and the pickers' choices) ----------

/** When the sleep timer switches the TV off, as the clock shows it; empty: it is off (or its time has passed). */
std::string sleep_end_text () {
	if (app.sleep_end <= wall_ms()) return "";
	// (the nearest minute: the seconds between setting it and reading it back must not make it a minute early)
	std::time_t t = (std::time_t)((app.sleep_end + 30000) / 1000);
	std::tm lt;
	localtime_r(&t, &lt);
	TimeParts p = time_parts(lt, app.h24);
	return p.period.empty() ? p.time : p.time + " " + p.period;
}

SystemInfo system_info () {
	SystemInfo info;
	info.version = app.version;
	info.tv_tag = app.tv_tag;
	info.update = app.update;
	info.root = (int)app.root;
	info.root_detail = app.root_detail;
	info.home_mode = way_on(app.home_mode);
	info.sleep_at = sleep_end_text();
	info.no_sleep_timer = app.no_sleep_timer;
	info.tv_idle_hours = app.tv_idle ? app.tv_idle->now : -1;
	// a photo of the collection goes by its title, not its file name (m246aac5f.jpg)
	if (app.cfg.wallpaper.mode == "image")
		if (const CollectionPhoto *p = app.collection.photo(app.collection.id_of(app.cfg.wallpaper.path))) info.picture_title = p->title;
	return info;
}

std::string running_app_title (const std::string &id);

void refresh_settings () {
	if (app.screen == App::Screen::home) return;
	SystemInfo info = system_info();
	std::vector<SettingsTab> tabs(6);
	tabs[0].id = "apps"; tabs[0].icon = "apps"; tabs[0].label = tr("Apps", "Приложения"); tabs[0].arrange = tr("Arrange", "Порядок"); tabs[0].refresh = true;
	for (auto &a : listed_apps()) tabs[0].items.push_back(app_tile(a));
	for (auto &t : own_tiles()) tabs[0].items.push_back(t);
	// in the order of the row, where LG Home and the TV's settings may stand among the apps
	for (auto &t : ordered_tiles())
		if (std::any_of(tabs[0].items.begin(), tabs[0].items.end(), [&] (const TileModel &i) { return i.key == t.key; })) tabs[0].shown.push_back(t);
	tabs[1].id = "sources"; tabs[1].icon = "inputs"; tabs[1].label = tr("Inputs", "Входы"); tabs[1].arrange = tr("Arrange", "Порядок");
	for (auto &in : app.inputs) tabs[1].items.push_back(input_tile(in));
	for (auto &in : shown_inputs()) tabs[1].shown.push_back(input_tile(in));
	const char *ids[] = {"look", "widgets", "wallpaper", "home"};
	std::string labels[] = {tr("Appearance", "Оформление"), tr("Widgets", "Виджеты"), tr("Wallpaper", "Обои"), tr("Home screen", "Главный экран")};
	for (int i = 0; i < 4; i++) {
		SettingsTab &t = tabs[2 + i];
		t.id = ids[i]; t.icon = ids[i]; t.label = labels[i];
		t.has_options = true;
		t.options = options_for(ids[i], app.cfg, info);
	}
	app.settings.set_tabs(tabs);
	app.settings.set_theme(app.cfg.theme);
	app.picker.set_theme(app.cfg.theme);
	app.gallery.set_theme(app.cfg.theme);
	app.home_method.set_theme(app.cfg.theme);
	app.phone_screen.set_theme(app.cfg.theme);
	app.dirty = true;
}

// ---------- new versions (data/update.h) ----------

/** Bytes as megabytes with one decimal (1.9). */
std::string fmt_mb (long bytes) {
	char b[32];
	snprintf(b, sizeof b, "%.1f", bytes / 1048576.0);
	std::string out = b;
	// a decimal comma where the language writes one
	bool point = false;
	for (const char *l : {"en", "zh", "ja", "ko"}) if (app.lang == l) point = true;
	if (!point) std::replace(out.begin(), out.end(), '.', ',');
	return out;
}

using Step = UpdateState::Step;
// the version a download is for, read by the download's worker: another one there stops it
std::mutex update_lock;
std::string update_wanted;

void save_banners () {
	write_file(join_path(DATA_DIR, "banners"), "version=" + app.banner_version + "\nrestart=" + (app.banner_restart ? "1" : "0") + "\n");
}

void load_banners () {
	std::string raw;
	if (!read_file(join_path(DATA_DIR, "banners"), raw, 256)) return;
	size_t at = 0;
	while (at < raw.size()) {
		size_t end = raw.find('\n', at);
		std::string line = raw.substr(at, end == std::string::npos ? std::string::npos : end - at);
		at = end == std::string::npos ? raw.size() : end + 1;
		if (line.rfind("version=", 0) == 0) app.banner_version = line.substr(8);
		else if (line == "restart=1") app.banner_restart = true;
	}
}

/** The banners for a restart and a new version, once for what they say: shown when the launcher is in front (on any of its
 *  screens: a restart is needed just after the way of opening is switched in Settings) and no question is open over it. Both at
 *  once: the restart stands on top. */
void offer_banner () {
	if (!app.front || app.menu.open()) return;
	const UpdateState &u = app.update;
	if (app.cfg.checkUpdates && (u.step == Step::available || u.step == Step::ready) && !u.info.version.empty() && u.info.version != app.banner_version) {
		app.banner_version = u.info.version;
		save_banners();
		logf("banner: version %s", u.info.version.c_str());
		notify(NoticeKind::update, fmt(tr("Version {0} of the launcher is out", "Вышла версия лаунчера {0}"), u.info.version),
			app.root == Root::no ? tr("Update it in the Homebrew Channel", "Обновите в Homebrew Channel")
				: tr("Update it in the launcher settings", "Обновите через настройки лаунчера"));
	}
	if (app.home_mode && app.home_mode->restart && !app.banner_restart) {
		app.banner_restart = true;
		save_banners();
		logf("banner: restart");
		notify(NoticeKind::restart, tr("Restart the TV", "Перезагрузите ТВ"), tr("To apply the start-up settings", "Чтобы применить настройки запуска"));
	}
}

/** The update shown everywhere: its row in Settings, the notice on the home screen and its tile in the row. */
void show_update (bool percent_only = false) {
	const UpdateState &u = app.update;
	if (u.step != Step::downloading) { std::lock_guard<std::mutex> l(update_lock); update_wanted.clear(); }
	std::string notice, note;
	if (app.cfg.checkUpdates) {
		if (u.step == Step::available || u.step == Step::failed) {
			notice = fmt(tr("Version {0} of the launcher is out", "Вышла версия лаунчера {0}"), u.info.version);
			note = app.root == Root::no ? tr("· update it in the Homebrew Channel", "· обновите в Homebrew Channel")
				: tr("· update it in the launcher settings", "· обновите через настройки лаунчера");
		}
		else if (u.step == Step::downloading) notice = fmt(tr("Downloading version {0}… {1}%", "Скачиваю версию {0}… {1}%"), {u.info.version, std::to_string((int)(u.progress * 100))});
		else if (u.step == Step::ready) notice = fmt(tr("Version {0} is ready to install", "Версия {0} готова к установке"), u.info.version);
	}
	app.home.set_notice(notice, note);
	if (percent_only) refresh_settings();       // the row's tiles are the same
	else rebuild_items();
	app.dirty = true;
}

// What to do once a look is back: nothing more (the daily look, or Check by hand), or what the user asked for on the row or the
// tile (download, or install), which is done for the latest version the look found: a newer one than the one downloaded wins.
enum class AfterCheck { nothing, go_on };
void start_download ();
void ask_install ();

/** Looks in the repository for a later version (in the background). The latest one always wins: a downloaded or downloading
 *  older one is dropped for it, and downloaded files of any other version are deleted. */
void check_update (AfterCheck after = AfterCheck::nothing) {
	if (app.update.checking) return;
	app.update_busy = true;
	app.update.checking = true;
	app.update_next = -1;
	show_update();
	std::string current = app.version;
	run_background([current, after] {
		// a test repository instead of GitHub's, when the data folder names one (update-feed: its address, https or file://)
		std::string feed = UPDATE_FEED, test;
		if (read_file(join_path(DATA_DIR, "update-feed"), test)) {
			while (!test.empty() && isspace((unsigned char)test.back())) test.pop_back();
			if (!test.empty()) { feed = test; logf("update check: the test repository %s", feed.c_str()); }
		}
		HttpResult r = feed.rfind("file://", 0) == 0 ? HttpResult() : http_get(feed, 20, 1 << 20);
		if (feed.rfind("file://", 0) == 0) { r.ok = read_file(feed.substr(7), r.body); if (!r.ok) r.error = "cannot read " + feed; }
		auto u = r.ok ? parse_update_feed(r.body, APP_ID, feed != UPDATE_FEED) : std::nullopt;
		bool newer = u && version_newer(u->version, current);
		// what is new in it, from the file beside the feed (none read: the question says only the version)
		if (newer) {
			std::string url = whats_new_url(feed);
			if (url.rfind("file://", 0) == 0) read_file(url.substr(7), u->news);
			else if (!url.empty()) { HttpResult n = http_get(url, 15, 1 << 16); if (n.ok) u->news = n.body; }
		}
		// downloads of any other version than the latest are of no use (an older one, or one the TV has now); unknown while offline
		if (r.ok)
			for (auto &e : list_dir(DATA_DIR))
				if (e.name.rfind("update-", 0) == 0 && e.name.find(".ipk") != std::string::npos && (!newer || e.name.rfind(update_file("", u->version).substr(1), 0) != 0)) unlink(join_path(DATA_DIR, e.name).c_str());   // the latest's .part too, if it is being downloaded
		// downloaded before (and the install put off): ready at once, if it is whole
		bool have = newer && sha256_file(update_file(DATA_DIR, u->version)) == u->sha256;
		post_main([r, u, current, newer, have, after] {
			app.update_busy = false;
			app.update.checking = false;
			// the next look a day later, whatever this one found (offline: the next day will do)
			if (app.cfg.checkUpdates) app.update_next = now_ms() + UPDATE_EVERY_MS;
			app.update.unreachable = !r.ok;
			if (!r.ok) {
				logf("update check: %s", r.error.c_str());
				// what was found before stays; asked to go on with it, it does
				if (after == AfterCheck::go_on && app.update.step == Step::ready) ask_install();
				else if (after == AfterCheck::go_on && (app.update.step == Step::available || app.update.step == Step::failed)) start_download();
				show_update();
				return;
			}
			if (!newer) {
				logf("update check: %s is the latest", current.c_str());
				app.update = {};
				app.update.latest = true;
				show_update();
				return;
			}
			bool same = app.update.info.version == u->version;
			if (!same || (app.update.step != Step::downloading && app.update.step != Step::ready)) {
				// a newer one than the one being downloaded or downloaded: it takes its place (the old download stops by itself)
				if (!same && app.update.step != Step::none) logf("update check: %s replaces %s", u->version.c_str(), app.update.info.version.c_str());
				else logf("update check: version %s is out%s", u->version.c_str(), have ? " (downloaded already)" : "");
				app.update = {};
				app.update.info = *u;
				app.update.step = have ? Step::ready : Step::available;
			}
			if (after == AfterCheck::go_on) {
				if (app.update.step == Step::ready) ask_install();
				else if (app.update.step == Step::available) start_download();
			}
			show_update();
		});
	});
}

void install_update ();
bool updated_on_disk ();
void start_again_updated ();

// For testing with no remote ({"open":"update:install"}): the question answered with Install by itself
bool test_install = false;

// Update was chosen in the question of what is new: the download, when it is done, installs without asking again
bool update_agreed = false;

void ask_install () {
	if (test_install || update_agreed) { update_agreed = false; install_update(); return; }
	app.menu.open_question(fmt(tr("Install version {0}?", "Установить версию {0}?"), app.update.info.version),
		tr("The launcher closes for a moment, the new version is installed and starts by itself. Your settings stay.",
			"Лаунчер ненадолго закроется, новая версия установится и запустится сама. Настройки сохранятся."),
		tr("Install", "Установить"), [] { install_update(); }, now_ms());
	app.dirty = true;
}

void start_download () {
	if (app.update.step == Step::downloading || app.update.info.url.empty()) return;
	UpdateInfo info = app.update.info;
	{ std::lock_guard<std::mutex> l(update_lock); update_wanted = info.version; }
	app.update.step = Step::downloading;
	app.update.progress = 0;
	app.update.why.clear();
	show_update();
	logf("update: downloading %s", info.version.c_str());
	run_background([info] {
		std::string file = update_file(DATA_DIR, info.version);
		HttpResult r = http_download(info.url, file, [info] (long done, long total) {
			if (total <= 0) total = info.size;
			double p = total > 0 ? std::min(1.0, (double)done / total) : 0;
			post_main([p, info] {
				if (app.update.step == Step::downloading && app.update.info.version == info.version && (int)(p * 100) != (int)(app.update.progress * 100)) { app.update.progress = p; show_update(true); }
			});
			// a newer version found meanwhile: this one is not wanted any more
			std::lock_guard<std::mutex> l(update_lock);
			return update_wanted == info.version;
		});
		if (!r.ok && r.error == "stopped") { unlink(file.c_str()); logf("update: download of %s stopped for a newer one", info.version.c_str()); return; }
		std::string why = r.ok ? "" : r.error;
		if (r.ok && sha256_file(file) != info.sha256) { why = tr("the file came damaged", "файл пришёл повреждённым"); unlink(file.c_str()); }
		post_main([why, info] {
			if (app.update.info.version != info.version) return;
			if (!why.empty()) {
				logf("update: download failed: %s", why.c_str());
				update_agreed = false;
				app.update.step = Step::failed;
				app.update.why = why;
				show_update();
				notify(NoticeKind::error, fmt(tr("Could not download the update: {0}", "Не удалось скачать обновление: {0}"), why));
				return;
			}
			logf("update: %s downloaded", info.version.c_str());
			app.update.step = Step::ready;
			show_update();
			ask_install();
		});
	});
}

/** Installs the downloaded version as the Homebrew Channel does (the TV's installer, through the root shell). The installer closes
 *  the launcher, so the rest runs on the TV by itself: it waits for the new version's appinfo.json and opens the launcher again. */
void install_update () {
	std::string version = app.update.info.version, file = update_file(DATA_DIR, version);
	if (!file_exists(file)) { app.update.step = Step::available; show_update(); return; }
	app.menu.open_working(tr("Installing the update…", "Устанавливаю обновление…"), tr("In a few seconds the launcher closes and starts again as the new version.",
		"Через несколько секунд лаунчер закроется и запустится уже новой версией."), now_ms());
	app.dirty = true;
	logf("update: installing %s", version.c_str());
	std::string result = "/tmp/" + std::string(APP_ID) + "-update", appinfo = join_path(package_dir(), "appinfo.json");
	std::string script = install_script(file, version, appinfo, result, RUN_ID);
	run_background([script, result] {
		bool ok = false;
		hbc_exec("rm -f " + result + " " + result + ".log; ( setsid nohup sh -c " + shell_quote(script) + " </dev/zero >/dev/null 2>&1 & ); echo started", 8000, &ok);
		// still here after a while: it did not take
		std::string said;
		for (int i = 0, r = -1; ok && r < 0 && i < 130; i++) {
			std::this_thread::sleep_for(std::chrono::seconds(2));
			r = install_result(hbc_exec("cat " + result + " 2>/dev/null; true", 4000), said);
			// the installer closes the launcher, but not where it runs as the TV's Home (the Swap): there it starts again by itself
			if (r == 1) { post_main([] { if (updated_on_disk()) start_again_updated(); }); return; }
		}
		std::string why = ok && said.empty() ? tr("no answer from the TV's installer", "установщик ТВ не ответил") : tr("the TV's installer refused it", "установщик ТВ отказал") + (said.empty() ? "" : ": " + said);
		post_main([why] {
			logf("update: install failed: %s", why.c_str());
			app.menu.close();
			notify(NoticeKind::error, fmt(tr("Could not install the update: {0}", "Не удалось установить обновление: {0}"), why));
			show_update();
		});
	});
}

/** The update row, or the update tile: look by hand; download; or install what was downloaded (at once: asked to install, it
 *  installs). Before a download the repository is looked at once more, so it is always the latest version that is downloaded. */
void update_pressed () {
	if (app.update.checking || app.update.step == Step::downloading) return;
	if (app.root == Root::no && app.update.step != Step::none) return;      // installed only with root (the row says so)
	if (app.update.step == Step::none) { check_update(); return; }
	// first what the new version brings: Update downloads (if need be) and installs
	const UpdateInfo &u = app.update.info;
	std::string text = fmt(tr("You have {0}", "У вас {0}"), app.version);
	if (u.size > 0) text += " · " + fmt(tr("{0} MB", "{0} МБ"), fmt_mb(u.size));
	text += ". " + tr("The launcher closes for a moment and starts as the new version; your settings stay.",
		"Лаунчер ненадолго закроется и запустится новой версией, настройки сохранятся.");
	app.menu.open_question(fmt(tr("Version {0}", "Версия {0}"), u.version), text, tr("Update", "Обновить"), [] {
		app.menu.close();
		if (app.update.step == Step::ready) { install_update(); return; }
		update_agreed = true;
		check_update(AfterCheck::go_on);
	}, now_ms());
	app.menu.set_points(whats_new(u.news, app.version, u.version, app.lang), tr("What is new", "Что нового"));
	app.dirty = true;
}

/** The settings written to disk. A write that fails (the TV's storage is full) is tried again after the files the launcher can
 *  make again are removed; the file on disk is replaced only by a complete new one (write_file), so a failure leaves the settings
 *  saved before, never half a file. When it still fails, the screen says so: the change lasts until the launcher is loaded anew. */
void save_config (const UserConfig &cfg) {
	std::string file = join_path(DATA_DIR, "config.json"), text = config_json(cfg);
	if (write_file(file, text)) return;
	long long before = free_bytes(DATA_DIR);
	bool keep_update = app.update.step == UpdateState::Step::downloading || app.update.step == UpdateState::Step::ready;
	long long freed = clear_rebuildable(DATA_DIR, keep_update);
	logf("config: could not save (%lld bytes free); %lld bytes of saved copies removed", before, freed);
	if (write_file(file, text)) {
		notify(NoticeKind::error, tr("The TV's storage is full. The launcher removed its saved copies to keep your settings.", "Память ТВ заполнена. Лаунчер удалил свои сохранённые копии, чтобы записать настройки."));
		return;
	}
	logf("config: still could not save (%lld bytes free)", free_bytes(DATA_DIR));
	notify(NoticeKind::error, before >= 0 && before < 65536
		? tr("The TV's storage is full: the setting was not saved. Free some space on the TV.", "Память ТВ заполнена: настройка не сохранена. Освободите место на ТВ.")
		: tr("The setting could not be saved", "Не удалось сохранить настройку"));
}

// ---------- the Magic Remote's pointer (Settings → Home screen → Magic Remote pointer) ----------

/** Off: asks the TV to put the pointer away. It wakes it again whenever the remote moves, so this is asked again then. Not every SDL
 *  finds the TV's request for it (ours does not on webOS 10.3.2): the empty picture of apply_pointer hides it there. */
void hide_pointer () {
	static bool told = false;
	if (!SDL_webOSCursorVisibility(SDL_FALSE) && !told) { told = true; logf("pointer: SDL could not ask the TV to hide it"); }
}

void apply_pointer () {
	logf("pointer: %s", app.cfg.pointer ? "on" : "off");
	// off, its picture over this window is an empty one too, so it does not flash when the TV wakes it
	SDL_ShowCursor(app.cfg.pointer ? SDL_ENABLE : SDL_DISABLE);
	if (!app.cfg.pointer) { app.home.pointer_left(); hide_pointer(); }
}

/** With the pointer off: its waking and moving do nothing (true: used up), and its button, which is how the remote's OK comes while
 *  the TV thinks the pointer is up, becomes the OK key. */
bool pointer_off_event (SDL_Event &ev, double now) {
	if (app.cfg.pointer) return false;
	static double asked = -1e9;
	if (ev.type == SDL_KEYDOWN || ev.type == SDL_KEYUP) {
		if (ev.key.keysym.scancode == SDL_SCANCODE_WEBOS_CURSOR_SHOW && ev.type == SDL_KEYDOWN) { hide_pointer(); asked = now; }
		return ev.key.keysym.scancode == SDL_SCANCODE_WEBOS_CURSOR_SHOW || ev.key.keysym.scancode == SDL_SCANCODE_WEBOS_CURSOR_HIDE;
	}
	if (ev.type == SDL_MOUSEMOTION) {
		if (now - asked >= 500) { hide_pointer(); asked = now; }
		return true;
	}
	if (ev.type != SDL_MOUSEBUTTONDOWN && ev.type != SDL_MOUSEBUTTONUP) return false;
	if (ev.button.button != SDL_BUTTON_LEFT) return true;
	bool down = ev.type == SDL_MOUSEBUTTONDOWN;
	SDL_Event ok;
	SDL_zero(ok);
	ok.type = down ? SDL_KEYDOWN : SDL_KEYUP;
	ok.key.state = down ? SDL_PRESSED : SDL_RELEASED;
	ok.key.keysym.scancode = SDL_SCANCODE_RETURN;
	ok.key.keysym.sym = SDLK_RETURN;
	ev = ok;
	return false;
}

/** New settings: kept on disk and put to use (the screens, the wallpaper, the language, and the widgets read again when what they
 *  show changed). */
void update_config (const UserConfig &next) {
	UserConfig old = app.cfg;
	app.cfg = next;
	save_config(next);
	if (old.links != next.links) app.apps = with_links(app.apps, next.links);
	if (app.screen == App::Screen::phone) app.wallpaper.keep_shown();
	app.home.set_config(next);
	if (auto placed = app.home.place_new_cards(old)) {
		app.cfg = *placed;
		save_config(app.cfg);
		app.home.set_config(app.cfg);
	}
	if (old.pointer != next.pointer) apply_pointer();
	if (old.navSound != next.navSound) { if (next.navSound) sound::tick(); else sound::release(); }      // switched on: heard at once
	const auto &a = old.wallpaper, &b = next.wallpaper;
	if (a.mode != b.mode || a.path != b.path || a.paths != b.paths || a.intervalSec != b.intervalSec || a.shuffle != b.shuffle || old.theme != next.theme || old.frost != next.frost || old.glass != next.glass)
	{
		if (a.mode != b.mode || a.path != b.path || a.paths != b.paths) app.wallpaper_chosen = true;
		app.wallpaper.configure(next.wallpaper, next.theme, next.glass ? next.frost : Wallpaper::NO_GLASS);
	}
	// (on the phone's page too, what is no longer chosen is deleted only as it closes: a slip of the finger would download it all again)
	if (a.mode != b.mode || a.path != b.path || a.paths != b.paths) sync_collection(app.screen != App::Screen::gallery && app.screen != App::Screen::phone);
	apply_dim();
	if (old.language != next.language || old.clockFormat != next.clockFormat) apply_lang();
	if (old.wipeOnUninstall != next.wipeOnUninstall) {
		bool wipe = next.wipeOnUninstall;
		run_background([wipe] { std::string g = hbc_exec(guard_sync_command(APP_ID, wipe), 15000); logf("guard sync: %s", g.c_str()); });
	}
	if (old.checkUpdates != next.checkUpdates) {
		app.update_next = next.checkUpdates ? now_ms() : -1;
		if (!next.checkUpdates && app.update.step != UpdateState::Step::downloading) app.update = {};
		show_update();
	}
	double now = now_ms();
	bool city_changed = old.weather.city.has_value() != next.weather.city.has_value() ||
		(next.weather.city && (old.weather.city->lat != next.weather.city->lat || old.weather.city->lon != next.weather.city->lon));
	if (city_changed) {
		app.weather = next.weather.city ? usable_weather(app.weather, next.weather.city->lat, next.weather.city->lon, wall_ms()) : std::nullopt;
		app.home.set_weather(app.weather);
	}
	if (city_changed || (next.weather.on && !old.weather.on)) { app.weather_next = now; app.weather_fails = 0; }
	if (old.calendar.sources != next.calendar.sources || (next.calendar.on && !old.calendar.on)) {
		app.calendar = usable_calendar(app.calendar, calendar_key(), wall_ms());
		app.home.set_calendar(app.calendar, next.calendar.on && !app.calendar);
		app.cal_next = now;
		app.cal_fails = 0;
	}
	// the news key follows the sources and the language
	bool have = app.news && app.news->key == news_key();
	app.home.set_news(have ? app.news : std::nullopt, next.news.on && !have);
	if (!have || (next.news.on && !old.news.on)) { app.news_next = now; app.news_fails = 0; }
	if (next.quote.on && (!old.quote.on || old.language != next.language)) { app.quote_next = now; app.quote_fails = 0; }
	rebuild_items();
	app.dirty = true;
}

void open_picker (Picker::Kind kind) {
	std::vector<std::string> list = kind == Picker::Kind::calendars ? app.cfg.calendar.sources : kind == Picker::Kind::feeds ? app.cfg.news.feeds : std::vector<std::string>();
	// the country set on the TV; the region of its language when it did not say
	app.picker.set_tv_country(!app.tv_country.empty() ? app.tv_country : region_of(app.tv_tag));
	app.picker.set_tv_lang(app.tv_lang);
	app.picker.open(kind, kind == Picker::Kind::language ? app.cfg.language : country_of(app.cfg.news.country, app.tv_tag, app.lang), list, app.cfg.useHomebrew, now_ms());
	app.screen = App::Screen::picker;
	app.dirty = true;
}

/** The notice with a red dot on the home screen while the TV needs a full restart to read the start-up rules there are now: the
 *  Home app way switched on (or off) since the TV's last full start, which is when its boot manager reads them. */
void show_restart () {
	const auto &m = app.home_mode;
	std::string alert;
	if (m && m->restart) alert = tr("Restart the TV to apply all start-up settings", "Перезагрузите ТВ, чтобы применить настройки запуска");
	app.home.set_alert(alert);
	// restarted (or switched back): the next time a restart is needed, the banner comes again
	if (m && !m->restart && app.banner_restart) { app.banner_restart = false; save_banners(); }
	app.dirty = true;
}

/** What was read of it, kept; with the name of the launcher chosen in Home Chooser. */
void take_mode (std::optional<HomeModeInfo> info) {
	if (info && !info->chooser.empty()) info->chooser_title = info->chooser_us ? "Simple LG launcher" : running_app_title(info->chooser);
	app.home_mode = info;
	if (!info) return;
	app.default_home = info->mode == "default";
	app.helper_on = info->mode == "helper";
	app.helper_known = true;
}

/** How the launcher opens on Home, read from the TV (the Settings row and the screen of the ways show it). */
void read_mode () {
	run_background([] {
		bool root = false;
		std::string why;
		auto info = read_home_mode(APP_ID, &root, &why);
		post_main([info, root, why] {
			if (app.root != (root ? Root::yes : Root::no)) logf("root: %s%s%s", root ? "yes" : "no", why.empty() ? "" : ": ", why.c_str());
			app.root = root ? Root::yes : Root::no;
			app.root_detail = why;
			take_mode(info);
			app.home_method.set_info(app.home_mode, false);
			refresh_settings();
			show_restart();
			// one of the launcher's ways on beside Home Chooser with another launcher chosen: said once, as Settings opens
			if (info && !info->chooser_us && way_beside(info->mode, info) && !app.told_chooser && app.screen != App::Screen::home_method) {
				app.told_chooser = true;
				notify(NoticeKind::info, tr("Two ways of opening on Home are on", "Включены два способа открытия по Home"),
					fmt(tr("Home Chooser + “{0}”. Settings → Home screen → How the launcher opens", "Home Chooser + «{0}». Настройки → Главный экран → Как открывается лаунчер"), mode_text(info->mode).name));
			}
		});
	});
}

/** Home Chooser may be switched on, off or uninstalled while the ways are on the screen (here, on the phone's page, or in the row of
 *  Settings that names it), and the TV tells nobody: its choice is asked for every 2 s then (one file read, no call to the TV's
 *  services), and everything is read again when it is another. */
bool mode_watched () {
	if (!app.front || !app.mode_busy.empty() || !app.home_mode || app.root != Root::yes) return false;
	return app.screen == App::Screen::home_method || app.screen == App::Screen::phone || (app.screen == App::Screen::settings && !app.home_mode->chooser.empty());
}
const double MODE_WATCH_MS = 2000;
void watch_mode (double now) {
	if (app.mode_asking || now < app.mode_watch) return;
	app.mode_asking = true;
	run_background([] {
		bool ok = false;
		std::string id = hbc_exec(chooser_command(APP_ID), 5000, &ok);
		while (!id.empty() && isspace((unsigned char)id.back())) id.pop_back();
		post_main([ok, id] {
			app.mode_asking = false;
			app.mode_watch = now_ms() + MODE_WATCH_MS;
			if (!ok || !app.mode_busy.empty() || !app.home_mode || id == app.home_mode->chooser) return;
			logf("Home Chooser: %s now", id.empty() ? "decides nothing" : id.c_str());
			read_mode();
		});
	});
}

void open_phone ();
void close_phone ();
void reset_launcher ();
void restart_tv ();
void open_sleep_timer ();
void refresh_sleep ();
void open_idle_off ();
void open_tv_idle ();
void sync_idle_apps ();
void refresh_idle ();
/** Does the TV keep the Home app way's start-up rules in memory (it read them at its last full start)? */
bool rules_in_memory () { return file_exists(rules_mark_file(APP_ID)); }
void uninstall_launcher ();

void change_option (const std::string &id, Press press) {
	const Pref *pref = find_pref(id);
	if (!pref) return;
	double now = now_ms();
	if (id == "weatherOn" && !app.cfg.weather.city) { notify(NoticeKind::info, tr("Choose a city first", "Сначала выберите город")); open_picker(Picker::Kind::city); return; }
	if (id == "calendarOn" && app.cfg.calendar.sources.empty()) { notify(NoticeKind::info, tr("Add a calendar first", "Сначала подключите календарь")); open_picker(Picker::Kind::calendars); return; }
	if (id == "newsOn" && !app.cfg.news.google && app.cfg.news.feeds.empty()) { notify(NoticeKind::info, tr("Turn on Google News or add a feed first", "Сначала включите Google Новости или добавьте ленту")); open_picker(Picker::Kind::feeds); return; }
	if (pref->kind == "info") return;
	if (pref->kind == "action") {
		if (id == "weatherCity") open_picker(Picker::Kind::city);
		else if (id == "calendarUrl") open_picker(Picker::Kind::calendars);
		else if (id == "newsFeeds") open_picker(Picker::Kind::feeds);
		else if (id == "newsCountry") open_picker(Picker::Kind::country);
		else if (id == "language") open_picker(Picker::Kind::language);
		else if (id == "phone") open_phone();
		else if (id == "restartTv") {
			app.menu.open_question(tr("Restart the TV?", "Перезагрузить ТВ?"), tr("The TV switches off and starts again, which takes about a minute.", "Телевизор выключится и запустится снова, это займёт около минуты."),
				tr("Restart", "Перезагрузить"), [] { restart_tv(); }, now);
			app.dirty = true;
		}

		else if (id == "sleepTimer") open_sleep_timer();
		else if (id == "idleOff") open_idle_off();
		else if (id == "tvIdleOff") open_tv_idle();
		else if (id == "update") update_pressed();
		else if (id == "arrange") {
			// out of Settings onto the home screen, in the edit mode of the widgets
			if (app.settings.on_close) app.settings.on_close();
			app.home.start_arrange(now);
			app.dirty = true;
		}
		else if (id == "autoLayout") {
			UserConfig next = app.cfg;
			next.layout.custom = false;
			update_config(next);
			notify(NoticeKind::done, tr("The widgets are arranged automatically", "Виджеты расставлены автоматически"));
		}
		else if (id == "resetLook") { update_config(reset_look(app.cfg)); notify(NoticeKind::done, tr("Look and clock reset", "Вид и часы сброшены")); }
		else if (id == "wallpaper") {
			std::vector<std::string> chosen = app.cfg.wallpaper.mode == "pictures" ? app.cfg.wallpaper.paths : app.cfg.wallpaper.mode == "image" ? std::vector<std::string>{app.cfg.wallpaper.path} : std::vector<std::string>();
			app.gallery.open(chosen, now);
			app.screen = App::Screen::gallery;
			app.dirty = true;
		}
		else if (id == "resetLauncher") {
			app.menu.open_question(tr("Reset the launcher?", "Сбросить лаунчер?"), app.root == Root::yes
				? (rules_in_memory()
					? tr("Its settings, the calendar links, the wallpapers folder and the downloaded photos are deleted, and the way of opening is switched off. Then the TV restarts, to forget the launcher's start-up rules.",
						"Удалятся его настройки, ссылки календарей, папка обоев и скачанные фото, способ открытия выключится. Потом ТВ перезагрузится, чтобы забыть правила запуска лаунчера.")
					: tr("Its settings, the calendar links, the wallpapers folder and the downloaded photos are deleted, and the way of opening is switched off. The launcher then starts again as if just installed.",
						"Удалятся его настройки, ссылки календарей, папка обоев и скачанные фото, способ открытия выключится. Потом лаунчер запустится как после установки."))
				: tr("Its settings and the downloaded photos are deleted, and it closes. Open it again from its tile.",
					"Удалятся его настройки и скачанные фото, и он закроется. Откройте его снова с его плитки."),
				tr("Reset", "Сбросить"), [] { reset_launcher(); }, now, true);
			app.dirty = true;
		}
		else if (id == "uninstallLauncher") {
			app.menu.open_question(tr("Uninstall the launcher?", "Удалить лаунчер?"), rules_in_memory()
				? tr("The way of opening is switched off, the launcher is uninstalled, and everything it put on the TV is deleted, with its settings, the calendar links and the wallpapers folder. Then the TV restarts, to forget the launcher's start-up rules.",
					"Способ открытия выключится, лаунчер удалится, а с ним всё, что он поставил на ТВ, вместе с настройками, ссылками календарей и папкой обоев. Потом ТВ перезагрузится, чтобы забыть правила запуска лаунчера.")
				: tr("The way of opening is switched off, the launcher is uninstalled, and everything it put on the TV is deleted, with its settings, the calendar links and the wallpapers folder. The Home button then opens LG Home.",
					"Способ открытия выключится, лаунчер удалится, а с ним всё, что он поставил на ТВ, вместе с настройками, ссылками календарей и папкой обоев. Потом кнопка Home будет открывать LG Home."),
				tr("Uninstall", "Удалить"), [] { uninstall_launcher(); }, now, true);
			app.dirty = true;
		}
		else if (id == "homeMethod") {
			app.home_method.open(now);
			app.home_method.set_info(app.home_mode, true);
			app.screen = App::Screen::home_method;
			read_mode();
			app.dirty = true;
		}
		return;
	}
	bool changed = false;
	UserConfig next = apply_pref(app.cfg, id, press, &changed);
	if (changed) update_config(next);
}

void setup_settings () {
	app.settings.on_close = [] { app.screen = App::Screen::home; app.home.mark_board(); app.dirty = true; };
	app.settings.on_option = change_option;
	app.settings.on_refresh = [] {
		app.manual_refresh = true;
		notify(NoticeKind::info, tr("Looking for new apps…", "Ищем новые приложения…"));
		refresh_apps();
	};
	app.settings.on_toggle = [] (const std::string &tab, const std::string &key) {
		UserConfig next = app.cfg;
		if (tab == "apps") next.hiddenIds = toggle_hidden(hidden_ids(), key);     // apps are shown unless hidden
		else {
			auto shown = shown_inputs();
			set_input_shown(next, key, std::none_of(shown.begin(), shown.end(), [&] (const InputSource &in) { return in.appId == key; }));
		}
		update_config(next);
	};
	app.settings.on_reorder = [] (const std::string &tab, const std::vector<std::string> &keys) {
		// the tiles of this tab take the places they already hold on the shared row, in their new order
		std::vector<std::string> row, apps_shown, inputs_shown;
		for (auto &t : ordered_tiles()) row.push_back(t.key);
		for (auto &a : shown_apps()) apps_shown.push_back(a.id);
		for (auto &in : shown_inputs()) inputs_shown.push_back(in.appId);
		auto update = order_update(reslot(row, keys), apps_shown, inputs_shown, app.cfg.appIds, app.cfg.sourceIds);
		UserConfig next = app.cfg;
		next.tileOrder = saved_order(update.tileOrder);
		next.hiddenIds = hidden_ids();
		if (tab == "apps") {
			std::vector<std::string> ids;
			for (auto &k : keys) if (!own_tile(k)) ids.push_back(k);
			if (app.cfg.appIds) for (auto &id : *app.cfg.appIds) if (std::find(keys.begin(), keys.end(), id) == keys.end()) ids.push_back(id);
			next.appIds = ids;
		} else next.appIds = update.appIds;
		next.sourceIds = tab == "sources" ? keys : update.sourceIds;
		update_config(next);
	};
	auto back = [] { app.screen = App::Screen::settings; refresh_settings(); };
	app.picker.on_close = back;
	app.picker.on_city = [back] (const City &city) {
		UserConfig next = app.cfg;
		next.weather.city = city;
		next.weather.on = true;
		update_config(next);
		back();
		notify(NoticeKind::done, fmt(tr("Weather for {0}", "Погода для города: {0}"), city.name));
	};
	app.picker.on_country = [back] (const std::string &country) {
		UserConfig next = app.cfg;
		next.news.country = country;
		update_config(next);
		back();
	};
	app.picker.on_language = [back] (const std::string &setting) {
		UserConfig next = app.cfg;
		next.language = setting;
		update_config(next);
		back();
	};
	app.picker.on_calendars = [] (const std::vector<std::string> &sources) {
		UserConfig next = app.cfg;
		next.calendar.sources = sources;
		next.calendar.on = !sources.empty();
		update_config(next);
		app.picker.set_list(sources);
		notify(!sources.empty() ? NoticeKind::info : NoticeKind::done, !sources.empty() ? tr("Connecting the calendars…", "Календари подключаются…") : tr("Calendars removed", "Календари убраны"));
	};
	app.picker.on_feeds = [] (const std::vector<std::string> &feeds) {
		UserConfig next = app.cfg;
		next.news.feeds = feeds;
		next.news.on = next.news.on && (next.news.google || !feeds.empty());
		update_config(next);
		app.picker.set_list(feeds);
	};
}

// ---------- the wallpaper gallery and the menu of a tile (app.tsx onChooseWallpaper, moveTile, hideTile, removeApp) ----------

const AppEntry *running_entry (const std::string &id) {
	auto entry = std::find_if(app.apps.begin(), app.apps.end(), [&id] (const AppEntry &a) { return a.id == id; });
	return entry == app.apps.end() ? nullptr : &*entry;
}

std::string running_app_title (const std::string &id) {
	const AppEntry *e = running_entry(id);
	return e ? e->title : id;
}

// The launcher's own list of apps (hidden ones too): Running Apps shows and closes only these, never the TV's own parts.
std::set<std::string> known_app_ids () {
	std::set<std::string> ids;
	for (const auto &a : app.apps) if (!a.bookmark()) ids.insert(a.id);
	return ids;
}

void render_running_apps () {
	if (!app.running_menu.open()) return;
	// the rows stay as they are while the list is read again (no flicker); only a close in progress holds them
	const bool busy = app.closing_app;
	std::vector<AppMenu::Row> rows;
	if (app.running_apps) for (const auto &id : *app.running_apps) {
		AppMenu::Row row{"app:" + id, running_app_title(id), "", busy};
		if (const AppEntry *e = running_entry(id)) row.art = app_tile(*e);
		row.action = tr("Close app", "Закрыть приложение");
		rows.push_back(row);
	}
	if (!rows.empty()) {
		AppMenu::Row all{"close-all", tr("Close all apps", "Закрыть все приложения"), "", busy};
		all.glyph = "close";
		all.danger = true;
		all.separated = true;
		rows.push_back(all);
	}
	std::string hint = app.closing_app ? tr("Closing apps…", "Приложения закрываются…")
		: app.reading_running_apps && !app.running_apps ? tr("Reading running apps…", "Читаю список запущенных приложений…")
		: !app.running_apps ? tr("Could not read the app list", "Не удалось прочитать список приложений")
		: app.running_apps->empty() ? tr("No running apps", "Нет запущенных приложений")
		: tr("OK closes the selected app", "OK — закрыть выбранное приложение");
	app.running_menu.set_list(hint, std::move(rows), now_ms());
	app.dirty = true;
}

// `closed_one`: after an app was closed; with none left the list goes
void refresh_running_apps (bool closed_one = false) {
	if (app.reading_running_apps || app.closing_app) { render_running_apps(); return; }
	app.reading_running_apps = true;
	render_running_apps();
	run_background([known = known_app_ids(), closed_one] {
		auto apps = list_running_apps(APP_ID, known);
		post_main([apps = std::move(apps), closed_one] () mutable {
			app.reading_running_apps = false;
			if (closed_one && apps && apps->empty()) { app.running_menu.close(); app.dirty = true; return; }
			app.running_apps = std::move(apps);
			render_running_apps();
		});
	});
}

std::string closing_text () { return tr("Closing app…", "Приложение закрывается…"); }
std::string closing_all_text () { return tr("Closing apps…", "Приложения закрываются…"); }

// after the "Closing app…" banner, which goes for it
void notify_closed (const std::string &title, CloseAppResult result) {
	using Result = CloseAppResult;
	auto say = [&] (NoticeKind kind, const std::string &text) { app.notices.show_instead(kind, title, text, closing_text(), now_ms()); app.dirty = true; };
	if (result == Result::closed) say(NoticeKind::done, tr("App closed", "Приложение закрыто"));
	else if (result == Result::not_running) say(NoticeKind::info, tr("App is already closed", "Приложение уже закрыто"));
	else if (result == Result::reopened) say(NoticeKind::info, tr("App reopened", "Приложение запустилось снова"));
	else if (result == Result::protected_app) say(NoticeKind::error, tr("This app cannot be closed here", "Это приложение здесь закрыть нельзя"));
	else say(NoticeKind::error, tr("Could not confirm that the app closed", "Не удалось подтвердить закрытие приложения"));
}

// One app, closed in the background; Running Apps reads the list again after it.
void close_app_now (const std::string &id, const std::string &title) {
	// the question may be dismissed by Home or by losing the foreground: one close at a time
	if (app.closing_app) return;
	app.closing_app = true;
	render_running_apps();
	notify(NoticeKind::info, title, closing_text());
	run_background([id, title] {
		auto result = close_running_app(id, APP_ID);
		post_main([title, result] {
			app.closing_app = false;
			notify_closed(title, result);
			if (app.running_menu.open()) refresh_running_apps(true);
		});
	});
}

// The Close button over a tile being moved: asks first.
void ask_close_running_app (const std::string &id, const std::string &title) {
	app.menu.open_question(title, tr("Close this app?", "Закрыть это приложение?"), tr("Close app", "Закрыть приложение"),
		[id, title] { close_app_now(id, title); }, now_ms(), true);
	app.dirty = true;
}

void ask_close_all_apps () {
	if (!app.running_apps || app.running_apps->empty() || app.closing_app) return;
	std::string names;
	for (const auto &id : *app.running_apps) names += (names.empty() ? "" : ", ") + running_app_title(id);
	app.menu.open_question(tr("Close all apps", "Закрыть все приложения"), fmt(tr("These apps will close: {0}", "Закроются: {0}"), names),
		tr("Close all apps", "Закрыть все приложения"), [] {
		if (app.closing_app) return;
		app.closing_app = true;
		// nothing is left to choose from: the list goes with the question, and the banner says the rest
		app.running_menu.close();
		notify(NoticeKind::info, tr("Running Apps", "Запущенные приложения"), closing_all_text());
		run_background([known = known_app_ids()] {
			auto result = close_all_running_apps(APP_ID, known);
			post_main([result] {
				app.closing_app = false;
				std::string title = tr("Running Apps", "Запущенные приложения");
				if (result) {
					std::string detail = fmt(tr("Closed: {0}", "Закрыто: {0}"), std::to_string(result->closed));
					if (result->reopened) detail += " · " + fmt(tr("Reopened: {0}", "Запустилось снова: {0}"), std::to_string(result->reopened));
					if (result->failed) detail += " · " + fmt(tr("Not closed: {0}", "Не закрылось: {0}"), std::to_string(result->failed));
					app.notices.show_instead(result->failed ? NoticeKind::error : NoticeKind::done, title, detail, closing_all_text(), now_ms());
				} else app.notices.show_instead(NoticeKind::error, title, tr("Could not read the app list", "Не удалось прочитать список приложений"), closing_all_text(), now_ms());
				app.dirty = true;
				if (app.running_menu.open()) refresh_running_apps();
			});
		});
	}, now_ms(), true);
	app.dirty = true;
}

// The list is read first and the dialog comes in with all of it at once (the quick settings stay up meanwhile, a moment).
void open_running_apps () {
	if (app.root == Root::no) {
		app.quick.close(now_ms());
		notify(NoticeKind::error, tr("Running Apps", "Запущенные приложения"), root_reason(app.root, app.root_detail));
		return;
	}
	if (app.reading_running_apps || app.running_menu.open()) return;
	app.reading_running_apps = true;
	run_background([known = known_app_ids()] {
		auto apps = list_running_apps(APP_ID, known);
		post_main([apps = std::move(apps)] () mutable {
			app.reading_running_apps = false;
			// left meanwhile (Back, Home, another app): it does not pop up later
			if (!app.quick.is_open() || app.screen != App::Screen::home || !app.front) return;
			double now = now_ms();
			app.quick.close(now);
			app.running_apps = std::move(apps);
			app.running_menu.open_list(tr("Running Apps", "Запущенные приложения"), "", {}, now);
			render_running_apps();
		});
	});
}

void setup_running_apps () {
	app.running_menu.on_close = [] { app.running_menu.close(); app.dirty = true; };
	app.running_menu.on_select = [] (const std::string &key) {
		if (key == "close-all") ask_close_all_apps();
		else if (key.rfind("app:", 0) == 0) close_app_now(key.substr(4), running_app_title(key.substr(4)));
	};
}

void setup_gallery_and_menu () {
	app.gallery.set_store(&app.collection);
	app.gallery.on_close = [] { app.gallery.release(); app.screen = App::Screen::settings; refresh_settings(); sync_collection(true); };
	app.gallery.on_choose = [] (const WallpaperChoice &choice) {
		WallpaperConfig w = app.cfg.wallpaper;        // the interval and the shuffle stay
		if (choice.mode == "gradient") { w.mode = "gradient"; w.path.clear(); w.paths.clear(); }
		else if (choice.mode == "pictures" && choice.paths.size() == 1) { w.mode = "image"; w.path = choice.paths[0]; w.paths.clear(); }
		else if (choice.mode == "pictures") { w.mode = "pictures"; w.path = choice.paths[0]; w.paths = choice.paths; }
		else { w.mode = choice.mode; w.path = choice.path; w.paths.clear(); }
		UserConfig next = app.cfg;
		next.wallpaper = w;
		update_config(next);
		app.gallery.release();
		app.screen = App::Screen::settings;
		refresh_settings();
		sync_collection(true);
		// a banner only for pictures still to come; one already on the TV simply shows (a banner saying it was loading it read
		// as a download that was not there)
		int coming = app.collection.missing();
		if (coming > 0)
			notify(NoticeKind::download, fmt(tr("The wallpaper downloads in the background: {0}", "Обои скачиваются в фоне: {0}"),
				count(coming, "picture", "pictures", "картинка", "картинки", "картинок")));
	};
	// Holding OK lifts a tile and shows the actions available for it.
	app.home.on_long_press = [] (const TileModel &t) {
		if (t.key == "settings" || t.key == "update") return;        // they stay in place
		bool removable = false;
		bool can_close = false;
		for (auto &a : app.apps) if (a.id == t.key && !input_twin(a.id)) {      // an input's twin is the input: Hide only
			removable = uninstall_verdict(a.id, a.iconPath, a.removable).ok;
			can_close = !a.bookmark() && app.root != Root::no && can_target_running_app(a.id, APP_ID);
		}
		app.home.lift(removable, can_close, now_ms());
		app.dirty = true;
	};
	app.home.on_reorder = [] (const std::vector<std::string> &all) {
		// the row as the home screen shows it now: the apps and inputs in their new order (the fixed tiles are left out)
		std::vector<std::string> keys, apps_shown, inputs_shown;
		for (auto &k : all) if (k != "settings" && k != "update") keys.push_back(k);
		for (auto &a : shown_apps()) apps_shown.push_back(a.id);
		for (auto &in : shown_inputs()) inputs_shown.push_back(in.appId);
		std::optional<std::vector<std::string>> old_ids;
		if (app.cfg.hiddenIds) old_ids = app.cfg.appIds ? *app.cfg.appIds : std::vector<std::string>();
		auto update = order_update(keys, apps_shown, inputs_shown, old_ids, app.cfg.sourceIds);
		UserConfig next = app.cfg;
		next.tileOrder = saved_order(update.tileOrder);
		if (update.appIds) next.appIds = update.appIds;
		next.sourceIds = update.sourceIds;
		update_config(next);
	};
	// a widget put down in the edit mode: where they all stand, and the weather's detail that went with its height (the clock's
	// digits fit its card; its Size stays for the automatic layout). The places of the widgets turned off now stay as they were.
	app.home.on_arranged = [] (const Placement &p, const Area &a, const CardSizes &s) {
		UserConfig next = app.cfg;
		next.layout.custom = true;
		next.layout.areaY = a.y;
		next.layout.areaH = a.h;
		for (auto &c : p) next.layout.cards[card_name(c.first)] = {c.second.x, c.second.y, c.second.w, c.second.h};
		if (p.count(CardId::weather)) next.weather.detail = s.weatherDetail;
		update_config(next);
	};
	app.home.on_hide = [] (const std::string &key) {
		std::string title;
		bool is_app = false;
		for (auto &a : app.apps) if (a.id == key) { is_app = true; title = a.title; }
		for (auto &in : app.inputs) if (in.appId == key) { is_app = false; title = in.label; }     // an input wins over its twin
		for (auto &t : own_tiles()) if (t.key == key) { is_app = true; title = t.label; }         // hidden, and brought back, as an app
		UserConfig next = app.cfg;
		if (is_app) next.hiddenIds = with_hidden(key);
		else set_input_shown(next, key, false);
		update_config(next);
		notify(NoticeKind::done, fmt(tr("{0} hidden. Bring it back in Settings → {1}", "{0} скрыто. Вернуть можно в Настройки → {1}"), {title, is_app ? tr("Apps", "Приложения") : tr("Inputs", "Входы")}));
	};
	app.home.on_uninstall = [] (const std::string &key) {
		std::string title;
		for (auto &a : app.apps) if (a.id == key) title = a.title;
		app.menu_key = key;
		app.menu.open_confirm(title, now_ms());
		app.dirty = true;
	};
	app.home.on_force_close = [] (const std::string &id) {
		if (auto entry = std::find_if(app.apps.begin(), app.apps.end(), [&id] (const AppEntry &a) { return a.id == id; }); entry != app.apps.end())
			ask_close_running_app(id, entry->title);
	};
	app.menu.on_close = [] { app.menu.close(); app.dirty = true; };
	app.menu.on_uninstall = [] {
		std::string id = app.menu_key, title;
		for (auto &a : app.apps) if (a.id == id) title = a.title;
		run_background([id, title] {
			std::string result = uninstall_app(id);
			post_main([id, title, result] {
				logf("uninstall %s: %s", id.c_str(), result.c_str());
				app.menu.close();
				if (result == "removed") {
					UserConfig next = app.cfg;
					if (next.appIds) next.appIds->erase(std::remove(next.appIds->begin(), next.appIds->end(), id), next.appIds->end());
					if (next.hiddenIds) next.hiddenIds->erase(std::remove(next.hiddenIds->begin(), next.hiddenIds->end(), id), next.hiddenIds->end());
					app.apps.erase(std::remove_if(app.apps.begin(), app.apps.end(), [&id] (const AppEntry &a) { return a.id == id; }), app.apps.end());
					update_config(next);
					notify(NoticeKind::done, fmt(tr("{0} uninstalled", "{0} удалено"), title));
				} else if (result == "still-installed")
					notify(NoticeKind::error, fmt(tr("The TV did not remove {0} (details: {1})", "ТВ не удалил {0} (подробности: {1})"), {title, UNINSTALL_LOG}));
				else notify(NoticeKind::error, tr("Could not uninstall the app", "Не удалось удалить приложение") + tr(". The TV did not accept the command", ". ТВ не принял команду"));
				refresh_apps();         // the list again, to see whether it is really gone
				app.dirty = true;
			});
		});
	};
}

/** Removes everything the ways of opening put on the TV: the way switched off (homemode.sh, as "Off"), then the folders of
 *  their state and copies (scripts/gen-tools.sh: launcher-… for the web version's id, launcher-native-… for the native one). */
/** A full restart (not standby) through the TV's power service, as its own menu does, which shows the TV's logo as it starts
 *  again; the plain "reboot" of the root shell if it says no. */
void restart_tv () {
	logf("restart the TV");
	app.menu.open_working(tr("Restarting the TV…", "Перезагрузка ТВ…"), tr("The TV switches off in a few seconds and starts again in about a minute.",
		"Через несколько секунд телевизор выключится и примерно через минуту запустится снова."), now_ms());
	run_background([] {
		bool ok = false;
		std::string out = hbc_exec("luna-send -n 1 luna://com.webos.service.tvpower/power/reboot '{\"reason\":\"reset\"}'", 10000, &ok);
		logf("restart: %s", out.substr(0, 160).c_str());
		if (!ok || !reply_ok(out)) { ok = false; hbc_exec("reboot", 10000, &ok); }
		if (!ok) post_main([] { app.menu.close(); notify(NoticeKind::error, tr("Could not restart the TV. This needs the Homebrew Channel (root)", "Не удалось перезагрузить ТВ. Нужен Homebrew Channel (рут)")); app.dirty = true; });
	});
}

/** Settings → Reset the launcher. With root: tools/guard.sh reset, detached (every way off, the launcher's data and the person's
 *  files deleted, then the launcher started again as if new). Without root (no way can be on, no calendar file of root's): the
 *  launcher's own data, deleted as it closes; it is opened again from its tile. */
void reset_launcher () {
	logf("reset the launcher (%s)", app.root == Root::yes ? "everything" : "its own data");
	if (app.root != Root::yes) {
		app.menu.open_working(tr("Resetting…", "Сбрасываю…"), tr("The launcher closes now. Open it again from its tile.", "Лаунчер сейчас закроется. Откройте его снова с его плитки."), now_ms());
		app.wipe_on_exit = true;
		app.running = false;
		return;
	}
	app.menu.open_working(tr("Resetting…", "Сбрасываю…"), tr("The launcher closes and in a few seconds starts again as if just installed.", "Лаунчер закроется и через несколько секунд запустится как после установки."), now_ms());
	app.dirty = true;
	run_background([] {
		bool ok = false;
		std::string out = hbc_exec(guard_reset_command(APP_ID), 15000, &ok);
		bool started = ok && out.find("started") != std::string::npos;
		logf("reset: %s", started ? "started" : "the Homebrew Channel did not answer");
		post_main([started] {
			if (started) { app.running = false; return; }
			app.menu.close();
			notify(NoticeKind::error, tr("Could not reset: the Homebrew Channel did not answer", "Не удалось сбросить: Homebrew Channel не ответил"));
			app.dirty = true;
		});
	});
}

/** Settings → Uninstall the launcher: tools/guard.sh uninstall, detached (every way off, the launcher uninstalled, then
 *  everything it put on the TV deleted, with the data). Root only (the row is greyed out without it). */
void uninstall_launcher () {
	logf("uninstall the launcher");
	app.menu.open_working(tr("Uninstalling…", "Удаляю…"), tr("The launcher closes in a few seconds. Then the Home button opens LG Home.", "Через несколько секунд лаунчер закроется. Потом кнопка Home будет открывать LG Home."), now_ms());
	app.dirty = true;
	run_background([] {
		bool ok = false;
		std::string out = hbc_exec(guard_uninstall_command(APP_ID), 15000, &ok);
		bool started = ok && out.find("started") != std::string::npos;
		logf("uninstall: %s", started ? "started" : "the Homebrew Channel did not answer");
		post_main([started] {
			if (started) { app.running = false; return; }
			app.menu.close();
			notify(NoticeKind::error, tr("Could not uninstall: the Homebrew Channel did not answer", "Не удалось удалить: Homebrew Channel не ответил"));
			app.dirty = true;
		});
	});
}

/** What the screen says while `mode` is being switched to, and the question says before: how long it takes and what is seen. */
std::string switch_wait_text (const std::string &mode) {
	// Off and the Helper: what comes after is in the way's name (the launcher does not always close: only where it was in LG Home's
	// place, the Swap)
	return mode == "none" || mode == "helper" ? tr("This takes a few seconds.", "Это займёт несколько секунд.")
		: tr("This takes a few seconds. The screen blinks once: the launcher starts again.", "Это займёт несколько секунд. Экран один раз моргнёт: лаунчер запустится заново.");
}

void switch_home_way (const std::string &mode);

void setup_home_method () {
	app.phone_screen.on_close = close_phone;
	app.home_method.on_close = [] { app.screen = App::Screen::settings; refresh_settings(); };
	// OK on a way asks first, as Restart the TV does (the question starts on Cancel): a stray press never switches
	app.home_method.on_pick = [] (const std::string &mode) {
		if (mode == "chooser") { launch_app(HOME_CHOOSER_ID, [] (bool ok) { if (!ok) { notify(NoticeKind::error, tr("The command did not work", "Команда не выполнилась")); app.dirty = true; } }); return; }
		if (app.home_mode && !app.home_mode->chooser.empty()) {
			app.menu.open_question(tr("Switch this way off?", "Выключить этот способ?"),
				tr("What it changed on the TV is put back. Home Chooser goes on deciding what the Home button opens.", "Всё, что он изменил на ТВ, вернётся. Что открывает кнопка Home, по-прежнему решает Home Chooser."),
				tr("Switch off", "Выключить"), [] { switch_home_way("none"); }, now_ms());
			app.dirty = true;
			return;
		}
		app.menu.open_question(tr("Switch the way of opening?", "Переключить способ открытия?"),
			mode_text(mode).name + ". " + switch_wait_text(mode),
			tr("Switch", "Переключить"), [mode] { switch_home_way(mode); }, now_ms());
		app.dirty = true;
	};
}

/** Switches the way of opening on the TV: tools/homemode.sh (the helper: tools/helper.sh), which first switches off whatever is on. */
void switch_home_way (const std::string &mode) {
	app.mode_busy = mode;
	app.home_method.set_busy(mode);
	// (switched off with Home Chooser there, Home opens what is chosen in it, not LG Home)
	std::string name = mode_short(mode == "none" && way_on(app.home_mode) == "chooser" ? "chooser" : mode);      // (the long one does not fit)
	app.menu.open_working(fmt(tr("Switching: {0}…", "Переключаю: {0}…"), name), switch_wait_text(mode), now_ms());
	app.dirty = true;
	logf("home mode: switching to %s", mode.c_str());
	bool wipe = app.cfg.wipeOnUninstall;
	run_background([mode, wipe] {
		// off the Swap and the Helper: the TV's own last input back first (so the official way keeps that one to put back, and
		// names the launcher there itself)
		if (mode != "mount" && mode != "helper") hbc_exec(restore_last_input_command(APP_ID), 10000);
		SwitchResult r = switch_home_mode(APP_ID, mode);
		hbc_exec(guard_sync_command(APP_ID, wipe), 15000);
		auto info = read_home_mode(APP_ID);
		post_main([mode, r, info] {
			logf("home mode: %s %s%s%s", r.ok ? "ok" : "failed", mode.c_str(), r.why.empty() ? "" : ": ", r.why.c_str());
			app.mode_busy.clear();
			app.home_method.set_busy("");
			app.menu.close();
			take_mode(info);
			app.home_method.set_info(app.home_mode, false);
			rebuild_items();          // LG Home's tile goes with the Swap
			show_restart();
			std::string name = mode_text(mode == "none" && way_on(info) == "chooser" ? "chooser" : mode).name;
			notify(!r.ok ? NoticeKind::error : NoticeKind::done, r.ok ? fmt(tr("Done: {0}", "Готово: {0}"), name) : fmt(tr("Could not switch: {0}", "Не удалось переключить: {0}"), r.why));
			// the Home app way on: the TV reads its start-up rules only at a full start (until then the red notice says so)
			if (r.ok && mode == "default" && info && info->restart)
				app.menu.open_question(tr("Restart the TV now?", "Перезагрузить ТВ сейчас?"), tr("Restart the TV to apply all start-up settings", "Перезагрузите ТВ для применения всех настроек запуска"),
					tr("Restart", "Перезагрузить"), [] { restart_tv(); }, now_ms());
			// Off while the TV keeps the Home app way's start-up rules: it would still open the launcher when switched on
			else if (r.ok && mode == "none" && rules_in_memory())
				app.menu.open_question(tr("Restart the TV now?", "Перезагрузить ТВ сейчас?"), tr("Until a full restart the TV still opens the launcher when switched on: it read the launcher's start-up rules when it last started.",
					"До полной перезагрузки ТВ ещё будет открывать лаунчер при включении: правила запуска лаунчера он прочитал при последнем старте."),
					tr("Restart", "Перезагрузить"), [] { restart_tv(); }, now_ms());
			app.dirty = true;
		});
	});
}

// ---------- quick settings ----------

/** A luna call to one of the TV's services with the app's own access, and through the root shell when that gives nothing. */
std::string tv_call (const std::string &uri, const std::string &payload, bool (*good) (const std::string &)) {
	std::string r = luna_call_sync(uri, payload, 4000);
	if (good(r)) return r;
	std::string out = hbc_exec("luna-send -n 1 " + uri + " '" + payload + "'", 8000);
	size_t b = out.find('{');
	return b == std::string::npos ? "" : out.substr(b);
}

std::string settings_call (const std::string &method, const std::string &payload, bool (*good) (const std::string &)) {
	return tv_call("luna://com.webos.settingsservice/" + method, payload, good);
}

std::string read_setting (const QuickSetting &s) {
	std::string payload = "{\"category\":\"" + s.category + "\",\"keys\":[\"" + s.key + "\"]}";
	return setting_from_reply(settings_call("getSystemSettings", payload, [] (const std::string &r) { return r.find("\"settings\"") != std::string::npos; }), s.key);
}

/** What the TV's settings are now, and the values each has (as its own menu shows them), for the tiles and their lists. */
void read_quick_values () {
	for (auto &s : quick_settings()) {
		if (s.category.empty()) continue;
		QuickSetting setting = s;
		run_background([setting] {
			std::string v = read_setting(setting);
			std::string payload = "{\"category\":\"" + setting.category + "\",\"keys\":[\"" + setting.key + "\"]}";
			auto values = values_from_desc(settings_call("getSystemSettingDesc", payload, [] (const std::string &r) { return r.find("\"results\"") != std::string::npos; }), setting.key);
			logf("quick %s: now %s, the TV has %d", setting.id.c_str(), v.c_str(), (int)values.size());
			post_main([setting, v, values] {
				app.quick.set_value(setting.id, v);
				if (!values.empty()) app.quick.set_options(setting.id, values);
				app.dirty = true;
			});
		});
	}
}

void show_idle ();

void setup_quick () {
	app.home.on_quick = [] { app.quick.open(now_ms()); read_quick_values(); refresh_sleep(); show_idle(); app.dirty = true; };
	app.quick.on_close = [] { app.quick.close(now_ms()); app.dirty = true; };
	app.quick.on_activate = [] (const std::string &id) {
		double now = now_ms();
		if (id == "tvsettings") { app.quick.close(now); launch_system_settings(); return; }
		if (id == "runningapps") { open_running_apps(); return; }
		if (id == "sleep") { open_sleep_timer(); return; }
		if (id == "idleoff") { open_idle_off(); return; }
		if (id == "screenoff") {
			// the picture off, the sound on: the TV's power service (energySaving "screen_off" is not on this model); the TV
			// itself turns it back on at a key
			app.quick.close(now);
			run_background([] {
				bool ok = false;
				std::string out = hbc_exec("luna-send -n 1 luna://com.webos.service.tvpower/power/turnOffScreen '{}'", 8000, &ok);
				logf("screen off: %s", out.substr(0, 160).c_str());
				bool off = ok && reply_ok(out.substr(out.find('{') == std::string::npos ? 0 : out.find('{')));
				if (!off) post_main([] { notify(NoticeKind::error, tr("The TV did not switch the screen off", "ТВ не выключил экран")); app.dirty = true; });
			});
		}
	};
	app.quick.on_choose = [] (const std::string &id, const std::string &value) {
		const QuickSetting *s = find_quick(id);
		if (!s) return;
		QuickSetting setting = *s;
		run_background([setting, value] {
			bool ok = false;
			std::string out = hbc_exec(set_command(setting.category, setting.key, value), 8000, &ok);
			size_t b = out.find('{');
			bool taken = ok && reply_ok(b == std::string::npos ? out : out.substr(b));
			// the TV can say yes and still keep the old one (the sound's Personal here): what it is now is read back
			SDL_Delay(400);
			std::string now_is = read_setting(setting);
			logf("quick %s: %s -> %s, now %s", setting.id.c_str(), value.c_str(), taken ? "taken" : "refused", now_is.c_str());
			post_main([setting, value, now_is] {
				if (!now_is.empty()) app.quick.set_value(setting.id, now_is);
				if (now_is != value)
					notify(NoticeKind::error, tr("The TV did not switch to it. It can be chosen in the TV's settings", "ТВ не переключился на этот режим. Его можно выбрать в настройках ТВ"));
				app.dirty = true;
			});
		});
	};
}

// ---------- the sleep timer (data/sleep_timer.h): OK on the clock, the quick settings, or Settings → Home screen ----------

/** The minutes left, on the clock of the home screen, on the timer's tile of the quick settings and over the screen saver. */
void show_sleep () {
	app.sleep_minutes = app.sleep_end > wall_ms() ? sleep_minutes_left((int)((app.sleep_end - wall_ms()) / 1000)) : 0;
	app.home.set_sleep(app.sleep_minutes);
	app.quick.set_sleep(!app.no_sleep_timer, app.sleep_minutes);
}

/** What is left of it, kept (none: the TV has no such timer). */
void take_sleep (std::optional<int> left) {
	app.no_sleep_timer = !left;
	app.sleep_end = left && *left > 0 ? wall_ms() + *left * 1000.0 : 0;
	show_sleep();
	refresh_settings();
	app.dirty = true;
}

std::optional<int> read_sleep () { return sleep_left(tv_call(SLEEP_LEFT_URI, "{}", reply_ok)); }

void refresh_sleep () {
	run_background([] { auto left = read_sleep(); post_main([left] { if (!app.sleep_busy) take_sleep(left); }); });
}

/** `minutes` from now; 0: cancelled. What the TV then has is read back, and said. */
void set_sleep (int minutes) {
	if (app.sleep_busy) return;
	app.sleep_busy = true;
	run_background([minutes] {
		bool taken = reply_ok(tv_call(SLEEP_SET_URI, sleep_payload(minutes), reply_ok));
		auto left = read_sleep();
		logf("sleep timer: %d min %s, %d s left", minutes, taken ? "taken" : "refused", left.value_or(-1));
		post_main([minutes, left] {
			app.sleep_busy = false;
			if (left) take_sleep(left);
			if (!left || (*left > 0) != (minutes > 0)) notify(NoticeKind::error, tr("The TV did not change the sleep timer", "ТВ не изменил таймер сна"));
			else if (minutes > 0) notify(NoticeKind::done, tr("Sleep timer", "Таймер сна"), fmt(tr("The TV switches off at {0}", "ТВ выключится в {0}"), sleep_end_text()));
			else notify(NoticeKind::done, tr("Sleep timer cancelled", "Таймер сна отменён"));
		});
	});
}

/** The times to choose from, and Cancel first while it runs. What is left is read before, so the dialog comes in with it. */
void open_sleep_timer () {
	if (app.sleep_busy || active_menu()) return;
	app.sleep_busy = true;
	auto from = app.screen;
	const bool quick = app.quick.is_open();       // from its tile: the strip stays up meanwhile, and goes as the dialog comes
	run_background([from, quick] {
		auto left = read_sleep();
		post_main([from, quick, left] {
			app.sleep_busy = false;
			take_sleep(left);
			// left meanwhile (Back, Home, another app): it does not pop up later
			if (app.screen != from || !app.front || active_menu() || app.quick.is_open() != quick || app.home.arranging()) return;
			if (quick) app.quick.close(now_ms());
			if (!left) { notify(NoticeKind::error, tr("This TV has no sleep timer the launcher can set", "На этом ТВ нет таймера сна, доступного лаунчеру")); return; }
			std::vector<AppMenu::Row> rows;
			if (*left > 0) {
				rows.emplace_back("0", tr("Cancel the timer", "Отменить таймер"));
				rows.back().glyph = "close";
			}
			for (int m : SLEEP_MINUTES) rows.emplace_back(std::to_string(m), count(m, "minute", "minutes", "минута", "минуты", "минут"));
			if (*left > 0) rows[1].separated = true;
			std::string hint = *left > 0 ? fmt(tr("The TV switches off at {0}. Minutes left: {1}", "ТВ выключится в {0}. Осталось минут: {1}"), {sleep_end_text(), std::to_string(sleep_minutes_left(*left))})
				: tr("How long until the TV switches off", "Через сколько выключить телевизор");
			app.menu.open_list(tr("Sleep timer", "Таймер сна"), hint, std::move(rows), now_ms());
			app.dirty = true;
		});
	});
}

// ---------- switching off by itself (data/idle_off.h): Settings → Home screen, and the first one in the quick settings ----------

std::string idle_title () { return tr("The TV switches off in a minute", "ТВ выключится через минуту"); }

/** The count in the apps runs with the setting and in the language as they are now; nothing is done when it already does. */
void sync_idle_apps () {
	std::string cmd = idle_apps_command(APP_ID, RUN_ID, app.cfg.idleOffMinutes, idle_title() + ". " + tr("Press any button to keep it on", "Чтобы не выключать, нажмите любую кнопку"));
	static std::string running;
	if (cmd == running) return;
	running = cmd;
	run_background([cmd] { logf("auto off in the apps: %s", hbc_exec(cmd, 10000).substr(0, 60).c_str()); });
}

void show_idle () {
	app.quick.set_idle_off(idle_minutes_text(app.cfg.idleOffMinutes));
	refresh_settings();
	app.dirty = true;
}

std::optional<TvIdle> read_idle () {
	const std::string payload = json({{"category", TV_IDLE_CATEGORY}, {"keys", {TV_IDLE_KEY}}}).dump();
	std::string now = settings_call("getSystemSettings", payload, reply_ok);
	return tv_idle(now, settings_call("getSystemSettingDesc", payload, reply_ok));
}

void refresh_idle () {
	run_background([] { auto tv = read_idle(); post_main([tv] { if (!app.idle_busy) { app.tv_idle = tv; show_idle(); } }); });
}

void set_idle (int minutes) {
	UserConfig next = app.cfg;
	next.idleOffMinutes = minutes;
	update_config(next);
	sync_idle_apps();
	show_idle();
	notify(NoticeKind::done, tr("Auto off", "Автовыключение"), idle_minutes_text(minutes));
}

/** The TV's own; what it then has is read back, and said. */
void set_tv_idle (int hours) {
	if (app.idle_busy) return;
	app.idle_busy = true;
	run_background([hours] {
		hbc_exec(set_command(TV_IDLE_CATEGORY, TV_IDLE_KEY, std::to_string(hours)), 8000);
		SDL_Delay(400);
		auto tv = read_idle();
		logf("the TV's own switching off: %d h asked for, %d now", hours, tv ? tv->now : -1);
		post_main([hours, tv] {
			app.idle_busy = false;
			if (tv) app.tv_idle = tv;
			show_idle();
			if (tv && tv->now == hours) notify(NoticeKind::done, tr("Auto Power Off (LG)", "Автоотключение питания (LG)"), idle_hours_text(hours));
			else notify(NoticeKind::error, tr("The TV did not change its setting", "ТВ не изменил свою настройку"));
		});
	});
}

void idle_list (const std::string &title, const std::string &hint, const std::string &prefix, const std::vector<int> &values, int now, std::string (*text) (int)) {
	std::vector<AppMenu::Row> rows;
	for (int v : values) {
		rows.emplace_back(prefix + std::to_string(v), text(v));
		if (v == now) rows.back().glyph = "check-bold";
	}
	app.menu.open_list(title, hint, std::move(rows), now_ms(), prefix + std::to_string(now));
	app.dirty = true;
}

void open_idle_off () {
	if (active_menu()) return;
	if (app.quick.is_open()) app.quick.close(now_ms());
	idle_list(tr("Auto off when idle", "Автовыключение при бездействии"), tr("Switches the TV off when the remote is not touched and there is no video or sound; not on the inputs or in live TV.",
		"Выключит ТВ, если пульт не трогали и нет ни видео, ни звука; на входах и в прямом эфире не действует."), "idle:", IDLE_OFF_MINUTES, app.cfg.idleOffMinutes, idle_minutes_text);
}

void open_tv_idle () {
	if (active_menu() || !app.tv_idle) return;
	std::vector<int> hours = {0};
	hours.insert(hours.end(), app.tv_idle->hours.begin(), app.tv_idle->hours.end());
	idle_list(tr("Auto Power Off (LG)", "Автоотключение питания (LG)"), tr("The TV's own setting: switches it off when the remote is not touched for this long, even in the middle of a film.",
		"Настройка самого ТВ: выключит его, если столько времени не трогать пульт, даже посреди фильма."), "tv:", hours, app.tv_idle->now, idle_hours_text);
}

void setup_sleep_timer () {
	app.home.on_clock = open_sleep_timer;
	app.menu.on_select = [] (const std::string &key) {
		app.menu.close();
		app.dirty = true;
		if (key.rfind("idle:", 0) == 0) set_idle(std::atoi(key.c_str() + 5));
		else if (key.rfind("tv:", 0) == 0) set_tv_idle(std::atoi(key.c_str() + 3));
		else set_sleep(std::atoi(key.c_str()));
	};
}

void open_settings () {
	app.screen = App::Screen::settings;
	refresh_settings();
	app.settings.open(now_ms());
	read_mode();
	refresh_sleep();
	refresh_idle();
	app.dirty = true;
}

// ---------- the page for a phone (data/phone.h) ----------

const int PHONE_PORT = 8788;
const double PHONE_IDLE_MS = 15 * 60000, PHONE_HERE_MS = 9000;      // no phone for so long: the screen closes; asked within: it is there

/** Runs on the main thread for one of the server's threads, which waits for it (12 s at most: the main thread may be at its end). */
bool on_main_thread (std::function<void()> fn) {
	struct Wait { std::mutex lock; std::condition_variable woken; bool started = false, done = false, given_up = false; };
	auto w = std::make_shared<Wait>();
	// what `fn` works on is on the waiting thread's stack: once given up, it must not run
	post_main([w, fn] {
		{ std::lock_guard<std::mutex> l(w->lock); if (w->given_up) return; w->started = true; }
		fn();
		std::lock_guard<std::mutex> l(w->lock);
		w->done = true;
		w->woken.notify_all();
	});
	std::unique_lock<std::mutex> l(w->lock);
	if (w->woken.wait_for(l, std::chrono::seconds(12), [&] { return w->done; })) return true;
	if (w->started) { w->woken.wait(l, [&] { return w->done; }); return true; }
	w->given_up = true;
	return false;
}

std::vector<PhoneTile> phone_tiles () {
	std::vector<PhoneTile> out;
	auto add = [&] (const TileModel &t, const std::string &original, const char *kind, bool shown) {
		if (std::any_of(out.begin(), out.end(), [&] (const PhoneTile &o) { return o.key == t.key; })) return;
		out.push_back({t.key, t.label, original, kind, t.imagePath, t.glyph, t.color, t.smallArt, shown});
	};
	auto apps = listed_apps();
	auto own = own_tiles();
	// in the row's order those on it, then the rest
	std::vector<TileModel> row = ordered_tiles();
	for (auto &t : row) {
		std::string original = t.label;
		const char *kind = "own";
		for (auto &a : apps) if (a.id == t.key) { original = a.title; kind = a.link() ? "link" : "app"; }
		for (auto &in : app.inputs) if (in.appId == t.key) { original = in.label; kind = "input"; }
		if (t.key == LG_HOME_TILE) original = "LG Home";
		if (t.key == TV_SETTINGS_TILE) original = tr("TV settings", "Настройки ТВ");
		add(t, original, kind, true);
	}
	for (auto &a : apps) add(app_tile(a), a.title, a.link() ? "link" : "app", false);
	for (auto &in : app.inputs) add(input_tile(in), in.label, "input", false);
	for (auto &t : own) add(t, t.key == LG_HOME_TILE ? "LG Home" : tr("TV settings", "Настройки ТВ"), "own", false);
	return out;
}

/** The site's own icon for a page just added, where sites keep the one for a phone's home screen. None: the tile shows its letter. */
void fetch_link_icon (const WebLink &link) {
	size_t host = link.url.find("://"), end = host == std::string::npos ? host : link.url.find_first_of("/?#", host + 3);
	std::string site = link.url.substr(0, end), id = link.id;
	run_background([site, id] {
		for (const char *file : {"/apple-touch-icon.png", "/apple-touch-icon-precomposed.png"}) {
			HttpResult r = http_get(site + file, 10, 1 << 20);
			if (!r.ok || r.body.compare(0, 4, "\x89PNG") != 0) continue;
			auto px = decode_memory(r.body, 0, 0);
			if (!px || px->w < 100 || px->w != px->h) continue;
			std::string name = sha256_hex(r.body).substr(0, 16) + ".png", dir = own_icons_dir(DATA_DIR);
			if (!make_dirs(dir) || !write_file(join_path(dir, name), r.body)) return;
			post_main([id, name] {
				bool there = std::any_of(app.cfg.links.begin(), app.cfg.links.end(), [&] (const WebLink &l) { return l.id == id; });
				if (!there || app.cfg.icons.count(id)) return;
				UserConfig next = app.cfg;
				next.icons[id] = name;
				update_config(next);
			});
			return;
		}
	});
}

void start_phone () {
	PhoneHost h;
	h.data_dir = DATA_DIR;
	h.package_dir = package_dir();
	h.version = app.version;
	h.store = &app.collection;
	h.config = [] { return app.cfg; };
	h.save = [] (const UserConfig &c) { update_config(c); };
	h.tiles = phone_tiles;
	h.order = [] (const std::vector<std::string> &keys) { app.home.on_reorder(keys); };
	h.show = [] (const std::string &key, bool shown) {
		UserConfig next = app.cfg;
		if (std::any_of(app.inputs.begin(), app.inputs.end(), [&] (const InputSource &in) { return in.appId == key; })) set_input_shown(next, key, shown);
		else if (!shown) next.hiddenIds = with_hidden(key);
		else {
			auto ids = hidden_ids();
			ids.erase(std::remove(ids.begin(), ids.end(), key), ids.end());
			next.hiddenIds = ids;
		}
		update_config(next);
	};
	h.picture = [] { return app.wallpaper.shown(); };
	h.dim = [] { return app.wallpaper.dim(); };
	h.show_picture = [] (const std::string &path) { app.wallpaper.show(path, now_ms()); app.dirty = true; };
	h.icon = icons::bytes;
	h.logo = icons::logo_png;
	h.link_added = fetch_link_icon;
	h.calendar_name = [] (const std::string &src) -> std::string {
		if (app.calendar) for (auto &s : app.calendar->sources) if (s.src == src) return s.name;
		return "";
	};
	h.system = system_info;
	h.press = [] (const std::string &id) { change_option(id, Press::ok); };
	h.languages = [] { return languages_for(app.tv_lang, !app.tv_country.empty() ? app.tv_country : region_of(app.tv_tag)); };
	h.home_mode = [] { return app.home_mode; };
	h.pick_mode = [] (const std::string &mode) { app.home_method.on_pick(mode); };
	h.question = [] () -> std::optional<PhoneQuestion> {
		const AppMenu &m = app.menu;
		if (!m.asking() && !m.working()) return std::nullopt;
		return PhoneQuestion{m.title(), m.text(), m.asking() ? m.yes() : "", m.points_heading(), m.points(), m.asking() && m.danger()};
	};
	h.answer = [] (bool yes) { app.menu.answer(yes); app.dirty = true; };
	h.notice = [] { return app.notice; };
	h.on_main = on_main_thread;
	app.phone = new PhoneApi(h);
	PhoneApi *api = app.phone;
	app.phone_port = web_server_start(PHONE_PORT, [api] (const WebRequest &r) { return api->handle(r); });
	logf("phone: the page is on port %d", app.phone_port);
}

void phone_address () {
	std::string ip = local_address();
	app.phone_screen.set_address(ip.empty() || !app.phone_port ? "" : "http://" + ip + ":" + std::to_string(app.phone_port),
		ip.empty() ? tr("The TV is not connected to a home network. Connect it to Wi-Fi or by cable, and the code will show here.", "ТВ не подключён к домашней сети. Подключите его к Wi-Fi или кабелем, и здесь появится код.")
			: tr("The page could not be opened on the TV. Restart the TV and try again.", "Не удалось открыть страницу на ТВ. Перезагрузите ТВ и попробуйте снова."));
}

void open_phone () {
	if (!app.phone || !app.phone_port) { delete app.phone; app.phone = nullptr; start_phone(); }
	app.phone->set_open(true);
	app.phone_opened = app.phone_checked = now_ms();
	app.phone_screen.set_connected(false);
	phone_address();
	app.screen = App::Screen::phone;
	app.dirty = true;
}

/** The page stops working; what is no longer in the wallpaper is deleted now. */
void close_phone () {
	if (app.phone) app.phone->set_open(false);
	app.screen = App::Screen::settings;
	refresh_settings();
	sync_collection(true);
	app.dirty = true;
}

/** Once a second while the screen is open: is a phone there, has the TV's address changed; and no phone for long closes it. */
void phone_tick (double now) {
	if (app.screen != App::Screen::phone || now - app.phone_checked < 1000) return;
	app.phone_checked = now;
	using namespace std::chrono;
	double clock = (double)duration_cast<milliseconds>(steady_clock::now().time_since_epoch()).count(), seen = app.phone->seen();
	bool here = seen > 0 && clock - seen < PHONE_HERE_MS;
	if (app.phone_screen.set_connected(here)) app.dirty = true;
	if (here) { app.phone_opened = now; app.last_input = now; }           // the screen saver waits while the phone is in use
	else if (now - app.phone_opened > PHONE_IDLE_MS) { logf("phone: nobody for 15 minutes: closed"); close_phone(); return; }
	phone_address();
}

/** Back to the home screen (Home pressed, or the launcher went to the background). */
void close_screens () {
	if (app.menu.open()) { app.menu.close(); app.dirty = true; }
	if (app.quick.is_open()) { app.quick.close(now_ms()); app.dirty = true; }
	if (app.running_menu.open()) app.running_menu.on_close();
	if (app.screen == App::Screen::home) return;
	// the gallery is left as by Back: what was ticked is the wallpaper (Home used to drop it, though the photos downloaded)
	if (app.screen == App::Screen::gallery) app.gallery.leave();
	if (app.picker.typing()) SDL_StopTextInput();
	if (app.screen == App::Screen::phone) close_phone();
	app.screen = App::Screen::home;
	app.home.mark_board();
	app.dirty = true;
}

/** The launcher is on screen: the helper's file for it touched now and again 1 and 2 s later (the helper starts its check
 *  when the TV reports the launcher in front, which can come just after this; homehook.ts markAliveSoon). The file is made
 *  writable to the launcher by helper.sh; when it is not, the root shell touches it. */
void mark_alive () {
	const std::string path = alive_file(APP_ID);
	const bool on = app.helper_on;
	// (before the launcher knows whether the helper is on: the file is there only when it has been)
	if (app.helper_known ? !on : !file_exists(path)) return;
	// (a thread of its own: a worker asleep here kept the others' jobs waiting)
	std::thread([path, on] {
		for (int i = 0; i < 3; i++) {
			if (i) std::this_thread::sleep_for(std::chrono::seconds(1));
			if (utime(path.c_str(), nullptr) != 0 && on) hbc_exec("touch " + shell_quote(path), 4000);
		}
	}).detach();
}

// ---------- an update installed while this copy runs (lib/update.ts) ----------
// The TV keeps the launcher loaded (in standby, and as Home behind the Home button), so after an update through the Homebrew
// Channel the old program would go on running until a full restart. The program on disk is noted at the start; when the
// launcher comes on screen again and that file is another one, it asks the TV (through the root shell, which outlives it) to
// open it again in a moment, and closes: one blink, and the new version is on screen. (Closing as it leaves the screen was
// tried: while it is not running nothing brings it back over LG Home after the last app, seen on webOS 10.3.2.)
struct ProgramFile { dev_t dev = 0; ino_t ino = 0; time_t mtime = 0; bool known = false; };
ProgramFile program_file () {
	ProgramFile f;
	struct stat st;
	if (stat(join_path(package_dir(), "simplelauncher").c_str(), &st) == 0) { f.dev = st.st_dev; f.ino = st.st_ino; f.mtime = st.st_mtime; f.known = true; }
	return f;
}
ProgramFile started_as;

bool updated_on_disk () {
	ProgramFile now = program_file();
	return started_as.known && now.known && (now.dev != started_as.dev || now.ino != started_as.ino || now.mtime != started_as.mtime);
}

/** A new version is on the disk and this one still runs: it ends, and the TV opens the new one. */
void start_again_updated () {
	static bool ending = false;
	if (ending) return;
	ending = true;
	logf("an update is installed: starting again as the new version");
	run_background([] {
		hbc_exec("( setsid nohup sh -c 'sleep 1; luna-send -n 1 luna://com.webos.applicationManager/launch \"{\\\"id\\\":\\\"" + RUN_ID + "\\\"}\"' </dev/zero >/dev/null 2>&1 & ); echo ok", 5000);
		post_main([] { app.running = false; });
	});
}

const double RAISE_LATEST_MS = 400;
void raise_window () {
	app.raise_at = -1;
	app.raise_next = false;
	SDL_ShowWindow(app.win);
	SDL_RaiseWindow(app.win);
}

/** Is there a tile on the row for this app or input (a web page's is its browser's too)? */
bool has_tile (const std::string &id) {
	for (auto &a : shown_apps()) if ((a.bookmark() ? a.appId : a.id) == id) return true;
	for (auto &in : shown_inputs()) if (in.appId == id) return true;
	return false;
}

/** The tile the app over the launcher closes into, given to the home screen with the app's picture (its screen as `shot`, else its
 *  start-up picture); false when it has none in sight. */
bool aim_card (TexturePtr shot = nullptr) {
	// a pinned web page goes back into its own tile, not the browser's
	std::string key = app.behind == "com.webos.app.home" ? LG_HOME_TILE : app.behind == app.opened_app ? app.opened_tile : app.behind;
	bool card = app.screen == App::Screen::home && !active_menu() && !app.quick.is_open() && app.home.in_sight(key, now_ms());
	app.home.set_open(card ? key : "", !card ? nullptr : shot ? shot : pictures::splash(app.behind));
	return card;
}

/** Opens the tile's app: the launch goes out at once, the tile's growth and the dimming run beside it. */
void open_tile (const TileModel &t, std::string id) {
	auto done = [] (bool ok) { if (!ok && app.passage.failed(now_ms())) app.dirty = true; };
	const AppEntry *page = running_entry(t.key);
	if (page && page->bookmark()) { id = page->appId; launch_entry(*page, done); }
	else launch_app(id, done);
	if (opens_over(id)) return;
	app.opened_app = id;
	app.opened_tile = t.key;
	app.passage.leave(now_ms());
	app.home.set_open(t.key);
	app.behind = id;
	pictures::want(id);
	app.dirty = true;
}

void on_activate (const TileModel &t) {
	if (t.key == "settings") { open_settings(); return; }
	if (t.key == TV_SETTINGS_TILE) { launch_system_settings(); return; }
	if (t.key == "update") { open_settings(); app.settings.focus_option("home", "update", now_ms()); update_pressed(); return; }
	if (t.key == LG_HOME_TILE) {
		app.lg_home_by_us = now_ms();
		// the helper would open the launcher over it at once: it stands back first, until LG Home is left
		if (app.helper_on) run_background([] { hbc_exec(stock_command(APP_ID), 6000); post_main([] { launch_app("com.webos.app.home"); }); });
		else open_tile(t, "com.webos.app.home");
		return;
	}
	open_tile(t, t.key);
}

/** For screenshots and tests with no remote, from the launch's (or a relaunch's) parameters: {"open":"settings:3"} opens
 *  Settings in its fourth section, in the list; "settings:3:nav" leaves the focus on the sections; "city" (country, calendars,
 *  feeds) a sheet; "gallery" the wallpaper gallery; "update" what the Update tile does (Settings on the update row, and on to
 *  the download), "update:install" that and Install answered by itself; "keys:R,R,OK,BACK" presses keys of the remote on the screen
 *  that is open (L R U D OK BACK; OKH holds OK down for 0.8 s), one after another as the remote would; "zoom" the selected
 *  tile grows as when it opens, with nothing opened; "restart-notice" shows the home screen as when the TV needs a restart
 *  (in the launcher only, until the way of opening is read again: the TV is not changed); "idle:840" counts as 840 s without a key. */
void start_saver (double now);

// the test keys still to press, each at its time (keys: in the launch's parameters)
std::deque<std::pair<double, SDL_Event>> test_keys;

void test_open (const std::string &what) {
	if (what == "saver") { start_saver(now_ms()); return; }
	if (what.rfind("idle:", 0) == 0) { app.last_input = now_ms() - std::atoi(what.c_str() + 5) * 1000.0; return; }
	if (what == "zoom") { app.passage.leave(now_ms()); app.home.set_open(app.home.selected_key()); return; }
	if (what == "restart-notice") {
		if (!app.home_mode) app.home_mode = HomeModeInfo();
		app.home_mode->restart = true;
		show_restart();
		return;
	}
	if (what.rfind("keys:", 0) == 0) {
		std::string list = what.substr(5) + ",";
		double t = now_ms();
		for (size_t at = 0, comma; (comma = list.find(',', at)) != std::string::npos; at = comma + 1) {
			std::string k = list.substr(at, comma - at);
			SDL_Scancode sc = k == "L" ? SDL_SCANCODE_LEFT : k == "R" ? SDL_SCANCODE_RIGHT : k == "U" ? SDL_SCANCODE_UP : k == "D" ? SDL_SCANCODE_DOWN
				: k == "OK" || k == "OKH" ? SDL_SCANCODE_RETURN : k == "BACK" ? SDL_SCANCODE_ESCAPE : SDL_SCANCODE_UNKNOWN;
			if (sc == SDL_SCANCODE_UNKNOWN) continue;
			double held = k == "OKH" ? 800 : 30;
			for (Uint32 type : {SDL_KEYDOWN, SDL_KEYUP}) {
				SDL_Event e{};
				e.type = type;
				e.key.keysym.scancode = sc;
				e.key.state = type == SDL_KEYDOWN ? SDL_PRESSED : SDL_RELEASED;
				test_keys.push_back({type == SDL_KEYDOWN ? t : t + held, e});
			}
			t += held + 300;     // the next key after this one's animation
		}
		return;
	}
	if (what.rfind("update", 0) == 0) {
		test_install = what == "update:install";
		open_settings();
		app.settings.focus_option("home", "update", now_ms());
		check_update(AfterCheck::go_on);
	} else
	if (what.rfind("settings", 0) == 0) {
		open_settings();
		int tab = what.size() > 9 ? atoi(what.c_str() + 9) : 0;
		double t = now_ms();
		for (int i = 0; i < tab; i++) app.settings.key_down(SDL_SCANCODE_DOWN, false, t);
		if (what.find(":nav") == std::string::npos) app.settings.key_down(SDL_SCANCODE_RIGHT, false, t);
	} else if (what == "gallery") {
		open_settings();
		change_option("wallpaper", Press::ok);
	} else {
		open_settings();
		open_picker(what == "country" ? Picker::Kind::country : what == "language" ? Picker::Kind::language : what == "calendars" ? Picker::Kind::calendars : what == "feeds" ? Picker::Kind::feeds : Picker::Kind::city);
	}
}

void lifecycle (const std::string &msg) {
	json j = json::parse(msg, nullptr, false);
	// lifecycle v2 names the event in "event"; v1 (the registration as LG Home, register_as_home) in "message"
	std::string event = j.is_object() ? j.value("event", j.value("message", std::string())) : "";
	logf("lifecycle: %s", msg.substr(0, 160).c_str());
	// Running as the TV's Home, the TV relaunches it now and then with {"keepAlive": true} only to keep it loaded: that is not the
	// Home key, so whatever is open (Settings) stays open
	bool keep_alive = j.is_object() && j["parameters"].is_object() && j["parameters"].value("keepAlive", false) == true;
	if (event == "relaunch" && keep_alive) { logf("relaunch to keep it loaded"); return; }
	if (event == "relaunch") {
		// Opened again (its tile, or Home): the window comes to the front, as SDL itself does when it registers the app (we do
		// that ourselves, to get the parameters), and a reading that got old is fetched again
		// keys for a test go to the screen that is open
		bool keys = j["parameters"].is_object() && j["parameters"].value("open", std::string()).rfind("keys:", 0) == 0;
		// Home (as the TV's Home app it comes as this relaunch, not as a key): the widget in hand glides back, the edit mode ends
		if (!keys) { app.home.end_arrange(now_ms(), true); close_screens(); }
		app.home.wake();
		app.last_input = now_ms();
		bool card = false;
		if (app.passage.away()) { card = aim_card(); app.passage.aim(card); }      // what was open over the home screen is closed now
		// Home over an app: its last screen is taken first, the card is drawn with it, and only then the window comes to the front
		// (about 0.15 s): the app itself seems to go back into its tile. Until the window is raised here the app stays in sight.
		if (card && app.over == app.behind && pictures::can_shoot()) {
			if (app.raise_at < 0) {
				app.raise_at = now_ms() + RAISE_LATEST_MS;
				pictures::shoot([] (TexturePtr shot) {
					if (app.raise_at < 0 || !app.passage.away()) return;      // too late: the launcher may be on it
					app.passage.aim(aim_card(shot));
					app.raise_next = app.dirty = true;
				});
			}
		} else raise_window();
		app.passage.asked(now_ms());
		app.weather_next = std::min(app.weather_next, now_ms());
		app.cal_next = std::min(app.cal_next, now_ms());
		app.news_next = std::min(app.news_next, now_ms());
		app.dirty = true;
		if (j["parameters"].is_object() && j["parameters"].contains("open") && j["parameters"]["open"].is_string()) test_open(j["parameters"]["open"].get<std::string>());
	} else if (event == "close") app.running = false;
}

}  // namespace

namespace {
/** Something on the screen in front moves (the home screen under Settings stays still). */
// The screen saver may come: the launcher in front, on any of its screens (Settings left open would otherwise stand still on the
// screen for hours), the setting on; not while a tile is being moved or the way of opening is being switched.
bool saver_allowed () {
	return app.front && app.tv_on && !app.home.lifting() && !app.home.arranging() && app.mode_busy.empty() && app.cfg.saverMinutes > 0;
}

void start_saver (double now) {
	sound::release();
	if (app.saver.on()) return;
	logf("screen saver: on");
	app.saver.start(now);
	app.wallpaper.set_saver(true, now);
	app.dirty = true;
}

// `at_once`: the launcher went to the back (LG's own screen saver, an app): gone with no animation, under whatever came
void end_saver (double now, bool at_once) {
	if (!app.saver.showing(now)) return;
	logf("screen saver: off%s", at_once ? " at once" : "");
	if (at_once) app.saver.stop(); else app.saver.wake(now);
	app.wallpaper.set_saver(false, now);
	app.home.mark_board();
	app.dirty = true;
}

/** The launcher is in front of a TV that is on: the time without a key counts towards switching it off. */
// (asked of the TV too, not only of the window: with an app in front that nobody touches, a film, this would switch the TV off)
bool idle_counts () { return app.front && app.tv_on && app.mode_busy.empty() && (app.over.empty() || app.over == RUN_ID); }

/** A minute's warning, then the TV goes off (data/idle_off.h). A key meanwhile takes the banner away. */
void idle_tick (double now) {
	const bool warned = app.idle_off.warning();
	const IdleOff::Step step = app.idle_off.tick(now, app.last_input, app.cfg.idleOffMinutes, idle_counts());
	if (step == IdleOff::Step::warn) {
		logf("idle for %d min: the TV goes off in a minute", app.cfg.idleOffMinutes);
		app.notices.show(NoticeKind::info, idle_title(), tr("Press OK to keep it on", "Чтобы не выключать, нажмите OK"), now, IdleOff::WARN_MS);
		app.dirty = true;
	} else if (step == IdleOff::Step::off) {
		run_background([] {
			logf("idle: switching the TV off: %s", hbc_exec(idle_off_command(), 10000).substr(0, 200).c_str());
			// by whether it is still on, not by the reply: a TV going off may cut the reply short
			std::this_thread::sleep_for(std::chrono::seconds(5));
			post_main([] { if (idle_counts()) notify(NoticeKind::error, tr("The TV did not switch off", "ТВ не выключился")); });
		});
	} else if (warned && !app.idle_off.warning()) {
		logf("idle: the TV stays on");
		app.notices.drop(idle_title(), now);
		app.dirty = true;
	}
}

// Any key, pointer move or click: while the screen saver shows, it only wakes it, and while the TV is about to switch off, it only
// keeps it on (true: used up).
bool saver_input (double now, int key = -1) {
	app.last_input = now;
	if (!app.saver.showing(now)) {
		if (!app.idle_off.warning()) return false;
		if (key >= 0) app.swallowed.insert(key);
		return true;
	}
	end_saver(now, false);
	if (app.cfg.navSound) sound::prepare();
	if (key >= 0) app.swallowed.insert(key);
	return true;
}

/** The screen saver changes by itself now (it zooms, comes or goes, or moves by the pixel shift). */
bool saver_moving (double now) {
	return app.saver.showing(now) && (!app.saver.still(now) || (app.home.pixel_shift() && saver_shifting(wall_ms())));
}

/** The plate over the screen saver: the time, the date, the weather now and the sleep timer, as the widgets look. */
void draw_saver_clock (const std::tm &lt, double now, long long wall, const gfx::GlassView &view) {
	SaverPlate p{lt, app.lang, app.h24, app.sleep_minutes, "", "", ""};
	p.wall = wall;
	p.shift = app.home.pixel_shift();
	if (app.cfg.weather.on && app.weather) {
		WeatherView w = weather_view(*app.weather, app.cfg.weather.unit, "", 0);
		p.weather_icon = w.icon; p.weather_temp = w.temp; p.weather_text = w.text;
	}
	draw_saver_plate(p, app.cfg, app.wallpaper, app.home.plates_for(app.wallpaper.glass().map, &SAVER_PLATE_AREA),
		app.home.plates_for(app.wallpaper.old_glass().map, &SAVER_PLATE_AREA), app.wallpaper.change(now), view, app.saver.progress(now));
}

/** Where the focus is on what is open now: the same before and after a key that moved nothing. */
std::string focus_mark () {
	if (auto menu = active_menu()) return "menu " + menu->focus_mark();
	std::string m = std::to_string((int)app.screen) + ' ';
	if (app.screen == App::Screen::settings) return m + app.settings.focus_mark();
	if (app.screen == App::Screen::picker) return m + app.picker.focus_mark();
	if (app.screen == App::Screen::gallery) return m + app.gallery.focus_mark();
	if (app.screen == App::Screen::home_method) return m + app.home_method.focus_mark();
	if (app.screen == App::Screen::phone) return m;
	return m + app.quick.focus_mark() + ' ' + app.home.focus_mark();
}

bool arrow_key (int sc) { return sc == SDL_SCANCODE_LEFT || sc == SDL_SCANCODE_RIGHT || sc == SDL_SCANCODE_UP || sc == SDL_SCANCODE_DOWN; }

/** Something moves on the screen that is open, but for the quick settings: what lies under the dialogs and the banners. */
bool under_moving (double now) {
	if (app.saver.animating(now)) return true;
	if (app.passage.moving(now)) return true;
	if (app.screen == App::Screen::settings) return app.settings.animating(now);
	if (app.screen == App::Screen::picker) return app.picker.animating(now);
	if (app.screen == App::Screen::gallery) return app.gallery.animating(now);
	if (app.screen == App::Screen::home_method) return app.home_method.animating(now);
	if (app.screen == App::Screen::phone) return false;
	return app.home.animating(now);
}

bool screen_moving (double now) {
	if (app.notices.animating(now)) return true;         // a banner comes, goes or moves, over any screen
	if (app.menu.animating(now) || app.running_menu.animating(now)) return true;      // over any screen (Restart the TV is asked over Settings)
	return under_moving(now) || (app.screen == App::Screen::home && app.quick.animating(now));
}
}  // namespace

// As LG Home (the Swap) the app manager wants the registration of a native Home of lifecycle v1, and only from LG Home's id,
// which is not this program's on the bus (its own id, its own permissions: the executable is a link to the installed one). As
// root, luna-send may act for an app (-a), so a luna-send kept running holds the registration and hands on its messages (as
// ecklf/lg-luma does on webOS 10/11). Without it Home still opens the launcher, but the app manager starts it afresh at each
// Home press. The helper ends with this process (PR_SET_PDEATHSIG); losing the registration later ends the launcher too, so
// that the app manager starts Home again.
FILE *home_reg = nullptr;           // the registration's messages (register_as_home)
pid_t home_reg_pid = -1;
bool home_reg_seen = false;         // a message of it has come

/** Starts the registration (the luna-send that holds it); its messages are read from home_reg. */
bool start_home_registration () {
	int out[2];
	if (pipe(out) != 0) { logf("home registration: no pipe"); return false; }
	pid_t parent = getpid();
	pid_t pid = fork();
	if (pid < 0) { logf("home registration: no fork"); close(out[0]); close(out[1]); return false; }
	if (pid == 0) {
		prctl(PR_SET_PDEATHSIG, SIGKILL);
		if (getppid() != parent) _exit(1);
		dup2(out[1], 1);
		close(out[0]);
		close(out[1]);
		execl("/usr/bin/luna-send", "luna-send", "-a", "com.webos.app.home", "-i", "luna://com.webos.applicationManager/registerNativeApp", "{}", (char *)nullptr);
		_exit(127);
	}
	close(out[1]);
	logf("home registration: luna-send %d", (int)pid);
	home_reg = fdopen(out[0], "r");
	home_reg_pid = pid;
	if (!home_reg) { close(out[0]); kill(pid, SIGKILL); waitpid(pid, nullptr, 0); return false; }
	return true;
}

/** One message of the registration ("" when it ended or was refused). */
std::string home_reg_message () {
	char line[4096];
	while (home_reg && fgets(line, sizeof line, home_reg)) {
		std::string m(line);
		size_t b = m.find('{');
		if (b == std::string::npos) continue;
		m = m.substr(b);
		json j = json::parse(m, nullptr, false);
		if (!j.is_object()) continue;
		if (j.value("returnValue", true) == false) { logf("home registration refused: %s", m.substr(0, 160).c_str()); return ""; }
		home_reg_seen = true;
		return m;
	}
	return "";
}

/** Started in the background as Home (preload): registered, and nothing shown until Home is really asked for (a relaunch that
 *  is not only {"keepAlive": true}). False when the registration ended first (the app manager closed it). */
bool wait_as_preloaded_home () {
	if (!start_home_registration()) return false;
	for (std::string m; !(m = home_reg_message()).empty(); ) {
		logf("lifecycle (preloaded): %s", m.substr(0, 160).c_str());
		json j = json::parse(m, nullptr, false);
		std::string event = j.value("event", j.value("message", std::string()));
		bool keep_alive = j["parameters"].is_object() && j["parameters"].value("keepAlive", false) == true;
		if (event == "relaunch" && !keep_alive) return true;
		if (event == "close") break;
	}
	logf("home registration ended while preloaded");
	return false;
}

void register_as_home () {
	if (!home_reg && !start_home_registration()) return;
	std::thread([f = home_reg, pid = home_reg_pid] {
		// registered once a message has come (a preloaded Home has had its first ones already)
		bool registered = home_reg_seen;
		for (std::string m; !(m = home_reg_message()).empty(); ) {
			registered = true;
			post_main([m] { lifecycle(m); });
		}
		fclose(f);
		kill(pid, SIGKILL);
		waitpid(pid, nullptr, 0);
		logf("home registration ended (was registered: %s)", registered ? "yes" : "no");
		if (registered) post_main([] { app.running = false; });     // lost: the app manager starts Home again
	}).detach();
}

// The window's events that go to the log: which of them come when an app opens and when the launcher is back depends on the TV
const std::pair<int, const char *> WINDOW_EVENTS[] = {{SDL_WINDOWEVENT_SHOWN, "shown"}, {SDL_WINDOWEVENT_HIDDEN, "hidden"},
	{SDL_WINDOWEVENT_MINIMIZED, "minimized"}, {SDL_WINDOWEVENT_RESTORED, "restored"},
	{SDL_WINDOWEVENT_FOCUS_GAINED, "focus gained"}, {SDL_WINDOWEVENT_FOCUS_LOST, "focus lost"}};

int main (int argc, char **argv) {
	// as LG Home it runs as root without the right to write the file of the ordinary start (another owner): a file of its own
	// (the native version in development beside the web one: logs of its own name)
	std::string log_name = std::string("/tmp/") + (std::string(APP_ID) == "tld.my.simplelauncher" ? "simplelauncher" : "simplelauncher-native");
	log_open((log_name + (argc > 1 && strstr(argv[1], "\":\"com.webos.app.home\"") ? "-home.log" : ".log")).c_str());
	logf("start, params %s", argc > 1 ? argv[1] : "-");
	// the package's folder: where the program really is (as LG Home it is started from / through a link to it), else the
	// folder it was started in
	char cwd[512] = ".";
	char exe[512];
	ssize_t n = readlink("/proc/self/exe", exe, sizeof exe - 1);
	if (n > 0) {
		exe[n] = 0;
		char *slash = strrchr(exe, '/');
		if (slash && slash != exe) { *slash = 0; snprintf(cwd, sizeof cwd, "%s", exe); }
	} else if (!getcwd(cwd, sizeof cwd)) snprintf(cwd, sizeof cwd, ".");
	set_package_dir(cwd);
	started_as = program_file();
	if (argc > 1) {
		// lifecycle v2 names the app in "appId"; v1 (the Swap's manifest) in "nid"
		json start = json::parse(argv[1], nullptr, false);
		for (const char *k : {"appId", "nid"})
			if (start.is_object() && start.contains(k) && start[k].is_string() && !start[k].get<std::string>().empty()) { RUN_ID = start[k].get<std::string>(); break; }
	}
	if (RUN_ID != APP_ID) logf("running as %s (installed as %s), from %s", RUN_ID.c_str(), APP_ID, cwd);
	AS_HOME = RUN_ID == "com.webos.app.home";
	// A start in the background ({"preload":"full"}) as Home: the TV's preload manager starts Home about 80 s into a full start,
	// so that LG Home is ready. LG Home stays out of sight; the launcher made its window and came in front of Live TV or an HDMI
	// input (the Swap, seen on webOS 10.3.2; issue 16). It registers as Home and waits, with no window, until Home is asked for.
	// (Ending at once instead made the preload manager start it again every 7 s.)
	if (AS_HOME && argc > 1 && strstr(argv[1], "\"preload\":")) {
		logf("started in the background (preload): no window until Home is asked for");
		if (!wait_as_preloaded_home()) return 0;
		logf("Home asked for: starting");
	}
	if (AS_HOME) {
		// SDL-webOS names its window from APPID (and WMCLASS): the compositor shows it as Home's. Before SDL and any thread.
		setenv("APPID", RUN_ID.c_str(), 1);
		setenv("SDL_VIDEO_WAYLAND_WMCLASS", RUN_ID.c_str(), 1);
	}
	make_dirs(DATA_DIR);
	icons::set_cache_dir(join_path(DATA_DIR, "icons"));
	pictures::set_dirs(join_path(DATA_DIR, "splashes"), "/tmp/" + std::string(APP_ID) + "-" + std::to_string(geteuid()));

	// Back is ours (it goes to the first tile); we register with the app manager ourselves, to get Home's relaunch with its params
	SDL_SetHint(SDL_HINT_WEBOS_ACCESS_POLICY_KEYS_BACK, "true");
	// The Home key too, while the launcher is in front. Where the TV itself takes the launcher for Home (chosen in Home Chooser, or
	// the Swap), it does not launch it again: it hands the key to the window, if the window asks for it. Where it does not (the
	// Home app way, the Helper, LG Home), it launches what is Home as ever, and the key comes here besides, which does no harm.
	// Always, and before the window is made: the TV reads what a window asks for only as it comes to the screen. Asked for some
	// seconds after the start, once the way was known, it did nothing until another app had been in front (webOS 10.3.2).
	SDL_SetHint(SDL_HINT_WEBOS_ACCESS_POLICY_KEYS_HOME, "true");
	SDL_SetHint(SDL_HINT_WEBOS_REGISTER_APP, "false");
	if (SDL_Init(SDL_INIT_VIDEO | SDL_INIT_EVENTS) != 0) { logf("SDL_Init: %s", SDL_GetError()); return 1; }
	SDL_GL_SetAttribute(SDL_GL_CONTEXT_PROFILE_MASK, SDL_GL_CONTEXT_PROFILE_ES);
	SDL_GL_SetAttribute(SDL_GL_CONTEXT_MAJOR_VERSION, 2);
	SDL_GL_SetAttribute(SDL_GL_CONTEXT_MINOR_VERSION, 0);
	SDL_GL_SetAttribute(SDL_GL_DOUBLEBUFFER, 1);
	// no depth nor stencil (SDL asks for 16 bits of depth by itself): nothing here uses them, and the first glass made of the screen
	// in the middle of a frame (a dialog, a banner, the screen saver's plate) made the driver keep a buffer for them for good
	SDL_GL_SetAttribute(SDL_GL_DEPTH_SIZE, 0);
	SDL_GL_SetAttribute(SDL_GL_STENCIL_SIZE, 0);
	app.win = SDL_CreateWindow("Simple launcher", SDL_WINDOWPOS_UNDEFINED, SDL_WINDOWPOS_UNDEFINED, 1920, 1080, SDL_WINDOW_FULLSCREEN | SDL_WINDOW_OPENGL);
	if (!app.win) { logf("window: %s", SDL_GetError()); return 1; }
	SDL_GLContext gl = SDL_GL_CreateContext(app.win);
	if (!gl) { logf("GL context: %s", SDL_GetError()); return 1; }
	SDL_GL_SetSwapInterval(1);
	int dw = 1920, dh = 1080, ww = 1920, wh = 1080;
	SDL_GL_GetDrawableSize(app.win, &dw, &dh);
	SDL_GetWindowSize(app.win, &ww, &wh);
	logf("window %dx%d, drawable %dx%d", ww, wh, dw, dh);
	int depth = -1, stencil = -1, samples = -1;
	SDL_GL_GetAttribute(SDL_GL_DEPTH_SIZE, &depth);
	SDL_GL_GetAttribute(SDL_GL_STENCIL_SIZE, &stencil);
	SDL_GL_GetAttribute(SDL_GL_MULTISAMPLESAMPLES, &samples);
	logf("window: depth %d, stencil %d, samples %d", depth, stencil, samples);
	if (!gfx::init(dw, dh)) return 1;
	SDL_StopTextInput();           // SDL starts with text input on, which would take the first OK
	text::init(join_path(cwd, "fonts"));
	// {"hinting":"light"} and the others: for comparing how the letters are fitted to the pixels on the TV
	if (argc > 1 && strstr(argv[1], "\"hinting\":\"")) {
		std::string mode(strstr(argv[1], "\"hinting\":\"") + 11);
		text::set_hinting(mode.substr(0, mode.find('"')));
	}

	apply_tv_zone();         // before any other thread starts (setenv is not thread-safe)
	unsigned wake = SDL_RegisterEvents(1);
	tasks_start(2, wake);
	if (AS_HOME) register_as_home();
	else luna_subscribe("luna://com.webos.applicationManager/registerApp", json({{"id", RUN_ID}}).dump(), lifecycle);

	http_init();
	// the cards are kept as a picture: new glass (Frost changed) draws them again, or they would show the step before
	pictures::on_kept = [] { if (app.passage.away()) { app.passage.aim(aim_card()); app.dirty = true; } };
	app.wallpaper.on_glass = [] { app.home.mark_board(); app.dirty = true; };
	app.wallpaper.on_failed = [] (const std::string &path, const Wallpaper::Problem &p) {
		// once after a choice: not at every start, nor at each turn of a slideshow
		if (!app.wallpaper_chosen) return;
		app.wallpaper_chosen = false;
		using Problem = Wallpaper::Problem;
		std::string why = p.kind == Problem::file ? fmt(tr("The picture is {0} MB; the limit is {1} MB", "Картинка весит {0} МБ, предел — {1} МБ"), {fmt_mb(p.is), std::to_string(p.most >> 20)})
			: p.kind == Problem::pixels ? fmt(tr("The picture has {0} MP; the limit is {1} MP", "В картинке {0} Мп, предел — {1} Мп"), {std::to_string((p.is + 500000) / 1000000), std::to_string(p.most / 1000000)})
			: p.kind == Problem::format ? tr("The TV could not open the picture. Use JPG or PNG", "ТВ не смог открыть картинку. Подойдут JPG и PNG") : tr("The picture cannot be read", "Картинку не удалось прочитать");
		notify(NoticeKind::error, tr("Could not show the picture", "Не удалось показать картинку"), base_name(path) + ". " + why);
	};
	// the collection is set up before the settings are read: they say which of its pictures to download (what a restart left)
	app.collection.set_data_dir(DATA_DIR);
	set_calendar_dir(DATA_DIR);
	// a picture of the collection came: the wallpaper takes it in (a slideshow grows as they come)
	app.collection.on_arrived = [] (const std::string &path) {
		app.wallpaper.files_changed(path);
		app.dirty = true;
		// just installed: said once, as the first photo comes (the TV's language is known by then), that more are on their way
		int coming = app.collection.missing();
		if (!app.first_start || coming == 0) return;
		app.first_start = false;
		notify(NoticeKind::download, fmt(tr("The wallpaper downloads in the background: {0}", "Обои скачиваются в фоне: {0}"),
			count(coming, "picture", "pictures", "картинка", "картинки", "картинок")));
	};
	app.collection.on_no_room = [] {
		notify(NoticeKind::error, tr("Not enough room on the TV for the wallpaper collection", "На ТВ не хватает места для обоев из коллекции"));
		app.dirty = true;
	};
	load_config();
	if (!app.cfg.pointer) apply_pointer();
	forget_splash();
	load_weather();
	load_banners();
	load_calendar();
	load_news_and_quote();
	app.home.on_activate = on_activate;
	setup_settings();
	setup_gallery_and_menu();
	setup_running_apps();
	setup_home_method();
	setup_quick();
	setup_sleep_timer();
	app.sleep_at = now_ms() + 2000;          // after the start's own work
	{
		std::string raw;
		json info = read_file(join_path(cwd, "appinfo.json"), raw) ? json::parse(raw, nullptr, false) : json();
		app.version = info.is_object() ? info.value("version", std::string()) : "";
		// the first look for a new version a little after the start, when the network is up
		if (app.cfg.checkUpdates) app.update_next = now_ms() + 20000;
	}
	app.home.set_wallpaper(&app.wallpaper);
	app.apps = with_links(cached_apps(join_path(DATA_DIR, "apps.json")), app.cfg.links);
	rebuild_items();
	ask_tv();
	refresh_apps();
	// While the official way is on, its copy on the TV is brought up to this version's and the last input checked
	// (tools/defaulthome.sh refresh): once at each start, a few seconds in, so an update needs nothing more
	bool wipe = app.cfg.wipeOnUninstall;
	run_background([wipe] {
		std::this_thread::sleep_for(std::chrono::seconds(3));
		bool ok = false;
		// first what the web version (1.x) left on the TV, after the update from it (tools/migrate.sh; nothing once it is done)
		std::string moved = hbc_exec(migrate_command(APP_ID), 60000, &ok);
		while (!moved.empty() && isspace((unsigned char)moved.back())) moved.pop_back();
		if (ok && !moved.empty()) logf("from the web version: %s", moved.c_str());
		std::string out = hbc_exec(refresh_command(APP_ID), 15000, &ok);
		while (!out.empty() && isspace((unsigned char)out.back())) out.pop_back();
		logf("defaulthome refresh: %s", ok ? out.c_str() : "the Homebrew Channel did not answer");
		bool on = ok && out.size() >= 2 && out.compare(out.size() - 2, 2, "ok") == 0;
		post_main([on] { app.default_home = on; });
		// the Swap's copy too, while it is on (takeover.sh refresh)
		std::string t = hbc_exec(takeover_refresh_command(APP_ID), 15000, &ok);
		while (!t.empty() && isspace((unsigned char)t.back())) t.pop_back();
		logf("takeover refresh: %s", ok ? t.c_str() : "the Homebrew Channel did not answer");
		// and the helper's, while it is on (helper.sh refresh: "off" when it is not)
		std::string h = hbc_exec(helper_refresh_command(APP_ID), 20000, &ok);
		while (!h.empty() && isspace((unsigned char)h.back())) h.pop_back();
		logf("helper refresh: %s", ok ? h.c_str() : "the Homebrew Channel did not answer");
		bool helper = ok && h.size() >= 2 && h.compare(h.size() - 2, 2, "ok") == 0;
		// the check for an uninstall, in step with the ways that are on and the setting (also after an update from an older version)
		std::string g = hbc_exec(guard_sync_command(APP_ID, wipe), 15000, &ok);
		while (!g.empty() && isspace((unsigned char)g.back())) g.pop_back();
		logf("guard sync: %s", ok ? g.c_str() : "the Homebrew Channel did not answer");
		post_main([helper] { app.helper_on = helper; app.helper_known = true; if (helper) mark_alive(); if ((helper || AS_HOME) && app.front) app.name_at = now_ms(); });
		// does the TV need a restart for its start-up rules (the red notice on the home screen)
		bool root = false;
		std::string why;
		auto info = read_home_mode(APP_ID, &root, &why);
		post_main([info, root, why] {
			if (app.root == Root::unknown) {
				app.root = root ? Root::yes : Root::no;
				app.root_detail = why;
			}
			if (info) { take_mode(info); show_restart(); }
		});
	});
	// When the last app closes, the TV opens its "last input" through LG Home's own handler (last_input_handler), which opens
	// LG Home whatever the Home app is (seen on webOS 10.3.2 after closing YouTube). While the official way is on, LG Home
	// coming in front just after another app, and not opened from the launcher's tile, brings the launcher back in front.
	luna_subscribe("luna://com.webos.applicationManager/getForegroundAppInfo", "{\"subscribe\":true}", [] (const std::string &r) {
		json j = json::parse(r, nullptr, false);
		if (!j.is_object() || !j.contains("appId") || !j["appId"].is_string()) return;
		std::string id = j["appId"].get<std::string>();
		std::string before = app.front_app;
		app.over = id;
		if (!id.empty()) app.front_app = id;
		// (LG Home coming up by itself is not where the user was, and the TV's settings lie over the app)
		if (!id.empty() && id != RUN_ID && !opens_over(id) && (id != "com.webos.app.home" || (app.lg_home_by_us >= 0 && now_ms() - app.lg_home_by_us < 10000))) {
			app.behind = id;
			// opened from its tile, with a button of the remote or by voice: its picture, should it close by itself
			if (has_tile(id)) pictures::want(id);
			if (app.passage.away()) { app.passage.aim(aim_card()); app.dirty = true; }
		}
		if (id != "com.webos.app.home" || !app.default_home) return;
		bool ours = app.lg_home_by_us >= 0 && now_ms() - app.lg_home_by_us < 10000;
		bool after_app = !before.empty() && before != RUN_ID && before != "com.webos.app.home";
		logf("front: LG Home after %s%s", before.empty() ? "nothing" : before.c_str(), ours ? " (opened from the tile)" : "");
		if (!ours && after_app) launch_app(RUN_ID);
	});

	// Off by the remote with the launcher in front, the TV keeps it running in standby: that time does not count
	luna_subscribe("luna://com.webos.service.tvpower/power/getPowerState", "{\"subscribe\":true}", [] (const std::string &r) {
		json j = json::parse(r, nullptr, false);
		if (!j.is_object() || !j.contains("state") || !j["state"].is_string()) return;
		std::string state = j["state"].get<std::string>();
		bool on = state == "Active" || state.rfind("Screen", 0) == 0;
		if (on != app.tv_on) logf("power: %s", state.c_str());
		if (on && !app.tv_on) { app.last_input = now_ms(); app.last_minute = -1; app.dirty = true; }
		app.tv_on = on;
		// switched off with an app open: the TV may come on with the launcher, which does not come back from that app then
		if (!on) {
			app.behind.clear();
			if (app.passage.away()) { app.passage.aim(aim_card()); app.dirty = true; }
		}
	});

	if (argc > 1 && strstr(argv[1], "\"open\":\"")) {
		std::string what(strstr(argv[1], "\"open\":\"") + 8);
		test_open(what.substr(0, what.find('"')));
	}

	// For measuring, with no remote: {"demo":"row"} walks right along the row and back, a step every 150 ms; {"demo":"cal"} goes
	// up onto the weather, across to the calendar, up to its head and into the month, back to the day and the row, 900 ms a key.
	bool demo_cal = argc > 1 && strstr(argv[1], "\"demo\":\"cal\"");
	bool demo = demo_cal || (argc > 1 && strstr(argv[1], "\"demo\":\"row\""));
	std::vector<int> demo_keys;
	if (demo_cal) {
		demo_keys = {SDL_SCANCODE_UP};
		for (int i = 0; i < 7; i++) demo_keys.push_back(SDL_SCANCODE_RIGHT);
		for (int k : {SDL_SCANCODE_UP, SDL_SCANCODE_UP, SDL_SCANCODE_RIGHT, SDL_SCANCODE_LEFT, SDL_SCANCODE_DOWN, SDL_SCANCODE_DOWN, SDL_SCANCODE_WEBOS_BACK}) demo_keys.push_back(k);
	} else
		for (int i = 0; i < 30; i++) demo_keys.push_back(i < 15 ? SDL_SCANCODE_RIGHT : SDL_SCANCODE_LEFT);
	const double demo_gap = demo_cal ? 900 : 150;
	size_t demo_step = 0;
	double demo_next = now_ms() + 3000;
	double first_frame = -1;
	// the frame after a movement ends is drawn too, before any sleep: the last one drawn while it moved is a step short of its end
	// (Settings back from its peek kept the home screen under it until the next key)
	bool was_moving = false;
	while (app.running) {
		double now = now_ms();
		bool moving = screen_moving(now) | app.wallpaper.update(now);
		std::time_t tt = std::time(nullptr);
		std::tm lt;
		localtime_r(&tt, &lt);
		// (under an app too: the way back into its tile starts from this picture. Not in standby: made again as the TV comes on)
		if (lt.tm_min != app.last_minute && app.tv_on) { app.last_minute = lt.tm_min; app.dirty = true; app.home.mark_board(); show_sleep(); apply_dim(); app.collection.tick(); }
		weather_tick(now);
		calendar_tick(now);
		news_tick(now);
		quote_tick(now);
		if (app.home.tick(now)) app.dirty = true;
		if (app.raise_at >= 0 && now >= app.raise_at) { logf("the app's last screen is late: not waited for"); raise_window(); }
		if (app.sleep_at >= 0 && now >= app.sleep_at) { app.sleep_at = -1; sync_idle_apps(); if (app.front) refresh_sleep(); }
		if (app.icons_at >= 0 && now >= app.icons_at) { app.icons_at = -1; refresh_icons(); }
		if (app.pictures_at >= 0 && now >= app.pictures_at) {
			app.pictures_at = -1;
			std::vector<std::string> ids;
			for (auto &a : shown_apps()) ids.push_back(a.bookmark() ? a.appId : a.id);
			for (auto &in : shown_inputs()) ids.push_back(in.appId);
			pictures::prepare(ids);
		}
		// back in front, and the card is in its tile: the app's picture has done its work
		// the glass for the Frost steps beside the one in use: only while the remote is on that row
		if (app.screen == App::Screen::settings && app.cfg.glass && app.settings.on_row("frost")) app.wallpaper.prepare_frost();
		else app.wallpaper.drop_frost();
		if (app.over == RUN_ID && !app.passage.away() && !app.passage.card_out(now)) pictures::drop();
		if (app.passage.tick(now)) { logf("the screen comes back by itself"); app.dirty = true; }
		if (app.screen == App::Screen::settings && app.settings.tick(now)) app.dirty = true;
		phone_tick(now);
		if (app.update_next >= 0 && now >= app.update_next && !app.update_busy) check_update();
		if (app.name_at >= 0 && now >= app.name_at) {
			// the Swap or the Helper on, and the launcher in front: Home is the TV's last input now, so a full start opens Home, as it
			// opens an input that was the last thing on the screen (tools/lastinput.sh). Home and not the launcher's own id: started
			// as the last input at a full start, the native launcher never ran and the TV kept a black screen with it "in front",
			// every later launch waiting behind it (seen on webOS 10.3.2). Home is the launcher with the Swap, and LG Home that the
			// helper replaces at once with the Helper.
			app.name_at = -1;
			if (app.front && (AS_HOME || app.helper_on)) run_background([] { hbc_exec(name_last_input_command(APP_ID, "com.webos.app.home"), 10000); });
		}

		// the screen saver after the time set without a key
		double saver_due = saver_allowed() && !app.saver.showing(now) ? app.last_input + app.cfg.saverMinutes * 60000.0 : -1;
		if (saver_due >= 0 && now >= saver_due) { start_saver(now); moving = true; saver_due = -1; }
		idle_tick(now);
		const double idle_due = app.idle_off.next(app.last_input, app.cfg.idleOffMinutes, idle_counts());
		const bool watched = mode_watched();
		if (watched) watch_mode(now);
		// sleep until an event, the next minute or the next slideshow step; while something moves, no sleep (vsync paces it)
		SDL_Event ev;
		int timeout = 0;
		// the screen saver's slow drift: about 30 frames a second is enough (a fraction of a pixel each), as its picture changes too
		bool drifting = saver_moving(now) && !app.saver.animating(now);
		if (drifting) timeout = 33;
		else if (!moving && !app.dirty && !was_moving) {
			double until = (60 - lt.tm_sec) * 1000.0;
			double wall = app.wallpaper.next_event(now);
			if (wall >= 0) until = std::min(until, wall + 1);
			if (cards_seen() && app.cfg.weather.on && !app.weather_busy) until = std::min(until, std::max(1.0, app.weather_next - now));
			if (cards_seen() && app.cfg.calendar.on && !app.cal_busy) until = std::min(until, std::max(1.0, app.cal_next - now));
			if (words_seen() && app.cfg.news.on && !app.news_busy) until = std::min(until, std::max(1.0, app.news_next - now));
			if (words_seen() && app.cfg.quote.on && !app.quote_busy) until = std::min(until, std::max(1.0, app.quote_next - now));
			if (app.update_next >= 0 && !app.update_busy) until = std::min(until, std::max(1.0, app.update_next - now));
			double page = app.home.next_event(now);
			if (page >= 0) until = std::min(until, page + 1);
			double banner = app.notices.next_event(now);
			if (banner >= 0) until = std::min(until, banner + 1);
			double passage = app.passage.next_event(now);
			if (passage >= 0) until = std::min(until, passage + 1);
			for (double at : {app.raise_at, app.pictures_at, app.icons_at, app.sleep_at}) if (at >= 0) until = std::min(until, std::max(1.0, at - now + 1));
			for (double t : {app.screen == App::Screen::settings ? app.settings.next_event(now) : -1.0, app.name_at >= 0 ? std::max(0.0, app.name_at - now) : -1.0,
					app.screen == App::Screen::phone ? std::max(0.0, app.phone_checked + 1000 - now) : -1.0})
				if (t >= 0) until = std::min(until, t + 1);
			if (demo && demo_step < demo_keys.size()) until = std::min(until, std::max(1.0, demo_next - now));
			if (!test_keys.empty()) until = std::min(until, std::max(1.0, test_keys.front().first - now));
			if (watched && !app.mode_asking) until = std::min(until, std::max(1.0, app.mode_watch - now + 1));
			for (double at : {saver_due, idle_due}) if (at >= 0) until = std::min(until, std::max(1.0, at - now + 1));
			timeout = (int)std::max(1.0, std::min(until, 60000.0));
		}
		while (!test_keys.empty() && test_keys.front().first <= now_ms()) { SDL_PushEvent(&test_keys.front().second); test_keys.pop_front(); }
		bool got = timeout > 0 ? SDL_WaitEventTimeout(&ev, timeout) : SDL_PollEvent(&ev);
		while (got) {
			now = now_ms();
			float sx = 1920.f / ww, sy = 1080.f / wh;
			if (pointer_off_event(ev, now)) { got = SDL_PollEvent(&ev); continue; }
			switch (ev.type) {
				case SDL_QUIT: app.running = false; break;
				case SDL_KEYDOWN: {
					// a key here: the launcher is in front, whatever was asked for
					app.passage.back(now);
					if (app.swallowed.count(ev.key.keysym.scancode) && ev.key.repeat) break;     // held from waking the saver
					if (saver_input(now, ev.key.keysym.scancode)) break;
					if (ev.key.keysym.scancode == SDL_SCANCODE_WEBOS_HOME) {
						// the Home key while the launcher is in front (asked for before the window was made): back to the home screen
						if (!ev.key.repeat) { app.home.end_arrange(now, true); app.menu.close(); app.quick.close(now); close_screens(); app.home.wake(); }
						app.dirty = true;
						break;
					}
					// an arrow in a dialog or in the quick settings moves only their own focus: nothing under them changes. On the home screen
					// too: what it moves there is seen by itself (under_moving, board_needed)
					(arrow_key(ev.key.keysym.scancode) && (active_menu() || app.screen == App::Screen::home) ? app.over_dirty : app.dirty) = true;
					bool ticks = app.cfg.navSound && arrow_key(ev.key.keysym.scancode);
					std::string focus = ticks ? focus_mark() : std::string();
					if (auto menu = active_menu()) menu->key_down(ev.key.keysym.scancode, ev.key.repeat != 0, now);      // over any screen
					else if (app.screen == App::Screen::home_method) app.home_method.key_down(ev.key.keysym.scancode, now);
					else if (app.screen == App::Screen::phone) app.phone_screen.key_down(ev.key.keysym.scancode);
					else if (app.quick.is_open()) app.quick.key_down(ev.key.keysym.scancode, ev.key.repeat != 0, now);
					else if (app.screen == App::Screen::gallery) app.gallery.key_down(ev.key.keysym.scancode, now);
					else if (app.screen == App::Screen::settings) app.settings.key_down(ev.key.keysym.scancode, ev.key.repeat != 0, now);
					else if (app.screen == App::Screen::picker) app.picker.key_down(ev.key.keysym.scancode, ev.key.repeat != 0, now);
					else app.home.key(ev.key.keysym.scancode, ev.key.repeat != 0, now);
					if (ticks && focus_mark() != focus) sound::tick();
					else if (ticks) sound::prepare();
					break;
				}
				case SDL_KEYUP:
					if (app.swallowed.erase(ev.key.keysym.scancode)) break;
					if (auto menu = active_menu()) { if (menu->key_up(ev.key.keysym.scancode, now)) app.dirty = true; }
					else if (app.quick.is_open()) { if (app.quick.key_up(ev.key.keysym.scancode, now)) app.dirty = true; }
					else if (app.screen == App::Screen::settings) { if (app.settings.key_up(ev.key.keysym.scancode, now)) app.dirty = true; }
					else if (app.screen == App::Screen::home && app.home.key_up(ev.key.keysym.scancode, now)) app.dirty = true;
					break;
				case SDL_TEXTINPUT:
					app.last_input = now;
					if (app.screen == App::Screen::picker) { app.picker.text_input(ev.text.text); app.dirty = true; }
					break;
				case SDL_TEXTEDITING:
					logf("text editing: \"%s\"", ev.edit.text);
					break;
				case SDL_MOUSEMOTION: {
					if (saver_input(now)) break;
					float x = ev.motion.x * sx, y = ev.motion.y * sy;
					if (auto menu = active_menu()) menu->pointer(x, y, now);
					else if (app.screen == App::Screen::settings) app.settings.pointer(x, y, now);
					else if (app.screen == App::Screen::home_method) app.home_method.pointer(x, y, now);
					else if (app.screen == App::Screen::home && !app.quick.is_open()) app.home.pointer(x, y, now);
					app.dirty = true;
					break;
				}
				case SDL_MOUSEBUTTONDOWN: {
					if (saver_input(now)) break;
					if (ev.button.button != SDL_BUTTON_LEFT) break;
					app.passage.back(now);
					float x = ev.button.x * sx, y = ev.button.y * sy;
					if (auto menu = active_menu()) menu->click(x, y, now);
					else if (app.screen == App::Screen::settings) app.settings.click(x, y, now);
					else if (app.screen == App::Screen::home_method) app.home_method.click(x, y, now);
					else if (app.screen == App::Screen::home && !app.quick.is_open()) app.home.click(x, y, now);
					app.dirty = true;
					break;
				}
				case SDL_MOUSEBUTTONUP: {
					if (ev.button.button != SDL_BUTTON_LEFT) break;
					float x = ev.button.x * sx, y = ev.button.y * sy;
					if (app.screen != App::Screen::home) break;
					if (active_menu() || app.quick.is_open()) app.home.pointer_left();       // a hold started on the row ends unused
					else if (app.home.release(x, y, now)) app.dirty = true;
					break;
				}
				case SDL_MOUSEWHEEL:
					if (saver_input(now)) break;
					if (auto menu = active_menu()) { menu->wheel(ev.wheel.y, now); app.dirty = true; break; }
					if (app.screen == App::Screen::settings) app.settings.wheel(ev.wheel.y, now);
					else if (app.screen == App::Screen::home) app.home.wheel(ev.wheel.y, now);
					app.dirty = true;
					break;
				case SDL_WINDOWEVENT:
					for (auto &e : WINDOW_EVENTS) if (e.first == ev.window.event) logf("window: %s", e.second);
					if (ev.window.event == SDL_WINDOWEVENT_MINIMIZED || ev.window.event == SDL_WINDOWEVENT_HIDDEN) app.passage.hide(aim_card());
					else if (ev.window.event == SDL_WINDOWEVENT_FOCUS_LOST) app.passage.cover();
					else if (ev.window.event == SDL_WINDOWEVENT_RESTORED || ev.window.event == SDL_WINDOWEVENT_SHOWN || ev.window.event == SDL_WINDOWEVENT_FOCUS_GAINED) {
						app.raise_at = -1;
						app.raise_next = false;
						const bool card = app.passage.open(now) > 0;
						if (app.passage.back(now)) logf("back: %s", card ? ("into the tile of " + app.behind).c_str() : "from black");
						// no app is over the launcher now: the window also goes away when the TV is switched off, and that is no way back
						// from the app that was open last
						app.behind.clear();
					}
					// In front or not: by the focus, and by the window going away and coming back, as the TV does not always say both. Started
					// on waking up it never got the focus, so it did not lose it either under an app, and its screen saver ran there (webOS 11.2)
					if (ev.window.event == SDL_WINDOWEVENT_FOCUS_GAINED || ev.window.event == SDL_WINDOWEVENT_SHOWN || ev.window.event == SDL_WINDOWEVENT_RESTORED) {
						if (!app.front) { mark_alive(); if (AS_HOME || app.helper_on) app.name_at = now + 3000; }
						if (!app.front && updated_on_disk()) {
							start_again_updated();
						}
						// the apps and inputs again: the TV adds an app of its own for a device switched on over HDMI (its CEC
						// name, e.g. com.webos.app.hdmi2 "Xiaomi OTT") and takes it away when the device goes
						if (!app.front) refresh_apps();
						// and their icons, once an hour at most: an app may have been updated while the launcher stayed loaded
						if (!app.front && app.icons_at < 0 && now - app.icons_checked > 3600000) app.icons_at = now;
						if (!app.front) { app.last_input = now; app.sleep_at = now + 1000; }
						app.front = true;
						if (app.cfg.navSound) sound::prepare();
						if (!app.cfg.pointer) hide_pointer();      // the app before may have left it up
						app.home.set_front(true);
						app.wallpaper.set_paused(false, now);
					} else if (ev.window.event == SDL_WINDOWEVENT_FOCUS_LOST || ev.window.event == SDL_WINDOWEVENT_HIDDEN || ev.window.event == SDL_WINDOWEVENT_MINIMIZED) {
						app.front = false;
						sound::release();
						end_saver(now, true);
						app.home.set_front(false);
						app.home.end_arrange(now, false);      // what was in hand goes back; what was put down stays
						app.wallpaper.set_paused(true, now);
						app.home.pointer_left();
						if (ev.window.event == SDL_WINDOWEVENT_HIDDEN) close_screens();
					}
					app.dirty = true;
					break;
				default: break;
			}
			got = SDL_PollEvent(&ev);
		}
		if (demo && now_ms() >= demo_next && demo_step < demo_keys.size()) {
			app.home.key(demo_keys[demo_step++], false, now_ms());
			demo_next = now_ms() + demo_gap;
			app.dirty = true;
		}
		if (run_main_posted()) app.dirty = true;
		// (one frame more as it stops, at its place)
		static bool saver_moved = false;
		const bool saver_moves = saver_moving(now_ms());
		if (saver_moves || saver_moved) app.dirty = true;
		saver_moved = saver_moves;
		// an icon or glyph arrived: the board (kept as a picture) is drawn again too, or what is on the cards (the calendar's
		// arrows) would show only at its next change
		if (icons::upload_ready()) { app.dirty = true; app.home.mark_board(); }
		now = now_ms();
		offer_banner();
		const bool wall_moving = app.wallpaper.update(now);
		moving = screen_moving(now) || wall_moving;
		bool ended = was_moving && !moving;
		was_moving = moving;
		if (!app.dirty && !app.over_dirty && !moving && !ended) continue;
		// what is under a dialog or a banner may look different in this frame: anything but their own motion
		static bool under_moved = false;
		const bool under_moves = wall_moving || under_moving(now);
		bool under_changed = app.dirty || under_moves || under_moved;
		under_moved = under_moves;
		bool board_drawn = false;
		// A dialog comes or goes, or a banner, over a screen kept as one picture (`still`, below): what changed on it meanwhile (the timer
		// just set, on the clock) waits those 0.2 s. Made anew half-way, the cards held the dialog up by 40-60 ms
		static std::unique_ptr<Target> still;
		static bool have_still = false;
		static App::Screen still_of = App::Screen::home;
		const bool frozen = have_still && still_of == app.screen && !under_moves && !app.saver.showing(now)
			&& (app.menu.sliding(now) || app.running_menu.sliding(now) || app.notices.animating(now));
		if (frozen && under_changed) { under_changed = false; under_moved = true; }
		app.dirty = app.over_dirty = false;

		// The wallpaper and the board go into a picture of their own, made again only when something on them changed or moves;
		// a frame is then that picture, the app row and what is over them. When the wallpaper changes, the board is drawn once for
		// the new picture and the two pictures cross-fade (1.4 s, as the wallpaper's own fade), instead of drawing it all every frame.
		double t0 = now_ms();
		static std::unique_ptr<Target> board, old_board;
		static bool have_board = false, have_flat = false;
		static double changed_at = -1e9, seen_shown = -1;
		const double FADE_MS = 1400;
		// the screen saver: the wallpaper drawn live (it zooms), what was over it from a picture of its own (see-through round it),
		// fading. The home screen alone goes in parts (its cards in the picture, the row drawn live as it sinks); any other screen, or
		// a menu or the quick settings open over the home screen, goes whole, as one picture (`whole`, decided as it starts: nothing
		// on the screen changes under it)
		static std::unique_ptr<Target> cards;
		static bool have_cards = false, whole = false;
		// (the board is not drawn meanwhile: its picture is lent for that)
		if (!board && !cards) board = gfx::make_target();
		bool targets = board || cards;
		bool saver = targets && app.saver.showing(now);
		if (saver && !cards) { cards = std::move(board); have_cards = have_board = false; }
		if (!saver && cards) { board = std::move(cards); have_cards = have_board = false; }
		// Settings and the screens opened from it cover the whole screen, 90 % opaque (SCREEN_OPACITY), over the wallpaper alone;
		// the home screen is drawn only while Settings steps aside to show a change on it (its peek)
		float peek = app.screen == App::Screen::settings ? app.settings.peek(now) : 0;
		bool on_home = app.screen == App::Screen::home || peek > 0;
		// the pictures of the board cross-fade when the wallpaper changes, and the wallpaper is then drawn as if its change were
		// over; drawn alone (behind Settings, under the screen saver) it cross-fades itself (behind Settings it changed at once)
		app.wallpaper.set_settled(targets && on_home && !saver);
		if (targets && app.wallpaper.shown_at() != seen_shown) {
			seen_shown = app.wallpaper.shown_at();
			// the second picture is there for the cross-fade alone (8 MB of video memory); without room for it the change is at once
			if (have_board && on_home && !saver) {
				if (!old_board) old_board = gfx::make_target();
				if (old_board) { std::swap(board, old_board); changed_at = now; }
			}
			have_board = false;
		}
		// what is drawn over the wallpaper, as on the screen (the overlays of the screen open, and the menu over any screen)
		auto draw_screen = [&] () {
			if (on_home) {
				app.home.draw_board(now, lt);
				app.home.draw_live(now, lt);
				app.home.draw_row(now);
				app.home.draw_overlay(now);
			}
			if (app.screen == App::Screen::settings) app.settings.draw(now);
			else if (app.screen == App::Screen::picker) app.picker.draw(now);
			else if (app.screen == App::Screen::gallery) app.gallery.draw(now);
			else if (app.screen == App::Screen::home_method) app.home_method.draw(now);
			else if (app.screen == App::Screen::phone) app.phone_screen.draw();
			if (app.screen == App::Screen::home) { app.quick.draw(app.cfg.theme, now); app.quick.draw_list(app.cfg.theme, now); }
			app.running_menu.draw(app.cfg.theme, now);
			app.menu.draw(app.cfg.theme, now);
		};
		float saver_fade = 0;
		if (saver) {
			if (!have_cards) whole = app.screen != App::Screen::home || app.menu.showing(now) || app.running_menu.showing(now) || app.quick.is_open();
			saver_fade = whole ? app.saver.row(now) : app.saver.cards(now);
			if (saver_fade < 1 && (!have_cards || (!whole && app.home.board_needed(now)))) {
				gfx::begin_frame({0, 0, 0, 0}, cards.get());
				if (whole) draw_screen();
				else {
					app.home.draw_board(now, lt);
					app.home.draw_live(now, lt);
				}
				have_cards = true;
				have_board = false;
			}
		} else if (on_home && targets && (!have_board || (app.home.board_needed(now) && !app.passage.moving(now) && !frozen))) {
			// (not while an app opens or goes back into its tile: drawing all the cards took 30-180 ms of a frame there. The picture is
			// at most a minute old, and it is made again right after)
			gfx::begin_frame(theme_named(app.cfg.theme).bg, board.get());
			app.wallpaper.draw(now);
			app.home.draw_board(now, lt);
			have_board = true;
			have_flat = false;
			under_changed = board_drawn = true;
		}
		// an app goes back into its tile: the home screen under it (the cards and the row) is one picture, made as Home is pressed,
		// before the window comes to the front. All its layers drawn anew under a card as large as the screen took the GPU more
		// than a frame (seen on webOS 10.3.2: every third one late)
		static std::unique_ptr<Target> flat;
		const float card_open = app.passage.open(now);
		const bool flying = targets && have_board && on_home && !saver && app.screen == App::Screen::home && card_open > 0
			&& (app.passage.moving(now) || app.passage.next_event(now) >= 0) && !(old_board && now - changed_at < FADE_MS);
		static bool flat_off = false;      // something on the home screen moves meanwhile (a key): drawn live to the end of the way
		if (!flying) { flat.reset(); have_flat = flat_off = false; }
		else if (app.home.animating(now)) { have_flat = false; flat_off = app.passage.moving(now); }
		else if (!have_flat && !flat_off) {
			if (!flat) flat = gfx::make_target();
			if (flat) {
				gfx::begin_frame(theme_named(app.cfg.theme).bg, flat.get());
				gfx::image(*board->tex, {0, 0, 1920, 1080});
				app.home.draw_live(now, lt);
				app.home.draw_row(now);
				app.home.draw_overlay(now);
				gfx::flush();
				have_flat = true;
			}
		}
		bool card_out = app.passage.card_out(now);
		if (!card_out) app.home.set_open("");
		const double f = (now - changed_at) / FADE_MS;
		float saver_x = 0, saver_y = 0, saver_k = 1;
		const long long wall = wall_ms();
		Saver::Shift shift;
		shift.on = app.home.pixel_shift();
		if (shift.on) saver_shift(wall, shift.left, shift.up);
		if (saver) app.saver.view(now, saver_x, saver_y, saver_k, shift);
		// everything under the quick settings, the dialogs, the lists and the banners
		auto draw_under = [&] () {
			gfx::set_view(app.passage.view(now));
			if (saver) {
				gfx::set_grow(saver_x, saver_y, saver_k);
				app.wallpaper.draw(now, 1 - app.saver.progress(now), app.saver.smooth(now, shift));
				gfx::set_grow(0, 0, 1);
				if (saver_fade < 1) gfx::layer(*cards->tex, {0, 0, 1920, 1080}, 1 - saver_fade);
				draw_saver_clock(lt, now, wall, {saver_x, saver_y, saver_k, app.saver.progress(now)});
				float r = app.saver.row(now);
				if (!whole && r < 1) {
					gfx::set_shift(0, Saver::ROW_SINK * r);
					gfx::set_outer_alpha(1 - r);
					app.home.draw_row(now);
					app.home.draw_overlay(now);
					gfx::set_shift(0, 0);
					gfx::set_outer_alpha(1);
				}
				return;
			}
			if (!on_home) app.wallpaper.draw(now);
			else if (have_flat) {
				// (the darkness over it too, in the same go. Under a card that covers the screen too: first used as the card began to
				// move, it held that frame up by 80-125 ms on the TV)
				const float lit = 1 - app.passage.veil(now);
				gfx::image(*flat->tex, {0, 0, 1920, 1080}, 1, 0, {lit, lit, lit, 1});
			} else {
				if (!targets) { app.wallpaper.draw(now); app.home.draw_board(now, lt); }
				else if (f < 1 && old_board) {
					gfx::image(*old_board->tex, {0, 0, 1920, 1080});
					gfx::image(*board->tex, {0, 0, 1920, 1080}, (float)ease(Ease::ease_in_out, f));
				} else gfx::image(*board->tex, {0, 0, 1920, 1080});
				app.home.draw_live(now, lt);
				app.home.draw_row(now);
				app.home.draw_overlay(now);
			}
			if (app.screen == App::Screen::settings) app.settings.draw(now);      // fades itself, all but the changed row, while it peeks
			else if (app.screen == App::Screen::picker) app.picker.draw(now);
			else if (app.screen == App::Screen::gallery) app.gallery.draw(now);
			else if (app.screen == App::Screen::home_method) app.home_method.draw(now);
			else if (app.screen == App::Screen::phone) app.phone_screen.draw();
		};
		const bool popup = !saver && (app.menu.showing(now) || app.running_menu.showing(now) || (app.screen == App::Screen::home && app.quick.list_showing(now)));
		const bool over = popup || app.notices.showing();
		// While a dialog or a list is there, or a banner moves, and nothing under it does, all of that is one picture (8 MB of video memory,
		// given back as it goes): drawn anew under them it took the GPU more than a frame, and they came in jerks (seen on webOS 10.3.2)
		const bool stands = (popup || (over && app.notices.animating(now))) && !saver && targets && !under_moves && !flying && !(f < 1 && old_board);
		if (!over) { still.reset(); have_still = false; }
		if (!stands) have_still = false;
		else if (!have_still || under_changed) {
			if (!still) still = gfx::make_target();
			have_still = still != nullptr;
			still_of = app.screen;
			if (still) {
				gfx::begin_frame(theme_named(app.cfg.theme).bg, still.get());
				draw_under();
				gfx::flush();
			}
		}
		auto draw_ground = [&] () { if (have_still) gfx::image(*still->tex, {0, 0, 1920, 1080}); else draw_under(); };
		// their glass, made of it once, and again when something there changed. The quick settings are in it while they are open (a
		// list's), not on their way out: a dialog opened from them outlives them, and was made anew in every frame of that
		static UnderGlass under_glass;
		const bool on_quick = app.screen == App::Screen::home && !saver, with_quick = on_quick && app.quick.is_open();
		const float blur = under_blur(app.cfg, popup);
		// (a banner alone, while the focus goes along the row or the cards: once, as it stops)
		const bool row_only = !popup && !saver && app.screen == App::Screen::home && app.home.animating(now) && !wall_moving && !app.passage.moving(now) && !board_drawn;
		if (row_only) under_moved = true;
		if (under_glass.due(over, (under_changed && !row_only) || (with_quick && app.quick.tiles_moving(now)), blur)) {
			if (gfx::begin_under(theme_named(app.cfg.theme).bg, blur)) {
				draw_ground();
				if (with_quick) app.quick.draw(app.cfg.theme, now);
				set_under_glass(gfx::end_under(blur));
			} else set_under_glass(nullptr);
		} else if (!over) { set_under_glass(nullptr); gfx::release_under(); }
		double t1 = now_ms();
		gfx::begin_frame(theme_named(app.cfg.theme).bg);
		draw_ground();
		if (on_quick) app.quick.draw(app.cfg.theme, now);
		if (f < 1 && old_board && on_home && !saver) app.dirty = true;
		if (old_board && (saver || !on_home || f >= 1)) old_board.reset();
		if (!saver) {
			if (app.screen == App::Screen::home) app.quick.draw_list(app.cfg.theme, now, &app.cfg);
			app.running_menu.draw(app.cfg.theme, now, &app.cfg);
			app.menu.draw(app.cfg.theme, now, &app.cfg);
		}
		gfx::set_view(1);
		app.notices.draw(now, &app.wallpaper, app.cfg, app.home.plates_for(app.wallpaper.glass().map), app.home.plates_for(app.wallpaper.old_glass().map),
			saver ? 0 : 1 - (1 - app.menu.dim(now)) * (1 - app.running_menu.dim(now)));
		// opening an app: the screen darker, the pressed tile over it; coming back: the app's screen on its way into its tile
		if (float veil = app.passage.veil(now); veil > 0 && !have_flat) gfx::rect({0, 0, 1920, 1080}, 0, {0, 0, 0, veil});
		if (card_out && !saver && app.screen == App::Screen::home) app.home.draw_open(now, app.passage.open(now), app.passage.press(now));
		double t2 = now_ms();
		SDL_GL_SwapWindow(app.win);
		double t3 = now_ms();
		app.passage.presented(t3);
		app.menu.presented(now, t3);
		app.running_menu.presented(now, t3);
		app.quick.presented(now, t3);
		if (app.raise_next) raise_window();
		// a TV whose graphics chip does not keep up with the screen saver's zoom: the picture comes to a stop
		static SlowFrames slow;
		if (saver && !app.saver.held() && slow.frame(t3, app.saver.progress(now) >= 1 && !wall_moving)) {
			logf("screen saver: the frames are late, the zoom stops");
			app.saver.hold(now);
		}
		// how smooth it was, for the log
		static int passage_frames = 0;
		static double passage_from = 0, passage_worst = 0, passage_last = 0;
		static char passage_parts[96] = "";
		if (app.passage.moving(now)) {
			if (!passage_frames++) { passage_from = t3; passage_worst = 0; }
			else if (t3 - passage_last > passage_worst) {
				passage_worst = t3 - passage_last;
				snprintf(passage_parts, sizeof passage_parts, "frame %d: before %.0f, pictures %.0f, drawing %.0f, swap %.0f", passage_frames, t0 - passage_last, t1 - t0, t2 - t1, t3 - t2);
			}
			passage_last = t3;
		} else if (passage_frames) {
			logf("motion: %d frames in %.0f ms, the longest %.0f ms (%s)", passage_frames, passage_last - passage_from, passage_worst, passage_parts);
			passage_frames = 0;
		}
		static double last_end = 0;
		if (demo && last_end > 0 && t3 - last_end > 40)
			logf("slow frame: %.0f ms since the last (before drawing %.0f, board+wallpaper %.1f, row %.1f, swap %.1f)", t3 - last_end, t0 - last_end, t1 - t0, t2 - t1, t3 - t2);
		last_end = t3;
		if (demo) {
			// how long a frame takes: the wallpaper, the home screen (CPU and GL calls), the swap (waiting for the GPU and vsync)
			static double sum_wall = 0, sum_home = 0, sum_swap = 0, max_home = 0;
			static int frames = 0;
			sum_wall += t1 - t0; sum_home += t2 - t1; sum_swap += t3 - t2; max_home = std::max(max_home, t2 - t1);
			if (++frames == 60) {
				logf("frame: board %.1f ms, row %.1f ms (max %.1f), swap %.1f ms", sum_wall / 60, sum_home / 60, max_home, sum_swap / 60);
				sum_wall = sum_home = sum_swap = max_home = 0;
				frames = 0;
			}
		}
		text::trim();
		if (first_frame < 0) { first_frame = now; logf("first frame at %.0f ms", now); app.icons_at = now; }
	}
	logf("exit");
	SDL_GL_DeleteContext(gl);
	SDL_DestroyWindow(app.win);
	SDL_Quit();
	// Settings → Reset the launcher without root: its own data goes as it closes (nothing writes it after this)
	if (app.wipe_on_exit) { std::string rm = "rm -rf " + shell_quote(DATA_DIR); if (system(rm.c_str()) != 0) logf("reset: could not delete %s", DATA_DIR.c_str()); }
	// out at once, without waiting for the jobs in the background: one may be waiting up to 90 s for a home-mode switch, whose
	// script restarts SAM, and SAM's restart waits for this process to end (it is in SAM's own cgroup): each held the other up
	_exit(0);
}
