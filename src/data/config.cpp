#include "data/config.h"

#include "data/idle_off.h"
#include "ui/themes.inc"

#include <nlohmann/json.hpp>

#include <algorithm>
#include <cmath>
#include <regex>

using json = nlohmann::json;

const std::vector<int> SAVER_MINUTES = {0, 2, 5, 10, 15, 30, 60};
// in the alphabetical order of their own names: Azərbaycanca, Bahasa Indonesia, Català… then the Greek, Cyrillic and other scripts
const std::vector<std::string> LANG_SETTINGS = {"auto", "az", "id", "ca", "cs", "da", "de", "et", "en", "es", "fr", "hr", "it", "lv", "lt", "hu", "nl", "no",
	"pl", "pt", "ro", "sk", "sl", "sr", "fi", "sv", "vi", "tr", "el", "be", "bg", "ru", "uk", "ko", "ja", "zh"};
// lib/feeds.ts EDITIONS
const std::vector<std::string> NEWS_COUNTRIES = {"AE", "AR", "AU", "BG", "BR", "CA", "CL", "CN", "CO", "CZ", "DE", "EG", "ES", "FR", "GB", "GR",
	"HK", "HU", "ID", "IE", "IL", "IN", "IT", "JP", "KR", "LT", "LV", "MX", "MY", "NG", "NL", "NO", "NZ", "PE", "PH", "PL", "PT", "RO", "RS",
	"RU", "SA", "SE", "SG", "SI", "SK", "TH", "TR", "TW", "UA", "US", "VN", "ZA"};
const std::vector<std::string> ICON_STYLES = {"original", "dark", "light", "accent", "glass"};
static const char *CLOCK_FONTS[] = {"inter", "tv", "poppins", "oswald", "mono", "serif"};
static const size_t WALLPAPER_MAX_FILES = MAX_WALLPAPERS;

std::vector<int> range_values (const Range &r) {
	std::vector<int> out;
	for (int v = r.min; v <= r.max; v += r.step) out.push_back(v);
	return out;
}

namespace {

// A number within the range, snapped to its step; the default when it isn't a number.
int ranged (const json &v, const Range &r) {
	if (!v.is_number()) return r.def;
	double x = v.get<double>();
	if (!std::isfinite(x)) return r.def;
	double clamped = std::min((double)r.max, std::max((double)r.min, x));
	int snapped = r.min + (int)std::lround((clamped - r.min) / r.step) * r.step;
	return std::min(r.max, snapped);
}

std::optional<std::vector<std::string>> string_list (const json &v) {
	if (!v.is_array()) return std::nullopt;
	std::vector<std::string> out;
	for (auto &x : v) if (x.is_string()) out.push_back(x.get<std::string>());
	return out;
}

const json &field (const json &o, const char *name) {
	static const json none;
	if (!o.is_object()) return none;
	auto it = o.find(name);
	return it == o.end() ? none : *it;
}

bool not_false (const json &v) { return !(v.is_boolean() && v.get<bool>() == false); }
bool is_true (const json &v) { return v.is_boolean() && v.get<bool>(); }
std::string str (const json &v) { return v.is_string() ? v.get<std::string>() : std::string(); }
bool one_of (const std::string &s, std::initializer_list<const char *> list) {
	for (const char *x : list) if (s == x) return true;
	return false;
}
template <size_t N> bool in (const std::string &s, const char *(&list)[N]) {
	for (const char *x : list) if (s == x) return true;
	return false;
}

bool has_control (const std::string &s) {
	for (unsigned char c : s) if (c < 0x20 || c == 0x7f) return true;
	return false;
}

// the first `n` characters of a UTF-8 string (JavaScript's slice counts UTF-16 units; close enough for names)
std::string first_chars (const std::string &s, size_t n) {
	size_t count = 0, i = 0;
	while (i < s.size() && count < n) {
		unsigned char c = (unsigned char)s[i];
		i += c < 0x80 ? 1 : (c >> 5) == 6 ? 2 : (c >> 4) == 14 ? 3 : 4;
		count++;
	}
	return s.substr(0, std::min(i, s.size()));
}

}  // namespace

bool valid_calendar_source (const std::string &s) {
	static const std::regex url(R"(^https?://[^\s'"`$\\]+$)", std::regex::icase);
	static const std::regex path(R"(^/[A-Za-z0-9._@/-]+$)");
	if (std::regex_match(s, url) && s.size() <= 600) return true;
	return std::regex_match(s, path) && s.size() <= 300 && s.find("..") == std::string::npos;
}

bool valid_link_id (const std::string &id) {
	static const std::regex re("^link:[a-z0-9]{6,16}$");
	return std::regex_match(id, re);
}

bool valid_icon_file (const std::string &name) {
	static const std::regex re("^[0-9a-f]{16}\\.png$");
	return std::regex_match(name, re);
}

std::string tidy_name (const std::string &raw) {
	std::string s;
	for (char c : raw) if ((unsigned char)c >= 0x20 && c != 0x7f) s += c;
	size_t a = s.find_first_not_of(' '), b = s.find_last_not_of(' ');
	return a == std::string::npos ? "" : first_chars(s.substr(a, b - a + 1), 40);
}

std::string normalize_feed_url (const std::string &raw) {
	std::string s;
	for (char c : raw) if (!isspace((unsigned char)c)) s += c;
	static const std::regex feed2("^feed://", std::regex::icase), feed1("^feed:", std::regex::icase);
	s = std::regex_replace(s, feed2, "https://", std::regex_constants::format_first_only);
	s = std::regex_replace(s, feed1, "", std::regex_constants::format_first_only);
	return s;
}

bool valid_feed_url (const std::string &url) {
	static const std::regex re(R"(^https?://[^\s'"`<>\\]+$)", std::regex::icase);
	return std::regex_match(url, re) && url.size() <= 600;
}

UserConfig fresh_config () {
	UserConfig c;
	c.plates = "neutral";
	c.glass = true;
	c.glassKind = "liquid";
	c.frost = 20;
	return c;
}

UserConfig parse_config (const std::string &raw) {
	UserConfig d;
	if (raw.empty()) return d;
	json p = json::parse(raw, nullptr, false);
	if (!p.is_object()) return d;
	UserConfig c;
	const json &w = field(p, "wallpaper"), &ck = field(p, "clock"), &wx = field(p, "weather"), &cal = field(p, "calendar"), &nw = field(p, "news");

	std::vector<std::string> feeds;
	if (field(nw, "feeds").is_array())
		for (auto &f : field(nw, "feeds")) {
			if (!f.is_string()) continue;
			std::string u = normalize_feed_url(f.get<std::string>());
			if (valid_feed_url(u) && feeds.size() < 8) feeds.push_back(u);
		}
	bool google = not_false(field(nw, "google"));
	std::vector<std::string> sources;
	const json &legacy = field(cal, "url");
	if (field(cal, "sources").is_array()) { for (auto &x : field(cal, "sources")) if (x.is_string()) sources.push_back(x.get<std::string>()); }
	else if (legacy.is_string()) sources.push_back(legacy.get<std::string>());
	std::vector<std::string> cal_sources;
	for (auto &s : sources) if (valid_calendar_source(s) && cal_sources.size() < 8) cal_sources.push_back(s);

	std::optional<City> city;
	const json &wc = field(wx, "city");
	if (wc.is_object() && field(wc, "name").is_string() && !str(field(wc, "name")).empty() && field(wc, "lat").is_number() && field(wc, "lon").is_number()) {
		double lat = field(wc, "lat").get<double>(), lon = field(wc, "lon").get<double>();
		if (std::isfinite(lat) && std::isfinite(lon) && std::fabs(lat) <= 90 && std::fabs(lon) <= 180) {
			City ct;
			ct.name = first_chars(str(field(wc, "name")), 60);
			ct.lat = lat;
			ct.lon = lon;
			if (field(wc, "detail").is_string()) ct.detail = first_chars(str(field(wc, "detail")), 80);
			city = ct;
		}
	}

	std::vector<std::string> paths;
	if (field(w, "paths").is_array())
		for (auto &x : field(w, "paths")) {
			if (!x.is_string()) continue;
			std::string s = x.get<std::string>();
			if (!s.empty() && s[0] == '/' && !has_control(s) && paths.size() < WALLPAPER_MAX_FILES) paths.push_back(s);
		}
	std::string wmode = str(field(w, "mode"));
	std::string mode = (wmode == "image" || wmode == "folder" || (wmode == "pictures" && !paths.empty())) ? wmode : "gradient";
	std::string path = mode == "pictures" ? paths[0] : str(field(w, "path"));
	const json &iv = field(w, "intervalSec");
	int interval = iv.is_number() && iv.get<double>() >= 5 ? (int)iv.get<double>() : d.wallpaper.intervalSec;

	std::string lang = str(field(p, "language"));
	c.language = std::find(LANG_SETTINGS.begin(), LANG_SETTINGS.end(), lang) != LANG_SETTINGS.end() ? lang : "auto";
	c.appIds = string_list(field(p, "appIds"));
	auto hidden = string_list(field(p, "hiddenIds"));
	// older settings listed the apps to SHOW: they are converted once the app list is known
	c.hiddenIds = hidden ? hidden : (string_list(field(p, "appIds")) ? std::nullopt : std::optional<std::vector<std::string>>(std::vector<std::string>()));
	c.sourceIds = string_list(field(p, "sourceIds")).value_or(std::vector<std::string>());
	c.tileOrder = string_list(field(p, "tileOrder"));
	for (const char *what : {"names", "icons"}) {
		const json &o = field(p, what);
		if (!o.is_object()) continue;
		for (auto it = o.begin(); it != o.end(); ++it) {
			if (it.key().empty() || it.key().size() > 200 || !it.value().is_string()) continue;
			std::string v = it.value().get<std::string>();
			if (what[0] == 'n') { if (!(v = tidy_name(v)).empty() && c.names.size() < 400) c.names[it.key()] = v; }
			else if (valid_icon_file(v) && c.icons.size() < 400) c.icons[it.key()] = v;
		}
	}
	if (field(p, "links").is_array())
		for (auto &l : field(p, "links")) {
			WebLink w{str(field(l, "id")), str(field(l, "url")), tidy_name(str(field(l, "title")))};
			bool twice = std::any_of(c.links.begin(), c.links.end(), [&] (const WebLink &o) { return o.id == w.id; });
			if (valid_link_id(w.id) && valid_feed_url(w.url) && !w.title.empty() && !twice && c.links.size() < MAX_LINKS) c.links.push_back(w);
		}
	c.useHomebrew = not_false(field(p, "useHomebrew"));
	c.closeHome = not_false(field(p, "closeHome"));
	c.replaceHome = is_true(field(p, "replaceHome"));
	c.checkUpdates = not_false(field(p, "checkUpdates"));
	c.wipeOnUninstall = not_false(field(p, "wipeOnUninstall"));
	c.pointer = not_false(field(p, "pointer"));
	c.navSound = is_true(field(p, "navSound"));
	c.hookBoot = not_false(field(p, "hookBoot"));
	std::string theme = str(field(p, "theme"));
	c.theme = theme_colors(theme).id;          // an unknown theme: the first, Evening sky
	c.iconScale = ranged(field(p, "iconScale"), ranges::iconScale);
	std::string style = str(field(p, "iconStyle"));
	c.iconStyle = std::find(ICON_STYLES.begin(), ICON_STYLES.end(), style) != ICON_STYLES.end() ? style : "original";
	c.plainIcons = string_list(field(p, "plainIcons")).value_or(std::vector<std::string>());
	c.showLabels = not_false(field(p, "showLabels"));
	c.labelsSelectedOnly = is_true(field(p, "labelsSelectedOnly"));
	c.rows = field(p, "rows").is_number() && field(p, "rows").get<double>() == 2 ? 2 : 1;
	c.sideMargin = ranged(field(p, "sideMargin"), ranges::sideMargin);
	c.bottomMargin = ranged(field(p, "bottomMargin"), ranges::bottomMargin);
	c.cardSize = ranged(field(p, "cardSize"), ranges::cardSize);
	std::string plates = str(field(p, "plates"));
	c.plates = plates == "light" || plates == "dark" || plates == "neutral" || plates == "none" ? plates : "auto";
	c.glass = not_false(field(p, "glass"));
	c.glassKind = str(field(p, "glassKind")) == "liquid" ? "liquid" : "frost";
	c.frost = ranged(field(p, "frost"), ranges::frost);
	c.shadows = not_false(field(p, "shadows"));
	c.rowPlate = not_false(field(p, "rowPlate"));
	std::string shift = str(field(p, "pixelShift"));
	c.pixelShift = shift == "on" || shift == "off" ? shift : "auto";
	std::string fmt = str(field(p, "clockFormat"));
	c.clockFormat = fmt == "tv" || fmt == "12h" ? fmt : "24h";

	c.clock.size = ranged(field(ck, "size"), ranges::clockSize);
	const json &wt = field(ck, "weight");
	int weight = wt.is_number() ? (int)wt.get<double>() : 0;
	c.clock.weight = weight == 300 || weight == 400 || weight == 500 || weight == 600 ? weight : 200;
	std::string font = str(field(ck, "font"));
	c.clock.font = in(font, CLOCK_FONTS) ? font : "inter";
	c.clock.opacity = ranged(field(ck, "opacity"), ranges::clockOpacity);
	c.clock.showDate = not_false(field(ck, "showDate"));
	c.clock.dateSize = ranged(field(ck, "dateSize"), ranges::dateSize);
	c.clock.showPeriod = not_false(field(ck, "showPeriod"));

	c.weather.on = is_true(field(wx, "on")) && city.has_value();
	c.weather.city = city;
	c.weather.unit = str(field(wx, "unit")) == "f" ? "f" : "c";
	c.weather.showCity = not_false(field(wx, "showCity"));
	const json &wd = field(wx, "detail");
	int detail = wd.is_number() ? (int)wd.get<double>() : 2;
	c.weather.detail = detail == 0 || detail == 1 ? detail : 2;

	c.calendar.on = is_true(field(cal, "on")) && !cal_sources.empty();
	c.calendar.sources = cal_sources;

	c.news.on = is_true(field(nw, "on")) && (google || !feeds.empty());
	c.news.google = google;
	std::string country = str(field(nw, "country"));
	c.news.country = std::find(NEWS_COUNTRIES.begin(), NEWS_COUNTRIES.end(), country) != NEWS_COUNTRIES.end() ? country : "";
	c.news.feeds = feeds;

	c.quote.on = is_true(field(field(p, "quote"), "on"));
	const json &sv = field(p, "saverMinutes");
	int saver = sv.is_number() ? (int)sv.get<double>() : -1;
	c.saverMinutes = std::find(SAVER_MINUTES.begin(), SAVER_MINUTES.end(), saver) != SAVER_MINUTES.end() ? saver : d.saverMinutes;
	const json &io = field(p, "idleOffMinutes");
	int idle = io.is_number() ? (int)io.get<double>() : -1;
	c.idleOffMinutes = std::find(IDLE_OFF_MINUTES.begin(), IDLE_OFF_MINUTES.end(), idle) != IDLE_OFF_MINUTES.end() ? idle : d.idleOffMinutes;

	c.wallpaper.mode = path.empty() ? "gradient" : mode;
	c.wallpaper.path = path;
	c.wallpaper.paths = mode == "pictures" ? paths : std::vector<std::string>();
	c.wallpaper.intervalSec = interval;
	c.wallpaper.shuffle = not_false(field(w, "shuffle"));
	std::string dim = str(field(w, "dim"));
	c.wallpaper.dim = dim == "night" || dim == "always" ? dim : "off";
	c.wallpaper.dimStrength = ranged(field(w, "dimStrength"), ranges::dimStrength);
	// the widgets placed by hand: only whole, sane rectangles on the screen
	const json &lay = field(p, "layout");
	const json &cards = field(lay, "cards");
	if (cards.is_object())
		for (auto it = cards.begin(); it != cards.end(); ++it) {
			static const char *names[] = {"clock", "weather", "calendar", "news", "quote"};
			if (std::none_of(std::begin(names), std::end(names), [&] (const char *n) { return it.key() == n; })) continue;
			const json &r = it.value();
			if (!r.is_array() || r.size() != 4 || !std::all_of(r.begin(), r.end(), [] (const json &v) { return v.is_number(); })) continue;
			std::array<int, 4> v{(int)r[0].get<double>(), (int)r[1].get<double>(), (int)r[2].get<double>(), (int)r[3].get<double>()};
			if (v[2] < 100 || v[3] < 100 || v[0] < 0 || v[1] < 0 || v[0] + v[2] > 1920 || v[1] + v[3] > 1080) continue;
			c.layout.cards[it.key()] = v;
		}
	const json &ah = field(lay, "areaH");
	c.layout.areaH = ah.is_number() ? std::max(0, std::min(1080, (int)ah.get<double>())) : 0;
	const json &ay = field(lay, "areaY");
	if (ay.is_number()) c.layout.areaY = std::max(0, std::min(1080, (int)ay.get<double>()));
	c.layout.custom = is_true(field(lay, "custom")) && !c.layout.cards.empty();
	(void)one_of;
	return c;
}

std::string config_json (const UserConfig &c) {
	auto list = [] (const std::optional<std::vector<std::string>> &v) { return v ? json(*v) : json(nullptr); };
	json city = nullptr;
	if (c.weather.city) {
		city = {{"name", c.weather.city->name}, {"lat", c.weather.city->lat}, {"lon", c.weather.city->lon}};
		if (!c.weather.city->detail.empty()) city["detail"] = c.weather.city->detail;
	}
	json links = json::array();
	for (auto &l : c.links) links.push_back({{"id", l.id}, {"url", l.url}, {"title", l.title}});
	json j = {
		{"names", c.names}, {"icons", c.icons}, {"links", links},
		{"language", c.language}, {"appIds", list(c.appIds)}, {"hiddenIds", list(c.hiddenIds)}, {"sourceIds", c.sourceIds},
		{"tileOrder", list(c.tileOrder)}, {"useHomebrew", c.useHomebrew}, {"closeHome", c.closeHome}, {"replaceHome", c.replaceHome}, {"checkUpdates", c.checkUpdates}, {"wipeOnUninstall", c.wipeOnUninstall}, {"pointer", c.pointer}, {"navSound", c.navSound},
		{"hookBoot", c.hookBoot}, {"theme", c.theme}, {"iconScale", c.iconScale}, {"iconStyle", c.iconStyle}, {"plainIcons", c.plainIcons}, {"showLabels", c.showLabels},
		{"labelsSelectedOnly", c.labelsSelectedOnly}, {"rows", c.rows}, {"sideMargin", c.sideMargin},
		{"bottomMargin", c.bottomMargin}, {"cardSize", c.cardSize}, {"plates", c.plates}, {"glass", c.glass}, {"glassKind", c.glassKind}, {"frost", c.frost},
		{"shadows", c.shadows}, {"rowPlate", c.rowPlate}, {"pixelShift", c.pixelShift}, {"clockFormat", c.clockFormat}, {"saverMinutes", c.saverMinutes}, {"idleOffMinutes", c.idleOffMinutes},
		{"clock", {{"size", c.clock.size}, {"weight", c.clock.weight}, {"font", c.clock.font},
			{"opacity", c.clock.opacity}, {"showDate", c.clock.showDate}, {"dateSize", c.clock.dateSize}, {"showPeriod", c.clock.showPeriod}}},
		{"weather", {{"on", c.weather.on}, {"city", city}, {"unit", c.weather.unit}, {"showCity", c.weather.showCity}, {"detail", c.weather.detail}}},
		{"calendar", {{"on", c.calendar.on}, {"sources", c.calendar.sources}}},
		{"news", {{"on", c.news.on}, {"google", c.news.google}, {"country", c.news.country}, {"feeds", c.news.feeds}}},
		{"quote", {{"on", c.quote.on}}},
		{"wallpaper", {{"mode", c.wallpaper.mode}, {"path", c.wallpaper.path}, {"paths", c.wallpaper.paths},
			{"intervalSec", c.wallpaper.intervalSec}, {"shuffle", c.wallpaper.shuffle},
			{"dim", c.wallpaper.dim}, {"dimStrength", c.wallpaper.dimStrength}}},
		{"layout", {{"custom", c.layout.custom}, {"areaY", c.layout.areaY}, {"areaH", c.layout.areaH}, {"cards", c.layout.cards}}}
	};
	return j.dump();
}
