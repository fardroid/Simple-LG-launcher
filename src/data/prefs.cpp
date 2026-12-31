#include "data/prefs.h"

#include "data/feeds.h"
#include "data/homemode.h"
#include "data/idle_off.h"
#include "i18n/i18n.h"
#include "ui/themes.inc"

#include <algorithm>
#include <memory>

const std::vector<int> INTERVAL_VALUES = {10, 30, 60, 300, 900, 1800, 3600};
const std::vector<std::string> CLOCK_FONT_IDS = {"inter", "tv", "poppins", "oswald", "mono", "serif"};

std::string icon_style_text (std::string v) {
	return v == "dark" ? tr("Dark tiles", "Тёмные плитки") : v == "light" ? tr("Light tiles", "Светлые плитки") : v == "accent" ? tr("Theme colour", "В цвет темы") : v == "glass" ? tr("Glass", "Стекло") : tr("As they are", "Как есть");
}

namespace {

using Get = std::function<bool(const UserConfig &)>;
template <class T> using Getter = std::function<T(const UserConfig &)>;
template <class T> using Setter = std::function<UserConfig(UserConfig, T)>;

int delta (Press p) { return p == Press::left ? -1 : 1; }

std::vector<Pref> group (const std::string &heading, std::vector<Pref> rows) {
	for (auto &p : rows) p.group = heading;
	return rows;
}
Pref only (Get when, Pref p) { p.when = when; return p; }

Pref toggle (const char *id, const char *tab, std::string label, std::string description, Getter<bool> get, Setter<bool> set) {
	Pref p;
	p.id = id; p.tab = tab; p.label = label; p.description = description; p.kind = "toggle";
	p.on = get;
	p.change = [get, set] (const UserConfig &c, Press press) { return press == Press::ok ? set(c, !get(c)) : c; };   // arrows leave switches alone
	return p;
}

template <class T>
Pref choice (const char *id, const char *tab, std::string label, std::string description, std::vector<T> values, Getter<T> get, Setter<T> set, std::function<std::string(T)> text) {
	Pref p;
	p.id = id; p.tab = tab; p.label = label; p.description = description; p.kind = "choice";
	p.text = [get, text] (const UserConfig &c, const SystemInfo &) { return text(get(c)); };
	p.change = [values, get, set] (const UserConfig &c, Press press) { return set(c, step_value(values, get(c), delta(press), press == Press::ok)); };
	return p;
}

Pref range (const char *id, const char *tab, std::string label, std::string description, const Range &r, Getter<int> get, Setter<int> set, std::function<std::string(int)> text) {
	return choice<int>(id, tab, label, description, range_values(r), get, set, text);
}

Pref action (const char *id, const char *tab, std::string label, std::string description, std::function<std::string(const UserConfig &, const SystemInfo &)> text, bool opens = true) {
	Pref p;
	p.id = id; p.tab = tab; p.label = label; p.description = description; p.kind = "action"; p.opens = opens;
	p.text = text;
	return p;
}

/** A row that deletes or uninstalls: drawn in red, with its glyph at the end. */
Pref danger (Pref p, const char *icon) {
	p.danger = true;
	p.icon = icon;
	return p;
}

std::string pct (int v) { return std::to_string(v) + "%"; }
std::string px (int v) { return std::to_string(v) + " px"; }

std::string base_name (const std::string &path) {
	std::string p = path;
	while (p.size() > 1 && p.back() == '/') p.pop_back();
	size_t slash = p.rfind('/');
	return slash == std::string::npos ? p : p.substr(slash + 1);
}

std::string labels_of (const UserConfig &c) { return !c.showLabels ? "none" : c.labelsSelectedOnly ? "selected" : "all"; }
std::string labels_text (std::string v) { return v == "none" ? tr("None", "Нет") : v == "selected" ? tr("Selected only", "Только у выбранной") : tr("All", "У всех"); }
std::string shift_text (std::string v) { return v == "on" ? tr("On", "Вкл.") : v == "off" ? tr("Off", "Выкл.") : tr("Auto", "Авто"); }
std::string dim_text (std::string v) { return v == "night" ? tr("At night", "Ночью") : v == "always" ? tr("Always", "Всегда") : tr("Off", "Выкл."); }
std::string glass_text (std::string v) { return v == "liquid" ? tr("Liquid", "Жидкое") : v == "frost" ? tr("Frosted", "Матовое") : tr("Off", "Выкл."); }
std::string plate_text (std::string v) { return v == "light" ? tr("Light", "Светлая") : v == "dark" ? tr("Dark", "Тёмная") : v == "neutral" ? tr("Neutral", "Нейтральная") : v == "none" ? tr("Off", "Выкл.") : tr("Auto", "Авто"); }
std::string detail_text (int v) { return v == 0 ? tr("Brief", "Кратко") : v == 1 ? tr("Usual", "Обычно") : tr("Full", "Подробно"); }
std::string theme_text (std::string v) { const ThemeColors &t = theme_colors(v); return tr(t.en, t.ru); }
std::vector<std::string> theme_list () {
	std::vector<std::string> out;
	for (const auto &t : THEMES) out.push_back(t.id);
	return out;
}
std::string format_text (std::string v) { return v == "12h" ? tr("12-hour (AM/PM)", "12-часовой (AM/PM)") : v == "24h" ? tr("24-hour", "24-часовой") : tr("Same as the TV", "Как на ТВ"); }
std::string weight_text (int v) {
	return v == 300 ? tr("Light", "Лёгкий", "Light (weight)") : v == 400 ? tr("Regular", "Обычный") : v == 500 ? tr("Medium", "Средний") : v == 600 ? tr("Bold", "Жирный") : tr("Thin", "Тонкий");
}

using SV = std::vector<std::string>;

std::vector<Pref> weather_prefs () {
	return group(tr("Weather", "Погода"), {
		toggle("weatherOn", "widgets", tr("Show the weather", "Показывать погоду"), tr("The temperature and the forecast, on their own card.", "Температура и погода под датой."),
			[] (const UserConfig &c) { return c.weather.on; }, [] (UserConfig c, bool v) { c.weather.on = v && c.weather.city.has_value(); return c; }),
		action("weatherCity", "widgets", tr("City", "Город"), tr("Pick a city from the list, or search for any place by name. Needs the internet.", "Выберите город из списка или найдите любое место по названию. Нужен интернет."),
			[] (const UserConfig &c, const SystemInfo &) { return c.weather.city ? c.weather.city->name : tr("Not chosen", "Не выбран"); }),
		choice<std::string>("weatherUnit", "widgets", tr("Temperature unit", "Единицы температуры"), tr("Degrees Celsius or Fahrenheit.", "Градусы Цельсия или Фаренгейта."),
			SV{"c", "f"}, [] (const UserConfig &c) { return c.weather.unit; }, [] (UserConfig c, std::string v) { c.weather.unit = v; return c; },
			[] (std::string v) { return v == "f" ? tr("Fahrenheit (°F)", "Фаренгейт (°F)") : tr("Celsius (°C)", "Цельсий (°C)"); }),
		only([] (const UserConfig &c) { return c.weather.on; },
			choice<int>("weatherDetail", "widgets", tr("Detail", "Подробность"), tr("Brief: the temperature and the sky now. Usual: and the next days under it. Full: and the day by hours, a smaller card for the first two.", "Кратко: температура и погода сейчас. Обычно: и следующие дни под ними. Подробно: и погода по часам; при первых двух карточка меньше."),
				{0, 1, 2}, [] (const UserConfig &c) { return c.weather.detail; }, [] (UserConfig c, int v) { c.weather.detail = v; return c; }, detail_text))
	});
}

std::vector<Pref> calendar_prefs () {
	return group(tr("Calendar", "Календарь"), {
		toggle("calendarOn", "widgets", tr("Show the calendar", "Показывать календарь"), tr("The day's events in the top right of the home screen.", "События дня в правом верхнем углу главного экрана."),
			[] (const UserConfig &c) { return c.calendar.on; }, [] (UserConfig c, bool v) { c.calendar.on = v && !c.calendar.sources.empty(); return c; }),
		action("calendarUrl", "widgets", tr("Calendars", "Календари"), tr("iCal links from Google Calendar, .ics files or a whole folder. Several calendars can be shown at once.", "Ссылки в формате iCal из Google Календаря, файлы .ics или целая папка. Можно подключить несколько календарей сразу."),
			[] (const UserConfig &c, const SystemInfo &) { return !c.calendar.sources.empty() ? count((long)c.calendar.sources.size(), "calendar", "calendars", "календарь", "календаря", "календарей") : tr("None", "Не задан", "None (calendars)"); })
	});
}

std::vector<Pref> news_prefs () {
	return group(tr("News", "Новости"), {
		toggle("newsOn", "widgets", tr("Show the news", "Показывать новости"), tr("Headlines on their own card. OK on a headline shows it with a QR code to read it on your phone. The TV reads most news sites through the Homebrew Channel (root).", "Заголовки на отдельной карточке. OK на заголовке показывает его с QR-кодом, чтобы дочитать на телефоне. Большинство новостных сайтов ТВ читает через Homebrew Channel (нужен рут)."),
			[] (const UserConfig &c) { return c.news.on; }, [] (UserConfig c, bool v) { c.news.on = v && (c.news.google || !c.news.feeds.empty()); return c; }),
		toggle("newsGoogle", "widgets", tr("Google News", "Google Новости"), tr("The top stories of the chosen country, in the launcher's language when the country has an edition in it.", "Главные новости выбранной страны — на языке лаунчера, если у страны есть такая редакция."),
			[] (const UserConfig &c) { return c.news.google; }, [] (UserConfig c, bool v) { c.news.google = v; c.news.on = c.news.on && (v || !c.news.feeds.empty()); return c; }),
		only([] (const UserConfig &c) { return c.news.google; },
			action("newsCountry", "widgets", tr("Country", "Страна"), tr("Whose top stories Google News shows. At first, the TV's country, or the country of the launcher's language.", "Чьи главные новости показывает Google Новости. Сначала — страна ТВ или страна языка лаунчера."),
				[] (const UserConfig &c, const SystemInfo &info) { return country_name(country_of(c.news.country, info.tv_tag, lang()), lang()); })),
		action("newsFeeds", "widgets", tr("Your feeds", "Свои ленты"), tr("Addresses of RSS or Atom feeds of any site, shown together with Google News or instead of it.", "Адреса RSS- или Atom-лент любых сайтов. Показываются вместе с Google Новостями или вместо них."),
			[] (const UserConfig &c, const SystemInfo &) { return !c.news.feeds.empty() ? count((long)c.news.feeds.size(), "feed", "feeds", "лента", "ленты", "лент") : tr("None", "Нет", "None (feeds)"); })
	});
}

std::vector<Pref> quote_prefs () {
	return group(tr("Quote of the day", "Фраза дня"), {
		toggle("quoteOn", "widgets", tr("Show the quote of the day", "Показывать фразу дня"), tr("A quote from Wikiquote in the launcher's language, a new one every day.", "Цитата из Викицитатника на языке лаунчера, каждый день новая."),
			[] (const UserConfig &c) { return c.quote.on; }, [] (UserConfig c, bool v) { c.quote.on = v; return c; })
	});
}

void append (std::vector<Pref> &out, const std::vector<Pref> &more) { out.insert(out.end(), more.begin(), more.end()); }

std::vector<Pref> base_prefs () {
	std::vector<Pref> out;
	Get slideshow = [] (const UserConfig &c) { return c.wallpaper.mode == "folder" || c.wallpaper.mode == "pictures"; };
	// ----- Appearance -----
	out.push_back(choice<std::string>("theme", "look", tr("Colour theme", "Цветовая тема"), tr("The background when there is no picture, the colours of the text, the cards and the app tiles, and of these screens. OLED black leaves unused pixels off.", "Фон без картинки, цвета текста, виджетов, плиток приложений и этих экранов. Чёрная тема не зажигает лишние пиксели OLED."),
		theme_list(), [] (const UserConfig &c) { return c.theme; }, [] (UserConfig c, std::string v) { c.theme = v; return c; }, theme_text));
	append(out, group(tr("App row", "Ряд приложений"), {
		range("iconScale", "look", tr("Icon size", "Размер значков"), tr("How big the app tiles are.", "Насколько крупные плитки приложений."),
			ranges::iconScale, [] (const UserConfig &c) { return c.iconScale; }, [] (UserConfig c, int v) { c.iconScale = v; return c; }, pct),
		choice<std::string>("iconStyle", "look", tr("Icon style", "Стиль иконок"), tr("As they are, or only their logos in one colour, on tiles that are all the same. Glass: the tiles are of the same glass as the widgets, with its settings.", "Как есть или одни логотипы одного цвета на одинаковых плитках. Стекло: плитки из того же стекла, что и виджеты, с теми же настройками."),
			ICON_STYLES, [] (const UserConfig &c) { return c.iconStyle; }, [] (UserConfig c, std::string v) { c.iconStyle = v; return c; }, icon_style_text),
		choice<std::string>("showLabels", "look", tr("App names", "Названия приложений"), tr("A name under each tile, only under the selected one, or none (only the icons).", "Подпись под каждой плиткой, только под выбранной или никакой (только значки)."),
			SV{"all", "selected", "none"}, labels_of, [] (UserConfig c, std::string v) { c.showLabels = v != "none"; c.labelsSelectedOnly = v == "selected"; return c; }, labels_text),
		range("sideMargin", "look", tr("Side margin", "Поля по бокам"), tr("Space left and right of the row.", "Отступ слева и справа от ряда."),
			ranges::sideMargin, [] (const UserConfig &c) { return c.sideMargin; }, [] (UserConfig c, int v) { c.sideMargin = v; return c; }, px),
		range("bottomMargin", "look", tr("Bottom margin", "Поле снизу"), tr("Space below the row.", "Отступ под рядом."),
			ranges::bottomMargin, [] (const UserConfig &c) { return c.bottomMargin; }, [] (UserConfig c, int v) { c.bottomMargin = v; return c; }, px),
		// on its own: with the widgets' plates off too (its colour is then Auto), with their glass
		toggle("rowPlate", "look", tr("Row background", "Подложка ряда"), tr("A plate under the row of apps, as under the widgets. It is as long as the row and moves with it.", "Подложка под рядом приложений, как у виджетов. Она длиной с ряд и прокручивается вместе с ним."),
			[] (const UserConfig &c) { return c.rowPlate; }, [] (UserConfig c, bool v) { c.rowPlate = v; return c; })
	}));
	append(out, group(tr("Widgets", "Виджеты"), {
		choice<std::string>("clockFont", "look", tr("Font", "Шрифт"), tr("For the clock, the date, the weather and the calendar. \"TV font\" is built into the TV; the others come with the launcher.", "Для часов, даты, погоды и календаря. «Шрифт ТВ» встроен в телевизор, остальные идут с лаунчером."),
			CLOCK_FONT_IDS, [] (const UserConfig &c) { return c.clock.font; }, [] (UserConfig c, std::string v) { c.clock.font = v; return c; }, font_label),
		choice<int>("clockWeight", "look", tr("Clock weight", "Толщина цифр часов"), tr("From thin to bold digits.", "От тонких до жирных цифр."),
			{200, 300, 400, 500, 600}, [] (const UserConfig &c) { return c.clock.weight; }, [] (UserConfig c, int v) { c.clock.weight = v; return c; }, weight_text),
		range("cardSize", "look", tr("Text size", "Размер текста"), tr("All the text on the weather and calendar cards.", "Весь текст на виджетах погоды и календаря."),
			ranges::cardSize, [] (const UserConfig &c) { return c.cardSize; }, [] (UserConfig c, int v) { c.cardSize = v; return c; }, pct),
		choice<std::string>("plates", "look", tr("Card background", "Подложка виджетов"), tr("Light or dark, in the theme's hue. Neutral: only the glass. Auto: light or dark by the picture behind. Off: the text right on the picture, with a shadow.", "Светлая или тёмная — в оттенке темы. Нейтральная — только стекло. Авто — светлая или тёмная по картинке за виджетами. Выкл. — текст прямо на картинке, с тенью."),
			SV{"none", "auto", "light", "neutral", "dark"}, [] (const UserConfig &c) { return c.plates; }, [] (UserConfig c, std::string v) { c.plates = v; return c; }, plate_text),
		// the glass of every plate: the widgets' and the row's (shown while either has one)
		only([] (const UserConfig &c) { return c.wallpaper.mode != "gradient" && (c.plates != "none" || c.rowPlate || c.iconStyle == "glass"); },
			choice<std::string>("glass", "look", tr("Glass", "Стекло"), tr("Frosted: the cards blur the picture behind them. Liquid: they also bend it at their edges, like thick glass.", "Матовое: виджеты размывают картинку под собой. Жидкое: ещё и преломляют её у краёв, как толстое стекло."),
				SV{"off", "frost", "liquid"}, [] (const UserConfig &c) { return c.glass ? c.glassKind : std::string("off"); },
				[] (UserConfig c, std::string v) { c.glass = v != "off"; if (v != "off") c.glassKind = v; return c; }, glass_text)),
		only([] (const UserConfig &c) { return c.wallpaper.mode != "gradient" && c.glass && (c.plates != "none" || c.rowPlate || c.iconStyle == "glass"); },
			range("frost", "look", tr("Frost", "Матовость"), tr("How much the glass blurs the picture behind it: 100% is the most; off leaves it clear, so that liquid glass only bends it.", "Насколько стекло размывает картинку под собой: 100% — сильнее всего; если выключить, стекло прозрачное, и жидкое стекло только преломляет картинку."),
				ranges::frost, [] (const UserConfig &c) { return c.frost; }, [] (UserConfig c, int v) { c.frost = v; return c; }, [] (int v) { return v == 0 ? tr("Off", "Выкл.") : pct(v); })),
		toggle("shadows", "look", tr("Shadows", "Тени"), tr("A soft shadow under the clock and the cards. Without it the TV has a little less to draw.", "Мягкая тень под часами и виджетами. Без неё ТВ рисует экран чуть легче."),
			[] (const UserConfig &c) { return c.shadows; }, [] (UserConfig c, bool v) { c.shadows = v; return c; }),
		choice<std::string>("pixelShift", "look", tr("Pixel shift (OLED)", "Сдвиг пикселей (OLED)"), tr("The clock, the cards and the apps move a few pixels once a minute, so an OLED screen does not keep the same picture on the same pixels for hours. Auto: on when the TV is an OLED (by its model name).", "Часы, виджеты и приложения раз в минуту сдвигаются на несколько пикселей, чтобы OLED-экран часами не держал одно и то же изображение на одних пикселях. Авто: включается, если ТВ — OLED (по названию модели)."),
			SV{"auto", "on", "off"}, [] (const UserConfig &c) { return c.pixelShift; }, [] (UserConfig c, std::string v) { c.pixelShift = v; return c; }, shift_text)
	}));

	// ----- Widgets: where they stand, then the clock, the weather and the calendar -----
	Pref arrange = action("arrange", "widgets", tr("Arrange the widgets", "Расставить виджеты"),
		tr("Move the widgets and change their size with the remote, right on the home screen: arrows choose one, OK picks it up, OK again sizes it, OK puts it down; Back undoes. Or hold OK on a widget: it is picked up at once.",
			"Двигайте виджеты и меняйте их размер пультом прямо на главном экране: стрелки выбирают виджет, OK — взять, ещё OK — размер, ещё OK — положить; Назад отменяет. Или удержите OK на виджете — он сразу окажется в руке."),
		[] (const UserConfig &c, const SystemInfo &) { return c.layout.custom ? tr("Your own", "Своя") : tr("Automatic", "Автоматически"); });
	Pref automatic = action("autoLayout", "widgets", tr("Arrange them automatically", "Расставить автоматически"),
		tr("The widgets go back to where the launcher puts them by itself.", "Виджеты вернутся туда, где их ставит сам лаунчер."),
		[] (const UserConfig &, const SystemInfo &) { return std::string(); }, false);
	automatic.when = [] (const UserConfig &c) { return c.layout.custom; };
	append(out, group(tr("Layout", "Расстановка"), {arrange, automatic}));
	append(out, group(tr("Clock", "Часы"), {
		choice<std::string>("clockFormat", "widgets", tr("Format", "Формат"), tr("12-hour, 24-hour, or the same as the TV.", "12 или 24 часа, или как на ТВ."),
			SV{"24h", "12h", "tv"}, [] (const UserConfig &c) { return c.clockFormat; }, [] (UserConfig c, std::string v) { c.clockFormat = v; return c; }, format_text),
		// placed by hand, the clock's card decides the digits' size (Arrange the widgets)
		only([] (const UserConfig &c) { return !c.layout.custom; },
			range("clockSize", "widgets", tr("Size", "Размер"), tr("The height of the digits.", "Высота цифр."),
				ranges::clockSize, [] (const UserConfig &c) { return c.clock.size; }, [] (UserConfig c, int v) { c.clock.size = v; return c; }, px)),
		toggle("showDate", "widgets", tr("Show the date", "Показывать дату"), tr("The weekday and the date beside the time.", "День недели и дата рядом со временем."),
			[] (const UserConfig &c) { return c.clock.showDate; }, [] (UserConfig c, bool v) { c.clock.showDate = v; return c; }),
		only([] (const UserConfig &c) { return c.clock.showDate; },
			range("dateSize", "widgets", tr("Date size", "Размер даты"), tr("The size of the weekday and the date.", "Размер дня недели и даты."),
				ranges::dateSize, [] (const UserConfig &c) { return c.clock.dateSize; }, [] (UserConfig c, int v) { c.clock.dateSize = v; return c; }, pct))
	}));

	// ----- Wallpaper -----
	out.push_back(action("wallpaper", "wallpaper", tr("Picture", "Картинка"), tr("One picture, or a folder of pictures as a slideshow, from a USB drive or the TV's storage.", "Одна картинка или папка с картинками для слайд-шоу, с USB-накопителя или из памяти ТВ."),
		[] (const UserConfig &c, const SystemInfo &info) {
			return c.wallpaper.mode == "gradient" ? tr("None", "Нет") : c.wallpaper.mode == "pictures" ? count((long)c.wallpaper.paths.size(), "picture", "pictures", "картинка", "картинки", "картинок")
				: !info.picture_title.empty() ? info.picture_title : base_name(c.wallpaper.path);
		}));
	append(out, group(tr("Slideshow", "Слайд-шоу"), {
		only(slideshow, choice<int>("interval", "wallpaper", tr("Change every", "Менять каждые"), tr("How long each picture stays on screen.", "Сколько каждая картинка остаётся на экране."),
			INTERVAL_VALUES, [] (const UserConfig &c) { return c.wallpaper.intervalSec; }, [] (UserConfig c, int v) { c.wallpaper.intervalSec = v; return c; }, interval_text)),
		only(slideshow, toggle("shuffle", "wallpaper", tr("Shuffle", "Перемешивать"), tr("Random order. Off: in alphabetical order.", "Случайный порядок. Если выключено, по алфавиту."),
			[] (const UserConfig &c) { return c.wallpaper.shuffle; }, [] (UserConfig c, bool v) { c.wallpaper.shuffle = v; return c; }))
	}));
	Get picture = [] (const UserConfig &c) { return c.wallpaper.mode != "gradient"; };
	append(out, group(tr("Brightness", "Яркость"), {
		only(picture, choice<std::string>("dim", "wallpaper", tr("Dim the picture", "Затемнять картинку"), tr("Darkens the wallpaper, so it is easier on the eyes and the text stands out. At night: from sunset to sunrise in the weather's city (it darkens gradually over the dusk); with no city chosen, from 19:00 to 7:00.", "Делает обои темнее: глазам спокойнее, текст заметнее. Ночью: от заката до рассвета в городе погоды (темнеет постепенно, пока идут сумерки); если город не выбран, с 19:00 до 7:00."),
			SV{"off", "night", "always"}, [] (const UserConfig &c) { return c.wallpaper.dim; }, [] (UserConfig c, std::string v) { c.wallpaper.dim = v; return c; }, dim_text)),
		only([] (const UserConfig &c) { return c.wallpaper.mode != "gradient" && c.wallpaper.dim != "off"; },
			range("dimStrength", "wallpaper", tr("Dimming", "Затемнение"), tr("How much darker the picture gets.", "Насколько картинка становится темнее."),
				ranges::dimStrength, [] (const UserConfig &c) { return c.wallpaper.dimStrength; }, [] (UserConfig c, int v) { c.wallpaper.dimStrength = v; return c; }, pct))
	}));

	append(out, group(tr("Screen saver", "Заставка"), {
		choice<int>("saver", "wallpaper", tr("Screen saver", "Заставка"), tr("After this long without a key, only the wallpaper stays on the screen. Any key brings everything back.", "Через это время без нажатий на экране остаются одни обои. Любая кнопка возвращает всё."),
			SAVER_MINUTES, [] (const UserConfig &c) { return c.saverMinutes; }, [] (UserConfig c, int v) { c.saverMinutes = v; return c; },
			[] (int m) { return m == 0 ? tr("Off", "Выкл.") : fmt(tr("After {0}", "Через {0}"), interval_text(m * 60)); })
	}));

	// ----- Home screen -----
	out.push_back(action("phone", "home", tr("Set up from a phone", "Настроить с телефона"),
		tr("Shows a code to scan: the apps, the wallpaper, calendars, news and the city can then be set in the phone's browser, in the same network. Nothing to install on the phone.",
			"Покажет код: отсканируйте его, и приложения, обои, календари, новости и город можно настроить в браузере телефона в той же сети. На телефон ничего ставить не нужно."),
		[] (const UserConfig &, const SystemInfo &) { return std::string(); }));
	out.push_back(action("language", "home", tr("Language", "Язык"), tr("The language of the launcher. \"Same as the TV\" follows the TV's own language.", "Язык лаунчера. «Как на ТВ» следует языку самого телевизора."),
		[] (const UserConfig &c, const SystemInfo &) { return lang_name(c.language); }));
	out.push_back(toggle("pointer", "home", tr("Magic Remote pointer", "Курсор Magic Remote"),
		tr("Off: the pointer does not show in the launcher, and OK always acts on the selected item. The wheel still scrolls. In other apps the pointer works as before.",
			"Если выключено, курсора в лаунчере нет, а OK всегда нажимает выбранный элемент. Колесо продолжает листать. В других приложениях курсор работает как обычно."),
		[] (const UserConfig &c) { return c.pointer; }, [] (UserConfig c, bool v) { c.pointer = v; return c; }));
	out.push_back(toggle("navSound", "home", tr("Navigation sound", "Звук навигации"),
		tr("A soft click when the arrows move the selection in the launcher.", "Тихий щелчок, когда стрелки двигают выделение в лаунчере."),
		[] (const UserConfig &c) { return c.navSound; }, [] (UserConfig c, bool v) { c.navSound = v; return c; }));
	out.push_back(action("resetLook", "home", tr("Reset look and clock", "Сбросить вид и часы"), tr("Sizes, margins, cards and the clock go back to how they were at first. Apps, wallpaper, weather and calendars stay.", "Размеры, поля, карточки и часы вернутся к начальным. Приложения, обои, погода и календари останутся."),
		[] (const UserConfig &, const SystemInfo &) { return std::string(); }, false));
	append(out, group(tr("Opening the launcher", "Запуск лаунчера"), {
		action("homeMethod", "home", tr("How the launcher opens", "Как открывается лаунчер"), tr("Whether the Home button and Back out of the last app open the launcher, and in which way. Each way with its pros and cons.", "Открывают ли лаунчер кнопка Home и выход из последнего приложения, и каким способом. У каждого способа свои плюсы и минусы."),
			[] (const UserConfig &, const SystemInfo &info) { return mode_short(info.home_mode); })
	}));
	append(out, group(tr("Reset and removal", "Сброс и удаление"), {
		toggle("wipeOnUninstall", "home", tr("Delete the data when the launcher is uninstalled", "Удалять данные при удалении лаунчера"),
			tr("When the launcher is uninstalled other than with the button below, its settings, downloaded photos, calendar links and wallpapers folder are deleted at the TV's next full start. Off: only what the TV needs to work as before is taken back.",
				"Если лаунчер удалят не кнопкой ниже, при следующем полном старте ТВ удалятся его настройки, скачанные фото, ссылки календарей и папка обоев. Если выключено, вернётся только то, что нужно ТВ для нормальной работы."),
			[] (const UserConfig &c) { return c.wipeOnUninstall; }, [] (UserConfig c, bool v) { c.wipeOnUninstall = v; return c; }),
		danger(action("resetLauncher", "home", tr("Reset the launcher", "Сбросить лаунчер"),
			tr("Everything back to as just installed: settings, calendar links, the wallpapers folder and downloaded photos are deleted, and the way of opening is switched off. Without root, only the launcher's own data.",
				"Всё как после установки: удаляются настройки, ссылки календарей, папка обоев и скачанные фото, способ открытия выключается. Без рута только данные самого лаунчера."),
			[] (const UserConfig &, const SystemInfo &) { return std::string(); }, false), "reset"),
		danger(action("uninstallLauncher", "home", tr("Uninstall the launcher", "Удалить лаунчер"),
			tr("Switches off the way of opening, uninstalls the launcher and deletes everything it put on the TV, with its data, the calendar links and the wallpapers folder.",
				"Выключает способ открытия, удаляет лаунчер и всё, что он поставил на ТВ, вместе с данными, ссылками календарей и папкой обоев."),
			[] (const UserConfig &, const SystemInfo &) { return std::string(); }, false), "trash")
	}));
	Pref about;
	about.id = "about"; about.tab = "home"; about.label = "Simple LG launcher"; about.kind = "info";
	about.description = tr("A native home screen for LG TVs. github.com/fardroid/Simple-LG-launcher", "Нативный главный экран для телевизоров LG. github.com/fardroid/Simple-LG-launcher");
	about.text = [] (const UserConfig &, const SystemInfo &info) { return info.version; };
	Pref check = toggle("checkUpdates", "home", tr("Check for new versions", "Проверять новые версии"),
		tr("Once a day the launcher looks on GitHub for a newer version. It is downloaded and installed only when you ask.", "Раз в день лаунчер ищет на GitHub новую версию. Скачивается и ставится она, только когда вы попросите."),
		[] (const UserConfig &c) { return c.checkUpdates; }, [] (UserConfig c, bool v) { c.checkUpdates = v; return c; });
	// under the setting: a look by hand, then the new version (download it, then install it)
	using Step = UpdateState::Step;
	Pref update = action("update", "home", "", tr("The new version is downloaded from GitHub, checked, and installed the way the Homebrew Channel installs it. The launcher then starts again.",
		"Новая версия скачивается с GitHub, проверяется и ставится так же, как это делает Homebrew Channel. Потом лаунчер запускается заново."),
		[] (const UserConfig &, const SystemInfo &info) {
			const UpdateState &u = info.update;
			if (u.checking) return std::string();
			if (u.step == Step::downloading) return std::to_string((int)(u.progress * 100)) + "%";
			if (u.step == Step::ready) return tr("Install", "Установить");
			if (u.step == Step::available) return tr("Download", "Скачать");
			if (u.step == Step::failed || u.unreachable) return tr("Try again", "Ещё раз");
			return tr("Check", "Проверить");
		}, false);
	update.shown = [] (const UserConfig &c, const SystemInfo &) { return c.checkUpdates; };
	update.label_of = [] (const SystemInfo &info) {
		const UpdateState &u = info.update;
		const std::string &v = u.info.version;
		if (u.checking) return tr("Looking for a new version…", "Ищу новую версию…");
		if (u.step == Step::downloading) return fmt(tr("Downloading version {0}…", "Скачиваю версию {0}…"), {v});
		if (u.step == Step::ready) return fmt(tr("Version {0} is ready to install", "Версия {0} готова к установке"), {v});
		if (u.step == Step::failed) return fmt(tr("Version {0} could not be downloaded", "Не удалось скачать версию {0}"), {v});
		if (u.step == Step::available) return fmt(tr("Version {0} is out", "Вышла версия {0}"), {v});
		if (u.unreachable) return tr("Could not reach GitHub", "Не удалось связаться с GitHub");
		if (u.latest) return tr("This is the latest version", "Установлена последняя версия");
		return tr("Check for a new version", "Проверить наличие новой версии");
	};
	update.progress_of = [] (const SystemInfo &info) { return info.update.step == Step::downloading ? (float)info.update.progress : -1.f; };
	// what the new version brings, in the row itself: seen as soon as Settings opens on it, before anything is pressed
	update.notes_of = [] (const SystemInfo &info) {
		const UpdateState &u = info.update;
		if (u.step == Step::none || u.checking) return std::vector<std::string>();
		return whats_new(u.info.news, info.version, u.info.version, lang());
	};
	append(out, group(tr("About", "О лаунчере"), {about, check, update}));
	// the last row of all
	Pref restart = action("restartTv", "home", tr("Restart the TV", "Перезагрузить ТВ"), tr("A full restart of the TV, not standby. Takes about a minute.", "Полная перезагрузка телевизора, а не переход в режим ожидания. Занимает около минуты."),
		[] (const UserConfig &, const SystemInfo &) { return std::string(); }, false);
	restart.icon = "restart";
	Pref sleep = action("sleepTimer", "home", tr("Sleep timer", "Таймер сна"), tr("Switches the TV off after the time you choose, whatever app is open. OK on the clock of the home screen opens it too.",
		"Выключит телевизор через выбранное время, какое бы приложение ни было открыто. Открывается и нажатием OK на часах главного экрана."),
		[] (const UserConfig &, const SystemInfo &info) { return info.sleep_at.empty() ? tr("Off", "Выкл.") : fmt(tr("At {0}", "В {0}"), info.sleep_at); });
	sleep.shown = [] (const UserConfig &, const SystemInfo &info) { return !info.no_sleep_timer; };
	Pref idle = action("idleOff", "home", tr("Auto off when idle", "Автовыключение при бездействии"),
		tr("Switches the TV off when the remote is not touched and there is no video or sound; not on the inputs or in live TV.",
			"Выключит ТВ, если пульт не трогали и нет ни видео, ни звука; на входах и в прямом эфире не действует."),
		[] (const UserConfig &c, const SystemInfo &) { return idle_minutes_text(c.idleOffMinutes); });
	Pref tv_idle = action("tvIdleOff", "home", tr("Auto Power Off (LG)", "Автоотключение питания (LG)"),
		tr("The TV's own setting: switches it off when the remote is not touched for this long, even in the middle of a film.",
			"Настройка самого ТВ: выключит его, если столько времени не трогать пульт, даже посреди фильма."),
		[] (const UserConfig &, const SystemInfo &info) { return idle_hours_text(std::max(0, info.tv_idle_hours)); });
	tv_idle.shown = [] (const UserConfig &, const SystemInfo &info) { return info.tv_idle_hours >= 0; };
	append(out, group(tr("TV power", "Питание ТВ"), {sleep, idle, tv_idle, restart}));
	return out;
}

std::string built_lang;
std::vector<Pref> built;

}  // namespace

std::string mode_short (const std::string &mode) {
	return mode.empty() ? tr("Unknown", "Неизвестно") : mode == "default" ? tr("Home app", "Штатно") : mode == "mount" ? tr("Swap", "Подмена") : mode == "helper" ? tr("Helper", "Помощник") : mode == "chooser" ? "Home Chooser" : tr("Off", "Выкл.");
}

std::string interval_text (int seconds) {
	if (seconds < 60) return count(seconds, "second", "seconds", "секунда", "секунды", "секунд");
	if (seconds < 3600) return count(seconds / 60, "minute", "minutes", "минута", "минуты", "минут");
	return count(seconds / 3600, "hour", "hours", "час", "часа", "часов");
}

std::string font_label (const std::string &id) {
	if (id == "tv") return tr("TV font", "Шрифт ТВ");
	if (id == "poppins") return tr("Poppins (rounded)", "Poppins (округлый)");
	if (id == "oswald") return tr("Oswald (narrow)", "Oswald (узкий)");
	if (id == "mono") return tr("Roboto Mono (digital)", "Roboto Mono (цифровой)");
	if (id == "serif") return tr("Cormorant (elegant serif)", "Cormorant (изящный с засечками)");
	return tr("Inter (default)", "Inter (по умолчанию)");
}

UserConfig reset_look (const UserConfig &c) {
	UserConfig d, first = fresh_config(), out = c;
	out.theme = d.theme;
	out.iconScale = d.iconScale;
	out.iconStyle = d.iconStyle;
	out.showLabels = true;
	out.labelsSelectedOnly = false;
	out.sideMargin = d.sideMargin;
	out.bottomMargin = d.bottomMargin;
	out.cardSize = d.cardSize;
	// the cards as a new install has them
	out.plates = first.plates;
	out.glass = first.glass;
	out.glassKind = first.glassKind;
	out.frost = first.frost;
	out.shadows = true;
	out.rowPlate = true;
	out.clockFormat = "24h";
	out.clock = ClockConfig();
	return out;
}

const std::vector<Pref> &prefs () {
	if (built.empty() || built_lang != lang()) {
		built_lang = lang();
		built = base_prefs();
		append(built, weather_prefs());
		append(built, calendar_prefs());
		append(built, news_prefs());
		append(built, quote_prefs());
	}
	return built;
}

const Pref *find_pref (const std::string &id) {
	for (auto &p : prefs()) if (p.id == id) return &p;
	return nullptr;
}

std::vector<OptionItem> options_for (const std::string &tab, const UserConfig &c, const SystemInfo &info) {
	std::vector<OptionItem> out;
	for (auto &p : prefs()) {
		if (p.tab != tab || (p.when && !p.when(c)) || (p.shown && !p.shown(c, info))) continue;
		OptionItem o;
		o.id = p.id; o.label = p.label; o.description = p.description; o.group = p.group; o.kind = p.kind; o.opens = p.opens; o.icon = p.icon; o.danger = p.danger;
		if (p.kind == "toggle" && p.on) o.value = p.on(c) ? 1 : 0;
		if (p.kind != "toggle" && p.text) o.valueText = p.text(c, info);
		o.stepper = p.kind == "choice";
		if (p.label_of) o.label = p.label_of(info);
		if (p.progress_of) o.progress = p.progress_of(info);
		if (p.notes_of) { o.notes = p.notes_of(info); if (!o.notes.empty()) o.notes_title = tr("What is new", "Что нового"); }
		// the rows that run commands as root, greyed out without it (with why in place of the description)
		if (std::find(ROOT_OPTIONS.begin(), ROOT_OPTIONS.end(), p.id) != ROOT_OPTIONS.end()) o.disabled = root_reason((Root)info.root, info.root_detail);
		// a new version: looked for and downloaded without root, but installed only with it (the Homebrew Channel can install it)
		using Step = UpdateState::Step;
		if (p.id == "update" && (Root)info.root == Root::no && info.update.step != Step::none && !info.update.checking) {
			o.disabled = tr("Installing it here needs a rooted TV. It can be updated in the Homebrew Channel.", "Чтобы поставить её отсюда, нужен рутованный ТВ. Обновить можно в Homebrew Channel.");
			o.valueText.clear();
		}
		out.push_back(o);
	}
	return out;
}

bool same_config (const UserConfig &a, const UserConfig &b) { return config_json(a) == config_json(b); }

UserConfig apply_pref (const UserConfig &c, const std::string &id, Press press, bool *changed) {
	const Pref *p = find_pref(id);
	UserConfig next = p && p->change ? p->change(c, press) : c;
	if (changed) *changed = !same_config(c, next);
	return next;
}
