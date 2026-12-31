// The user's choices, as the web version keeps them (lib/storage.ts): the same fields, defaults and checks, the same JSON.
// The native launcher reads the web version's copy (/media/developer/launcher-config.json) until it has its own.
#pragma once

#include <array>
#include <map>
#include <optional>
#include <string>
#include <vector>

struct Range { int min, max, step, def; };
namespace ranges {
constexpr Range iconScale{50, 140, 10, 100};
constexpr Range sideMargin{0, 300, 10, 80};
constexpr Range bottomMargin{0, 200, 10, 50};
constexpr Range clockSize{80, 220, 10, 160};
constexpr Range clockOpacity{10, 100, 10, 100};
constexpr Range dateSize{60, 160, 5, 100};
constexpr Range cardSize{60, 160, 5, 100};
constexpr Range frost{0, 100, 10, 100};      // 0: clear glass
constexpr Range dimStrength{10, 70, 10, 40};
}  // namespace ranges

struct City {
	std::string name;
	double lat = 0, lon = 0;
	std::string detail;      // empty when none
};

struct ClockConfig {
	int size = ranges::clockSize.def;
	int weight = 200;                // 200 300 400 500 600
	std::string font = "inter";      // inter tv poppins oswald mono serif
	int opacity = ranges::clockOpacity.def;
	bool showDate = true;
	int dateSize = ranges::dateSize.def;
	bool showPeriod = true;
};

struct WeatherConfig {
	bool on = false; std::optional<City> city; std::string unit = "c"; bool showCity = true;
	int detail = 2;              // what the card shows: 0 now, 1 and the days, 2 and the hours (Settings → Weather → Detail)
};
struct CalendarConfig { bool on = false; std::vector<std::string> sources; };
struct NewsConfig { bool on = false; bool google = true; std::string country; std::vector<std::string> feeds; };
struct QuoteConfig { bool on = false; };

struct WallpaperConfig {
	std::string mode = "gradient";   // gradient image folder pictures
	std::string path;
	std::vector<std::string> paths;
	int intervalSec = 60;
	bool shuffle = true;
	std::string dim = "off";         // off night always: the picture darkened (Settings → Wallpaper → Dim the picture)
	int dimStrength = ranges::dimStrength.def;      // by how much, %
};

/** The widgets placed by hand (Settings → Widgets → Arrange the widgets, ui/arrange.h); off: the automatic layout. */
struct LayoutConfig {
	bool custom = false;
	int areaY = 48, areaH = 0;   // the widgets' area's top and height when they were placed (a different one scales them; 48: up to 2.6.0)
	std::map<std::string, std::array<int, 4>> cards;     // "clock" … "quote": x, y, w, h on the 1920 x 1080 screen
};

/** A web page as a tile, added from the phone: it opens in the TV's browser. */
struct WebLink {
	std::string id;              // "link:" and a short code: the tile's key
	std::string url, title;
	bool operator== (const WebLink &o) const { return id == o.id && url == o.url && title == o.title; }
};

struct UserConfig {
	std::string language = "auto";
	std::optional<std::vector<std::string>> appIds;      // null: the TV's order
	std::optional<std::vector<std::string>> hiddenIds = std::vector<std::string>();   // null: old settings, see apporder
	std::vector<std::string> sourceIds;
	std::optional<std::vector<std::string>> tileOrder;
	std::map<std::string, std::string> names;            // a tile's own name, by its key (an app, an input, a web page)
	std::map<std::string, std::string> icons;            // a tile's own icon, by its key: a file in the data folder's own-icons
	std::vector<WebLink> links;
	bool useHomebrew = true;
	bool closeHome = true;
	bool replaceHome = false;
	bool wipeOnUninstall = true; // when the launcher is uninstalled other than from Settings, its data and the person's files go too (tools/guard.sh)
	bool checkUpdates = true;    // look for new versions on GitHub now and then (Settings → Home screen → About)
	bool pointer = true;         // the Magic Remote's pointer in the launcher (Settings → Home screen); off: OK is always the focus's
	bool navSound = false;       // a soft tick when the arrows move the focus (Settings → Home screen)
	bool hookBoot = true;
	std::string theme = "dusk";      // black grey dusk
	int iconScale = ranges::iconScale.def;
	std::string iconStyle = "original";       // original, or the logos alone in one colour (gfx/mono.h) on a tile: dark light accent glass
	std::vector<std::string> plainIcons;       // the tiles that keep their own icon in any style, by their keys
	bool showLabels = true;
	bool labelsSelectedOnly = false;
	int rows = 1;
	int sideMargin = ranges::sideMargin.def;
	int bottomMargin = ranges::bottomMargin.def;
	int cardSize = ranges::cardSize.def;
	std::string plates = "auto";     // auto light dark neutral none (no plate: the text on the picture)
	bool glass = true;
	std::string glassKind = "frost";     // frost: it blurs; liquid: it also bends the picture at the cards' edges
	int frost = ranges::frost.def;
	bool shadows = true;
	bool rowPlate = true;            // a plate under the row of apps too, as the cards' (Settings → Appearance → Row background)
	std::string pixelShift = "auto"; // auto on off
	std::string clockFormat = "24h"; // tv 12h 24h
	int saverMinutes = 5;            // the screen saver after this long without a key on the home screen (0: never)
	int idleOffMinutes = 0;          // the TV switched off after this long without a key on the launcher's screens (0: never)
	ClockConfig clock;
	WeatherConfig weather;
	CalendarConfig calendar;
	NewsConfig news;
	QuoteConfig quote;
	WallpaperConfig wallpaper;
	LayoutConfig layout;
};

/** Settings from their saved text, checked value by value (the defaults for anything missing or wrong), as parseConfig. */
UserConfig parse_config (const std::string &raw);
/** The settings of a launcher whose settings were never changed (no config.json): liquid glass, neutral cards and 20 % frost.
 *  Settings read from a file keep the old defaults (frosted glass, cards in Auto, 100 % frost) for what they lack, so an update
 *  changes nothing for someone who changed anything. */
UserConfig fresh_config ();
std::string config_json (const UserConfig &c);
std::vector<int> range_values (const Range &r);

extern const std::vector<std::string> LANG_SETTINGS;
extern const std::vector<int> SAVER_MINUTES;
extern const std::vector<std::string> NEWS_COUNTRIES;
extern const std::vector<std::string> ICON_STYLES;
bool valid_calendar_source (const std::string &s);
std::string normalize_feed_url (const std::string &raw);
bool valid_feed_url (const std::string &url);
bool valid_link_id (const std::string &id);
/** A file name of own-icons (16 hex digits and .png). */
bool valid_icon_file (const std::string &name);
/** A name typed for a tile: no control characters, trimmed, 40 characters at most. */
std::string tidy_name (const std::string &raw);
constexpr size_t MAX_CALENDARS = 8, MAX_FEEDS = 8, MAX_LINKS = 40, MAX_WALLPAPERS = 400;
