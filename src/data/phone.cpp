#include "data/phone.h"

#include "core/log.h"
#include "core/sha256.h"
#include "data/calendar.h"
#include "data/feeds.h"
#include "data/homemode.h"
#include "data/prefs.h"
#include "data/storage.h"
#include "data/weather.h"
#include "i18n/i18n.h"
#include "sys/fs.h"
#include "sys/http.h"
#include "ui/themes.inc"

#include <nlohmann/json.hpp>

#include <unistd.h>

#include <algorithm>
#include <chrono>
#include <ctime>
#include <random>

using json = nlohmann::json;

namespace {

const size_t MAX_PHOTOS = 200, MAX_ICON = 1 << 20;

double steady_ms () {
	using namespace std::chrono;
	return (double)duration_cast<milliseconds>(steady_clock::now().time_since_epoch()).count();
}

bool has (const std::vector<std::string> &l, const std::string &s) { return std::find(l.begin(), l.end(), s) != l.end(); }
void drop (std::vector<std::string> &l, const std::string &s) { l.erase(std::remove(l.begin(), l.end(), s), l.end()); }
std::string text (const json &o, const char *k) { auto i = o.find(k); return i != o.end() && i->is_string() ? i->get<std::string>() : ""; }
bool flag (const json &o, const char *k) { auto i = o.find(k); return i != o.end() && i->is_boolean() && i->get<bool>(); }

/** A short name for something the phone may name back, without the thing itself. */
std::string tag (const std::string &s) { return sha256_hex(s).substr(0, 12); }

/** "calendar.google.com …asic.ics": enough to tell one from another. */
std::string short_url (const std::string &src) {
	size_t p = src.find("://");
	if (p == std::string::npos) return src;
	size_t end = src.find('/', p + 3);
	std::string host = src.substr(p + 3, end == std::string::npos ? std::string::npos : end - p - 3);
	size_t at = host.rfind('@');                    // a name and a password in the address
	if (at != std::string::npos) host = host.substr(at + 1);
	return host + (src.size() > p + 3 + host.size() + 10 ? " …" + src.substr(src.size() - 8) : "");
}

bool is_jpeg (const std::string &d) { return d.size() > 100 && d.compare(0, 3, "\xFF\xD8\xFF") == 0; }
bool is_png (const std::string &d) { return d.size() > 60 && d.compare(0, 8, "\x89PNG\r\n\x1A\n") == 0; }

/** A photo's name as this launcher gives them: no folder in it, nothing of a path. */
bool photo_name (const std::string &n) {
	if (n.size() < 5 || n.size() > 60 || n.compare(n.size() - 4, 4, ".jpg") != 0 || n[0] == '.') return false;
	return std::all_of(n.begin(), n.end(), [] (char c) { return isalnum((unsigned char)c) || c == '-' || c == '.'; }) && n.find("..") == std::string::npos;
}

std::string thumbs_dir (const std::string &data_dir) { return join_path(data_dir, "photo-thumbs"); }

std::vector<std::string> own_photos (const std::string &data_dir) {
	std::vector<std::string> out;
	for (auto &e : list_dir(own_photos_dir(data_dir))) if (!e.dir && photo_name(e.name)) out.push_back(e.name);
	std::sort(out.rbegin(), out.rend());         // the newest first
	return out;
}

std::string group_label (const std::string &g) {
	return g == "mountains" ? tr("Mountains", "Горы") : g == "nature" ? tr("Nature", "Природа") : g == "space" ? tr("Space", "Космос") : tr("Abstract", "Абстракции");
}

std::string no_room () { return tr("Not enough room on the TV", "На ТВ не хватает места"); }

/** The page's words, in the launcher's language. */
json texts () {
	json out = json::object();
	auto say = [&out] (const char *key, const std::string &text) { out[key] = text; };
	say("settings", tr("Settings", "Настройки")); say("apps", tr("Apps and inputs", "Приложения и входы")); say("widgets", tr("Widgets", "Виджеты"));
	say("home", tr("Home screen", "Главный экран")); say("wallpaper", tr("Wallpaper", "Обои")); say("weather", tr("Weather", "Погода")); say("calendar", tr("Calendar", "Календарь"));
	say("calendars", tr("Calendars", "Календари")); say("news", tr("News", "Новости")); say("backup", tr("Backup", "Резервная копия"));
	say("cancel", tr("Cancel", "Отмена")); say("done", tr("Done", "Готово")); say("save", tr("Save", "Сохранить")); say("add", tr("Add", "Добавить"));
	say("remove", tr("Remove", "Убрать")); say("delete", tr("Delete", "Удалить")); say("loading", tr("Loading…", "Загрузка…")); say("checking", tr("Checking the link…", "Проверяю ссылку…"));
	// the screen on the TV is closed
	say("closed", tr("The screen on the TV is closed", "Экран на ТВ закрыт"));
	say("closedHow", tr("On the TV open Settings → Home screen → Set up from a phone. This page then goes on by itself.", "Откройте на ТВ Настройки → Главный экран → Настроить с телефона. Эта страница продолжит работу сама."));
	say("failed", tr("The command did not work", "Команда не выполнилась"));
	// apps and inputs
	say("onHome", tr("On the home screen", "На главном экране")); say("hidden", tr("Hidden", "Скрыто")); say("hide", tr("Hide from the home screen", "Скрыть с главного экрана"));
	say("tilesHint", tr("Tap a tile to change it. Hold one to move or hide it.", "Нажмите на плитку, чтобы изменить её. Удержите, чтобы переместить или скрыть."));
	say("arrangeHint", tr("Drag the tile to its place. The eye over it hides it.", "Перетащите плитку на место. Глаз над ней скрывает её с главного экрана."));
	say("showHint", tr("The eye over the tile brings it back to the home screen.", "Глаз над плиткой возвращает её на главный экран."));
	say("name", tr("Name", "Название")); say("changeIcon", tr("Change the icon", "Сменить иконку")); say("resetIcon", tr("Put the TV's own icon back", "Вернуть иконку ТВ"));
	say("iconStyle", tr("Icon style", "Стиль иконок")); say("plainIcon", tr("Keep its own colours", "Оставить свои цвета"));
	say("addSite", tr("Add a website", "Добавить сайт")); say("siteUrl", tr("Website address", "Адрес сайта"));
	say("siteHelp", tr("It becomes a tile on the home screen and opens in the TV's browser.", "Появится плиткой на главном экране и откроется в браузере ТВ."));
	// widgets
	say("showWeather", tr("Show the weather", "Показывать погоду")); say("city", tr("City", "Город")); say("noCity", tr("Not chosen", "Не выбран"));
	say("searchCity", tr("Search for a city…", "Найти город…")); say("nothing", tr("Nothing found", "Ничего не найдено")); say("searching", tr("Searching…", "Поиск…"));
	say("searchFailed", tr("The search did not work", "Поиск не сработал"));
	say("showCalendar", tr("Show the calendar", "Показывать календарь")); say("addLink", tr("Add a calendar", "Добавить календарь")); say("noCalendars", tr("No calendars yet", "Календарей пока нет"));
	say("whereLink", tr("Where to get the link", "Где взять ссылку"));
	say("calendarHelp", tr("Google, Apple iCloud, Outlook or any other calendar that gives an iCal link (it often ends in .ics). Up to 8 calendars.", "Подойдёт Google, Apple iCloud, Outlook и любой другой календарь, который даёт ссылку iCal (часто она заканчивается на .ics). До 8 календарей."));
	say("googleHelp", tr("In a computer's browser: calendar.google.com → Settings → your calendar on the left → Integrate calendar → Secret address in iCal format. The phone app does not show this address.", "В браузере на компьютере: calendar.google.com → Настройки → нужный календарь слева → Интеграция календаря → Закрытый адрес в формате iCal. В приложении на телефоне этого адреса нет."));
	say("appleHelp", tr("On an iPhone, in the Calendar app: Calendars → ⓘ beside an iCloud calendar → turn on Public Calendar → Share Link → copy it.", "На iPhone в приложении «Календарь»: Календари → ⓘ рядом с календарём iCloud → включите «Открытый календарь» → Поделиться ссылкой → скопируйте её."));
	say("outlookHelp", tr("On outlook.com: Settings → Calendar → Shared calendars → Publish a calendar → choose the calendar and all details → Publish → copy the ICS link.", "На outlook.com: Параметры → Календарь → Общие календари → Публикация календаря → выберите календарь и все сведения → Опубликовать → скопируйте ссылку ICS."));
	say("calendarSecret", tr("Whoever has this link can read the calendar. Do not pass it on.", "По этой ссылке календарь может прочитать любой, никому её не передавайте."));
	say("computerTip", tr("If the link is on a computer, open this page there and paste it: {0}", "Если ссылка на компьютере, откройте там эту же страницу и вставьте её: {0}"));
	say("showNews", tr("Show the news", "Показывать новости")); say("google", tr("Google News", "Google Новости")); say("feeds", tr("Your feeds", "Свои ленты"));
	say("addFeed", tr("Add a feed", "Добавить ленту")); say("noFeeds", tr("No feeds of your own yet", "Своих лент пока нет"));
	say("feedHelp", tr("The address of a news site or a blog, for example theverge.com: the TV finds its RSS or Atom feed by itself. If it does not, look for “RSS” on the site and copy that link. Up to 8 feeds.", "Адрес новостного сайта или блога, например habr.com: ТВ сам найдёт на нём ленту RSS или Atom. Если не найдёт, поищите на сайте «RSS» и скопируйте ту ссылку. До 8 лент."));
	// wallpaper
	say("back", tr("Back", "Назад")); say("collection", tr("Collection", "Коллекция")); say("slideshow", tr("Slideshow", "Слайд-шоу")); say("every", tr("Change every", "Менять каждые")); say("shuffle", tr("Shuffle", "Перемешивать"));
	say("yourPhotos", tr("Your photos", "Ваши фото")); say("addPhotos", tr("Add photos", "Добавить фото"));
	say("photosNote", tr("They are kept in a folder of their own on the TV and join what is already chosen.", "Они хранятся в отдельной папке на ТВ и дополняют то, что уже выбрано."));
	say("adding", tr("Adding photos: {0}", "Добавляю фото: {0}")); say("photoFailed", tr("The photo could not be added", "Не удалось добавить фото"));
	say("deletePhoto", tr("Delete this photo from the TV?", "Удалить это фото с ТВ?")); say("other", tr("Other pictures on the TV", "Другие картинки на ТВ"));
	say("all", tr("Choose all", "Выбрать все")); say("none", tr("Clear all", "Снять все")); say("chosen", tr("{0} chosen", "выбрано: {0}"));
	say("noInternet", tr("Check the internet connection", "Проверьте подключение к интернету"));
	// the home screen
	say("yesReset", tr("Reset", "Сбросить")); say("language", tr("Language", "Язык")); say("more", tr("How it works", "Как это работает")); say("onNow", tr("On now", "Включено сейчас"));
	say("howOpens", tr("How the launcher opens", "Как открывается лаунчер")); say("switch", tr("Switch", "Переключить")); say("switchOff", tr("Switch off", "Выключить"));
	// backup
	say("copy", tr("Save a copy to the phone", "Сохранить копию на телефон"));
	say("copyNote", tr("The copy holds your calendar links: keep it to yourself. Your photos are not in it.", "В копии есть ссылки ваших календарей, никому её не передавайте. Ваших фото в ней нет."));
	say("restore", tr("Restore from a copy", "Восстановить из копии"));
	say("restoreAsk", tr("Replace the launcher's settings with this copy?", "Заменить настройки лаунчера этой копией?"));
	say("notCopy", tr("This is not a copy of the launcher's settings", "Это не копия настроек лаунчера")); say("restored", tr("The settings are restored", "Настройки восстановлены"));
	return out;
}

WebResponse failure (int status, const std::string &why) { return {status, "application/json", json({{"error", why}}).dump(), false}; }

json look (const PhoneHost &h, const UserConfig &c) {
	const ThemeColors &t = theme_colors(c.theme);
	std::string picture = h.picture();
	return {{"text1", t.text1}, {"text2", t.text2}, {"text3", t.text3}, {"accent", t.accent}, {"screen", t.screen}, {"bg", t.bg}, {"tile", t.tile}, {"border", t.tile_border}, {"ring", t.ring}, {"start", t.start}, {"mid", t.mid}, {"end", t.end},
		{"picture", picture.empty() ? "" : tag(picture + std::to_string(file_size(picture)))}, {"dim", h.dim()},
		// the glass of its tiles (Icon style: Glass)
		{"blur", c.glass && !picture.empty() ? 2 + c.frost / 5 : 0}};
}

json tiles_json (const std::vector<PhoneTile> &tiles, const UserConfig &c) {
	json out = json::array();
	for (auto &t : tiles) {
		json o = {{"key", t.key}, {"label", t.label}, {"original", t.original}, {"kind", t.kind}, {"shown", t.shown}, {"color", t.color}, {"ownIcon", c.icons.count(t.key) > 0}, {"plain", has(c.plainIcons, t.key)}};
		if (!t.image.empty()) { o["image"] = "/icon?key=" + tag(t.key) + "&v=" + tag(t.image); o["small"] = t.small; }
		if (!t.glyph.empty()) o["glyph"] = t.glyph;
		for (auto &l : c.links) if (l.id == t.key) o["url"] = l.url;
		out.push_back(o);
	}
	return out;
}

json icons_json (const UserConfig &c) {
	json styles = json::array();
	for (auto &s : ICON_STYLES) styles.push_back({{"id", s}, {"label", icon_style_text(s)}});
	return {{"style", c.iconStyle}, {"styles", styles}};
}

json wallpaper_json (const PhoneHost &h, const UserConfig &c) {
	const WallpaperConfig &w = c.wallpaper;
	std::vector<std::string> on = wallpaper_pictures(w);
	std::string photos = own_photos_dir(h.data_dir) + "/";
	json groups = json::array(), own = json::array(), intervals = json::array();
	size_t known = 0;
	for (auto &g : collection_groups()) {
		json list = json::array();
		long n = 0, chosen = 0, pending = 0, missing = 0;          // as the TV's gallery counts them (ui/gallery.cpp)
		for (auto &p : h.store->photos()) {
			if (p.group != g) continue;
			std::string file = collection_file(h.data_dir, p.id);
			CollectionStore::State st = h.store->state(p.id);
			bool ticked = has(on, file), here = h.store->on_tv(file);
			n++;
			chosen += ticked;
			pending += ticked && !here;
			if (!here) missing += p.size;
			int percent = st == CollectionStore::State::downloading ? (int)(h.store->fraction(p.id) * 100) : -1;
			std::string detail = percent >= 0 ? fmt(tr("Downloading… {0}%", "Скачивается… {0}%"), std::to_string(percent))
				: st == CollectionStore::State::waiting ? tr("Waiting to download", "Ждёт загрузки")
				: st == CollectionStore::State::failed ? tr("Could not download it, will try again later", "Не скачалось, попробую позже") : "";
			list.push_back({{"id", p.id}, {"title", p.title}, {"thumb", p.thumb}, {"on", ticked}, {"here", here}, {"percent", percent}, {"detail", detail}});
		}
		if (list.empty()) continue;
		std::string photos_n = count(n, "photo", "photos", "фото", "фото", "фото");
		groups.push_back({{"id", g}, {"label", group_label(g)}, {"photos", list}, {"all", chosen == n},
			{"detail", photos_n + (chosen > 0 ? " · " + fmt(tr("{0} chosen", "выбрано: {0}"), std::to_string(chosen)) : "")},
			{"allDetail", chosen == n ? (pending > 0 ? fmt(tr("Downloading, {0} left", "Скачивается, осталось {0}"), std::to_string(pending)) : fmt(tr("All {0} chosen", "Выбраны все: {0}"), photos_n))
				: missing > 0 ? fmt(tr("{0} · {1} MB to download", "{0} · скачать {1} МБ"), {photos_n, std::to_string(std::max(1l, (missing + (1l << 19)) >> 20))}) : photos_n}});
	}
	for (auto &name : own_photos(h.data_dir)) own.push_back({{"name", name}, {"on", has(on, photos + name)}});
	for (auto &p : on) known += !h.store->id_of(p).empty() || p.rfind(photos, 0) == 0;
	for (int s : INTERVAL_VALUES) intervals.push_back({{"v", s}, {"label", interval_text(s)}});
	if (std::find(INTERVAL_VALUES.begin(), INTERVAL_VALUES.end(), w.intervalSec) == INTERVAL_VALUES.end()) intervals.push_back({{"v", w.intervalSec}, {"label", interval_text(w.intervalSec)}});
	return {{"groups", groups}, {"own", own}, {"count", on.size()}, {"other", on.size() - known}, {"interval", w.intervalSec}, {"intervals", intervals},
		{"shuffle", w.shuffle}, {"listed", h.store->listed()}, {"listing", h.store->listing()}};
}

/** Settings → Home screen: the rows the TV draws (options_for), but the one that opens this page and the sleep timer
 *  (it is chosen in a list on the TV). */
json home_json (const PhoneHost &h, const UserConfig &c) {
	json rows = json::array(), languages = json::array(), ways = json::array();
	for (auto &o : options_for("home", c, h.system())) {
		if (o.id == "phone" || o.id == "sleepTimer") continue;
		rows.push_back({{"id", o.id}, {"label", o.label}, {"description", o.description}, {"group", o.group}, {"kind", o.kind}, {"opens", o.opens}, {"value", o.value}, {"text", o.valueText},
			{"icon", o.icon}, {"danger", o.danger}, {"disabled", o.disabled}, {"percent", o.progress < 0 ? -1 : (int)(o.progress * 100)}, {"notes", o.notes}, {"notesTitle", o.notes_title}});
	}
	for (auto &l : h.languages()) languages.push_back({{"id", l}, {"label", lang_name(l)}, {"on", l == c.language}});
	auto mode = h.home_mode();
	for (auto &m : home_ways(mode)) {
		ModeText t = mode_text(m);
		ModeNote note = mode_note(m, mode);
		ways.push_back({{"id", m}, {"label", t.name}, {"how", t.how}, {"pros", t.pros}, {"cons", t.cons}, {"blocked", !mode || note.blocked}, {"note", note.text}, {"on", way_on(mode) == m}, {"beside", way_beside(m, mode)}});
	}
	return {{"rows", rows}, {"languages", languages}, {"ways", ways}};
}

json dialog_json (const PhoneHost &h) {
	auto q = h.question();
	if (!q) return nullptr;
	return {{"title", q->title}, {"text", q->text}, {"yes", q->yes}, {"danger", q->danger}, {"points", q->points}, {"pointsTitle", q->points_title}};
}

json state_json (const PhoneHost &h) {
	UserConfig c = h.config();
	json calendars = json::array(), feeds = json::array();
	for (auto &s : c.calendar.sources) {
		// the name the calendar gives itself: the links of two Google calendars look the same when shortened
		std::string name = h.calendar_name ? h.calendar_name(s) : "";
		calendars.push_back({{"id", tag(s)}, {"label", name.empty() ? short_url(s) : name}});
	}
	for (auto &s : c.news.feeds) feeds.push_back({{"id", tag(s)}, {"label", short_url(s)}});
	PhoneNotice n = h.notice();
	return {{"lang", lang_tag()}, {"home", home_json(h, c)}, {"question", dialog_json(h)}, {"notice", {{"n", n.n}, {"kind", n.kind}, {"title", n.title}, {"text", n.text}}},
		{"look", look(h, c)}, {"tiles", tiles_json(h.tiles(), c)}, {"icons", icons_json(c)}, {"wallpaper", wallpaper_json(h, c)},
		{"weather", {{"on", c.weather.on}, {"city", c.weather.city ? c.weather.city->name : ""}, {"detail", c.weather.city ? c.weather.city->detail : ""}}},
		{"calendar", {{"on", c.calendar.on}, {"list", calendars}}}, {"news", {{"on", c.news.on}, {"google", c.news.google}, {"list", feeds}}}};
}

}  // namespace

std::string own_photos_dir (const std::string &data_dir) { return join_path(data_dir, "photos"); }
std::string own_icons_dir (const std::string &data_dir) { return join_path(data_dir, "own-icons"); }

std::vector<std::string> wallpaper_pictures (const WallpaperConfig &w) {
	if (w.mode == "image") return {w.path};
	if (w.mode == "pictures") return w.paths;
	std::vector<std::string> out;
	if (w.mode == "folder")
		for (auto &e : list_dir(w.path)) if (!e.dir && is_picture(e.name) && out.size() < MAX_WALLPAPERS) out.push_back(join_path(w.path, e.name));
	return out;
}

void set_wallpaper_pictures (WallpaperConfig &w, std::vector<std::string> paths) {
	if (paths.size() > MAX_WALLPAPERS) paths.resize(MAX_WALLPAPERS);
	w.mode = paths.empty() ? "gradient" : paths.size() == 1 ? "image" : "pictures";
	w.path = paths.empty() ? "" : paths[0];
	w.paths = paths.size() > 1 ? paths : std::vector<std::string>();
}

std::string phone_change (const std::string &body, UserConfig &c, const CollectionStore &store, const std::string &data_dir) {
	json j = json::parse(body, nullptr, false);
	if (!j.is_object()) return tr("The command did not work", "Команда не выполнилась");
	std::string op = text(j, "op"), id = text(j, "id"), key = text(j, "key");
	bool on = flag(j, "on");
	auto by_tag = [&] (std::vector<std::string> &l) { l.erase(std::remove_if(l.begin(), l.end(), [&] (const std::string &s) { return tag(s) == id; }), l.end()); };
	std::string bad_link = tr("That does not look like a link. It should start with https://", "Это не похоже на ссылку. Она должна начинаться с https://");

	if (op == "calendar.add") {
		std::string url = normalize_calendar_url(text(j, "url"));
		// a link only: a file on the TV is for the TV's own screen
		if (url.empty() || url[0] == '/' || !valid_calendar_source(url)) return bad_link;
		if (has(c.calendar.sources, url)) return tr("This calendar is already on the list", "Этот календарь уже подключён");
		if (c.calendar.sources.size() >= MAX_CALENDARS) return fmt(tr("No more than {0} calendars", "Не больше {0} календарей"), std::to_string(MAX_CALENDARS));
		c.calendar.sources.push_back(url);
		c.calendar.on = true;
	} else if (op == "calendar.remove") { by_tag(c.calendar.sources); c.calendar.on = c.calendar.on && !c.calendar.sources.empty(); }
	else if (op == "calendar.on") {
		if (on && c.calendar.sources.empty()) return tr("Add a calendar first", "Сначала подключите календарь");
		c.calendar.on = on;
	} else if (op == "feed.add") {
		std::string url = normalize_feed_url(text(j, "url"));
		if (!valid_feed_url(url)) return bad_link;
		if (has(c.news.feeds, url)) return tr("This feed is already on the list", "Эта лента уже добавлена");
		if (c.news.feeds.size() >= MAX_FEEDS) return fmt(tr("No more than {0} feeds", "Не больше {0} лент"), std::to_string(MAX_FEEDS));
		c.news.feeds.push_back(url);
		c.news.on = true;
	} else if (op == "feed.remove") { by_tag(c.news.feeds); c.news.on = c.news.on && (c.news.google || !c.news.feeds.empty()); }
	else if (op == "news.on") {
		if (on && !c.news.google && c.news.feeds.empty()) return tr("Turn on Google News or add a feed first", "Сначала включите Google Новости или добавьте ленту");
		c.news.on = on;
	} else if (op == "news.google") { c.news.google = on; c.news.on = c.news.on && (on || !c.news.feeds.empty()); }
	else if (op == "weather.on") {
		if (on && !c.weather.city) return tr("Choose a city first", "Сначала выберите город");
		c.weather.on = on;
	} else if (op == "home.language") {
		if (!has(LANG_SETTINGS, id)) return tr("The command did not work", "Команда не выполнилась");
		c.language = id;
	} else if (op == "weather.city") {
		// read as the settings file is, so that nothing gets in here that would not get in there
		UserConfig read = parse_config(json({{"weather", {{"on", true}, {"city", j.value("city", json())}}}}).dump());
		if (!read.weather.city) return tr("The command did not work", "Команда не выполнилась");
		c.weather.city = read.weather.city;
		c.weather.on = true;
	} else if (op.rfind("wall.", 0) == 0) {
		std::vector<std::string> l = wallpaper_pictures(c.wallpaper);
		std::string photos = own_photos_dir(data_dir) + "/", name = text(j, "name");
		if (op == "wall.interval") {
			int v = j.contains("v") && j["v"].is_number_integer() ? j["v"].get<int>() : 0;
			if (std::find(INTERVAL_VALUES.begin(), INTERVAL_VALUES.end(), v) != INTERVAL_VALUES.end()) c.wallpaper.intervalSec = v;
			return "";
		}
		if (op == "wall.shuffle") { c.wallpaper.shuffle = on; return ""; }
		if (op == "wall.group" || op == "wall.photo") {
			for (auto &p : store.photos()) {
				if (op == "wall.group" ? p.group != id : p.id != id) continue;
				std::string file = collection_file(data_dir, p.id);
				if (!on) drop(l, file);
				else if (!has(l, file)) l.push_back(file);
			}
		} else if (op == "wall.own" || op == "wall.delete") {
			if (!photo_name(name)) return tr("The command did not work", "Команда не выполнилась");
			if (op == "wall.own" && on) { if (!has(l, photos + name) && file_exists(photos + name)) l.push_back(photos + name); }
			else drop(l, photos + name);
		} else if (op == "wall.other")
			l.erase(std::remove_if(l.begin(), l.end(), [&] (const std::string &p) { return store.id_of(p).empty() && p.rfind(photos, 0) != 0; }), l.end());
		set_wallpaper_pictures(c.wallpaper, l);
	} else if (op == "app.name" && !key.empty() && key.size() <= 200) {
		std::string name = tidy_name(text(j, "name"));
		for (auto &w : c.links) if (w.id == key && !name.empty()) { w.title = name; return ""; }
		if (name.empty() || name == text(j, "original")) c.names.erase(key); else c.names[key] = name;
	} else if (op == "app.iconReset") { c.icons.erase(key); drop(c.plainIcons, key); }
	else if (op == "app.plain" && !key.empty() && key.size() <= 200) {
		drop(c.plainIcons, key);
		if (on) c.plainIcons.push_back(key);
	} else if (op == "icons.style") {
		if (!has(ICON_STYLES, id)) return tr("The command did not work", "Команда не выполнилась");
		c.iconStyle = id;
	}
	else if (op == "link.add") {
		std::string url = text(j, "url"), name = tidy_name(text(j, "name"));
		if (url.find("://") == std::string::npos) url = "https://" + url;
		url = normalize_feed_url(url);
		if (!valid_feed_url(url) || url.find('.') == std::string::npos) return bad_link;
		if (c.links.size() >= MAX_LINKS) return tr("The command did not work", "Команда не выполнилась");
		if (name.empty()) {
			name = short_url(url).substr(0, short_url(url).find(' '));
			if (name.rfind("www.", 0) == 0) name = name.substr(4);
		}
		static std::mt19937_64 rng{std::random_device{}()};
		c.links.push_back({"link:" + sha256_hex(url + std::to_string(rng())).substr(0, 10), url, tidy_name(name)});
	} else if (op == "link.remove") {
		c.links.erase(std::remove_if(c.links.begin(), c.links.end(), [&] (const WebLink &l) { return l.id == key; }), c.links.end());
		c.icons.erase(key);
		c.names.erase(key);
		drop(c.plainIcons, key);
	} else return tr("The command did not work", "Команда не выполнилась");
	return "";
}

std::string base64 (const std::string &d) {
	static const char *A = "ABCDEFGHIJKLMNOPQRSTUVWXYZabcdefghijklmnopqrstuvwxyz0123456789+/";
	std::string out;
	for (size_t i = 0; i < d.size(); i += 3) {
		unsigned v = (unsigned char)d[i] << 16 | (i + 1 < d.size() ? (unsigned char)d[i + 1] << 8 : 0) | (i + 2 < d.size() ? (unsigned char)d[i + 2] : 0);
		out += A[v >> 18]; out += A[v >> 12 & 63];
		out += i + 1 < d.size() ? A[v >> 6 & 63] : '=';
		out += i + 2 < d.size() ? A[v & 63] : '=';
	}
	return out;
}

std::string from_base64 (const std::string &text) {
	std::string out;
	unsigned v = 0;
	int bits = 0;
	for (char c : text) {
		int x = c >= 'A' && c <= 'Z' ? c - 'A' : c >= 'a' && c <= 'z' ? c - 'a' + 26 : c >= '0' && c <= '9' ? c - '0' + 52 : c == '+' ? 62 : c == '/' ? 63 : -1;
		if (x < 0) continue;
		v = (v << 6 | (unsigned)x) & 0xFFFFFF;
		if ((bits += 6) >= 8) { bits -= 8; out += (char)(v >> bits & 0xFF); }
	}
	return out;
}

std::string backup_json (const UserConfig &c, const std::string &data_dir, const std::string &version) {
	json icons = json::object();
	for (auto &i : c.icons) {
		std::string data;
		if (read_file(join_path(own_icons_dir(data_dir), i.second), data, MAX_ICON)) icons[i.second] = base64(data);
	}
	return json({{"app", "simple-lg-launcher"}, {"format", 1}, {"version", version}, {"config", json::parse(config_json(c))}, {"icons", icons}}).dump(1, '\t');
}

bool read_backup (const std::string &raw, UserConfig &c, std::map<std::string, std::string> &icons) {
	json j = json::parse(raw, nullptr, false);
	if (!j.is_object() || text(j, "app") != "simple-lg-launcher" || !j.contains("config") || !j["config"].is_object()) return false;
	c = parse_config(j["config"].dump());
	if (j.contains("icons") && j["icons"].is_object())
		for (auto it = j["icons"].begin(); it != j["icons"].end(); ++it) {
			if (!valid_icon_file(it.key()) || !it.value().is_string()) continue;
			std::string data = from_base64(it.value().get<std::string>());
			if (is_png(data) && data.size() <= MAX_ICON) icons[it.key()] = data;
		}
	return true;
}

// ---------- the server's side: on its threads, the launcher's state only through on_main ----------

WebResponse PhoneApi::handle (const WebRequest &r) {
	if (r.method == "GET" && r.path == "/") return page();
	// the look of the page: its fonts and symbols, there whether the screen is open or not
	if (r.method == "GET" && (r.path.rfind("/glyph/", 0) == 0 || r.path.rfind("/font/", 0) == 0)) return file(r);
	if (!open_) return {403, "application/json", "{\"closed\":true}", false};
	seen_ = steady_ms();
	if (r.method == "GET" && r.path.rfind("/api/", 0) != 0) return file(r);
	// a header only the page itself can add: another site's form or picture cannot
	if (!r.headers.count("x-launcher")) return failure(403, "");
	if (r.path == "/api/state") return state(r);
	if (r.path == "/api/backup") return backup();
	if (r.path == "/api/cities") {
		bool ok = false;
		json list = json::array();
		std::string q = r.query.count("q") ? r.query.at("q").substr(0, 100) : "";
		for (auto &c : search_cities(q, &ok)) list.push_back({{"name", c.name}, {"detail", c.detail}, {"lat", c.lat}, {"lon", c.lon}});
		return ok ? WebResponse{200, "application/json", list.dump(), false} : failure(502, "");
	}
	if (r.method != "POST") return failure(404, "");
	if (r.path == "/api/do") return change(r);
	if (r.path == "/api/link") return add_link(r);
	if (r.path == "/api/photo") return add_photo(r);
	if (r.path == "/api/icon") return add_icon(r);
	if (r.path == "/api/restore") return restore(r);
	return failure(404, "");
}

WebResponse PhoneApi::page () {
	std::string html, words, tag_;
	if (!read_file(join_path(host_.package_dir, "phone.html"), html, 1 << 20)) return {404, "text/plain", "", false};
	if (!host_.on_main([&] { words = texts().dump(); tag_ = lang_tag(); })) words = "{}";
	// "</script>" in a text would end the page's script
	for (size_t at = 0; (at = words.find("</", at)) != std::string::npos; at += 3) words.replace(at, 2, "<\\/");
	for (auto &p : {std::make_pair(std::string("/*TEXTS*/{}"), words), std::make_pair(std::string("__LANG__"), tag_)}) {
		size_t at = html.find(p.first);
		if (at != std::string::npos) html.replace(at, p.first.size(), p.second);
	}
	return {200, "text/html; charset=utf-8", html, false};
}

WebResponse PhoneApi::state (const WebRequest &r) {
	std::string body;
	if (!host_.on_main([&] {
			if (host_.store && !host_.store->listed() && !host_.store->listing()) host_.store->read_list();
			body = state_json(host_).dump();
		})) return failure(503, "");
	std::string v = tag(body);
	if (r.query.count("v") && r.query.at("v") == v) return {204, "application/json", "", false};
	body.insert(1, "\"v\":\"" + v + "\",");
	return {200, "application/json", body, false};
}

WebResponse PhoneApi::change (const WebRequest &r) {
	std::string why;
	bool done = host_.on_main([&] {
		json j = json::parse(r.body, nullptr, false);
		std::string op = j.is_object() ? text(j, "op") : "", key = j.is_object() ? text(j, "key") : "";
		if (op == "app.order") {
			std::vector<std::string> keys;
			if (j.contains("keys") && j["keys"].is_array()) for (auto &k : j["keys"]) if (k.is_string()) keys.push_back(k.get<std::string>());
			// the row may have changed since the phone drew it: only the tiles it has now, each once, and those the phone left out last
			std::vector<std::string> now, next;
			for (auto &t : host_.tiles()) if (t.shown) now.push_back(t.key);
			for (auto &k : keys) if (has(now, k) && !has(next, k)) next.push_back(k);
			for (auto &k : now) if (!has(next, k)) next.push_back(k);
			host_.order(next);
			return;
		}
		if (op == "home.press") {
			// only a row that is there and can be pressed now, and none that would take the TV to another of its screens
			for (auto &o : options_for("home", host_.config(), host_.system())) {
				if (o.id != text(j, "id") || o.kind == "info" || o.opens || !o.disabled.empty()) continue;
				if (o.value < 0 || o.value != (int)flag(j, "on")) host_.press(o.id);
				break;
			}
			return;
		}
		if (op == "home.mode") {
			std::string m = text(j, "id");
			auto now = host_.home_mode();
			// (Home Chooser itself is opened on the TV)
			if (now && now->mode != m && has(HOME_MODES, m) && !mode_note(m, now).blocked && host_.system().root == (int)Root::yes) host_.pick_mode(m);
			return;
		}
		if (op == "answer") {
			// the question the phone shows, not one that has come since
			auto q = host_.question();
			if (q && !q->yes.empty() && q->title == text(j, "title")) host_.answer(flag(j, "on"));
			return;
		}
		if (op == "app.show") {
			for (auto &t : host_.tiles()) if (t.key == key && t.shown != flag(j, "on")) { host_.show(key, flag(j, "on")); break; }
			return;
		}
		UserConfig c = host_.config();
		size_t links = c.links.size();
		why = phone_change(r.body, c, *host_.store, host_.data_dir);
		if (!why.empty()) return;
		host_.save(c);
		if (op == "wall.delete") {
			std::string name = text(j, "name");       // checked by phone_change
			unlink(join_path(own_photos_dir(host_.data_dir), name).c_str());
			unlink(join_path(thumbs_dir(host_.data_dir), name).c_str());
		}
		if (c.links.size() > links && host_.link_added) host_.link_added(c.links.back());
	});
	if (!done) return failure(503, "");
	return why.empty() ? WebResponse{200, "application/json", "{}", false} : failure(400, why);
}

/** A calendar's or a feed's link: opened first, so that a wrong one is said at once and not by an empty card later. For the news a
 *  site's own address will do: its page names its feed. */
WebResponse PhoneApi::add_link (const WebRequest &r) {
	json j = json::parse(r.body, nullptr, false);
	bool feed = j.is_object() && text(j, "op") == "feed.add";
	std::string url = j.is_object() ? text(j, "url") : "", why;
	url = feed ? normalize_feed_url(url) : normalize_calendar_url(url);
	if (!url.empty() && url[0] != '/' && url.find("://") == std::string::npos) url = "https://" + url;
	enum { good, unreachable, other } is = good;
	if (feed ? valid_feed_url(url) : valid_calendar_source(url) && url[0] != '/') {
		HttpResult got = http_get(url, 20, 8 << 20);
		if (!got.ok) is = unreachable;
		else if (!feed) is = got.body.find("BEGIN:VCALENDAR") == std::string::npos ? other : good;
		else if (parse_feed(decode_text(got.body, got.content_type), 0).empty()) {
			std::string named = feed_of_page(got.body, url);
			HttpResult second = named.empty() ? HttpResult() : http_get(named, 20, 2 << 20);
			is = second.ok && !parse_feed(decode_text(second.body, second.content_type), 0).empty() ? good : other;
			if (is == good) url = named;
		}
	}
	if (!host_.on_main([&] {
			if (is == unreachable) why = tr("The TV could not open this link. Check it and try again.", "ТВ не смог открыть эту ссылку. Проверьте её и попробуйте снова.");
			else if (is == other) why = feed ? tr("There is no news feed at this address. Try the site's address with /rss or /feed at the end.", "По этому адресу нет ленты новостей. Попробуйте адрес сайта с /rss или /feed на конце.")
				: tr("There is no calendar at this link. An iCal link is needed; where to get it is said below.", "По этой ссылке нет календаря. Нужна ссылка iCal, где её взять, написано ниже.");
			else {
				UserConfig c = host_.config();
				why = phone_change(json({{"op", feed ? "feed.add" : "calendar.add"}, {"url", url}}).dump(), c, *host_.store, host_.data_dir);
				if (why.empty()) host_.save(c);
			}
		})) return failure(503, "");
	return why.empty() ? WebResponse{200, "application/json", "{}", false} : failure(400, why);
}

WebResponse PhoneApi::add_photo (const WebRequest &r) {
	std::string bad, name = r.query.count("thumb") ? r.query.at("thumb") : "";
	if (!is_jpeg(r.body)) { host_.on_main([&] { bad = tr("The photo could not be added", "Не удалось добавить фото"); }); return failure(400, bad); }
	if (!name.empty()) {
		// the preview of a photo just sent, made by the phone
		if (!photo_name(name) || r.body.size() > (256 << 10) || !file_exists(join_path(own_photos_dir(host_.data_dir), name))) return failure(400, "");
		make_dirs(thumbs_dir(host_.data_dir));
		return write_file(join_path(thumbs_dir(host_.data_dir), name), r.body) ? WebResponse{200, "application/json", "{}", false} : failure(400, "");
	}
	host_.on_main([&] {
		std::string dir = own_photos_dir(host_.data_dir);
		UserConfig c = host_.config();
		std::vector<std::string> l = wallpaper_pictures(c.wallpaper);
		if (own_photos(host_.data_dir).size() >= MAX_PHOTOS || l.size() >= MAX_WALLPAPERS) { bad = fmt(tr("No more than {0} photos", "Не больше {0} фото"), std::to_string(l.size() >= MAX_WALLPAPERS ? MAX_WALLPAPERS : MAX_PHOTOS)); return; }
		make_dirs(dir);
		long long room = free_bytes(dir);
		char at[32];
		time_t now = time(nullptr);
		strftime(at, sizeof at, "%Y%m%d-%H%M%S", localtime(&now));
		for (int i = 1; name.empty() || file_exists(join_path(dir, name)); i++) name = std::string("photo-") + at + "-" + std::to_string(i) + ".jpg";
		if ((room >= 0 && room < (long long)r.body.size() + (20 << 20)) || !write_file(join_path(dir, name), r.body)) { bad = no_room(); return; }
		l.push_back(join_path(dir, name));
		set_wallpaper_pictures(c.wallpaper, l);
		host_.save(c);
		if (host_.show_picture) host_.show_picture(join_path(dir, name));
		logf("phone: a photo added (%zu KB)", r.body.size() >> 10);
	});
	if (!bad.empty() || name.empty()) return failure(400, bad);
	return {200, "application/json", json({{"name", name}}).dump(), false};
}

WebResponse PhoneApi::add_icon (const WebRequest &r) {
	std::string key = r.query.count("key") ? r.query.at("key") : "", why;
	bool known = false;
	host_.on_main([&] {
		for (auto &t : host_.tiles()) known = known || t.key == key;
		std::string file = sha256_hex(r.body).substr(0, 16) + ".png", dir = own_icons_dir(host_.data_dir);
		if (!known || !is_png(r.body) || r.body.size() > MAX_ICON) { why = tr("The photo could not be added", "Не удалось добавить фото"); return; }
		if (!make_dirs(dir) || !write_file(join_path(dir, file), r.body)) { why = no_room(); return; }
		UserConfig c = host_.config();
		c.icons[key] = file;
		if (!has(c.plainIcons, key)) c.plainIcons.push_back(key);          // chosen by hand: shown as it was sent
		host_.save(c);
	});
	return known && why.empty() ? WebResponse{200, "application/json", "{}", false} : failure(400, why);
}

WebResponse PhoneApi::backup () {
	std::string body;
	if (!host_.on_main([&] { body = backup_json(host_.config(), host_.data_dir, host_.version); })) return failure(503, "");
	return {200, "application/json", body, false};
}

WebResponse PhoneApi::restore (const WebRequest &r) {
	UserConfig c;
	std::map<std::string, std::string> icons;
	std::string why;
	bool ok = read_backup(r.body, c, icons);
	host_.on_main([&] {
		if (!ok) { why = tr("This is not a copy of the launcher's settings", "Это не копия настроек лаунчера"); return; }
		std::string dir = own_icons_dir(host_.data_dir), photos = own_photos_dir(host_.data_dir) + "/";
		if (!icons.empty()) make_dirs(dir);
		for (auto &i : icons) if (!write_file(join_path(dir, i.first), i.second)) { why = no_room(); return; }
		// photos of one's own that are not on this TV (they are not in the copy)
		std::vector<std::string> l = wallpaper_pictures(c.wallpaper);
		if (c.wallpaper.mode != "folder") {
			l.erase(std::remove_if(l.begin(), l.end(), [&] (const std::string &p) { return p.rfind(photos, 0) == 0 && !file_exists(p); }), l.end());
			set_wallpaper_pictures(c.wallpaper, l);
		}
		host_.save(c);
		logf("phone: the settings are restored from a copy");
	});
	return why.empty() ? WebResponse{200, "application/json", "{}", false} : failure(400, why);
}

/** The files the page shows: the symbols and fonts of the package, and only the pictures the launcher shows. */
WebResponse PhoneApi::file (const WebRequest &r) {
	std::string path, data;
	auto q = [&] (const char *k) { auto i = r.query.find(k); return i == r.query.end() ? std::string() : i->second; };
	if (r.path.rfind("/glyph/", 0) == 0) {
		std::string name = r.path.substr(7);
		if (name.size() < 5 || name.compare(name.size() - 4, 4, ".png") != 0) return failure(404, "");
		name.resize(name.size() - 4);
		if (!std::all_of(name.begin(), name.end(), [] (char c) { return islower((unsigned char)c) || c == '-'; })) return failure(404, "");
		path = join_path(host_.package_dir, "glyphs/" + name + ".png");
	} else if (r.path == "/font/400" || r.path == "/font/600") {
		// the font of the TV's own screens, which Settings is in; ours when it cannot be read
		bool bold = r.path == "/font/600";
		path = std::string("/usr/share/fonts/LG_Smart_UI-") + (bold ? "SemiBold" : "Regular") + ".ttf";
		if (!file_exists(path)) path = join_path(host_.package_dir, std::string("fonts/inter-") + (bold ? "600" : "400") + ".ttf");
	} else if (r.path == "/wallpaper") host_.on_main([&] { path = host_.picture(); });
	else if (r.path == "/photo" && photo_name(q("name"))) {
		path = join_path(thumbs_dir(host_.data_dir), q("name"));
		if (!file_exists(path)) path = join_path(own_photos_dir(host_.data_dir), q("name"));
	} else if (r.path == "/icon") {
		host_.on_main([&] { for (auto &t : host_.tiles()) if (tag(t.key) == q("key")) path = t.image; });
		if (path.empty() || !(q("logo") == "1" ? host_.logo(path, data) : host_.icon(path, data))) return failure(404, "");
	}
	if (path.empty() || (data.empty() && !read_file(path, data, 16 << 20))) return failure(404, "");
	std::string type = is_png(data) ? "image/png" : is_jpeg(data) ? "image/jpeg" : r.path.rfind("/font/", 0) == 0 ? "font/ttf" : "application/octet-stream";
	return {200, type, data, true};
}
