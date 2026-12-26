// The page a phone opens, on this computer: the launcher's own server and logic (data/phone.h), with made-up apps in place of the
// TV's. `make phone-demo`, then http://127.0.0.1:8788. The first argument is the language. `pkill -USR1 phone-demo` closes
// the screen on the TV, `pkill -USR2 phone-demo` opens it again.
#include "core/tasks.h"
#include "data/order.h"
#include "data/phone.h"
#include "data/prefs.h"
#include "gfx/mono.h"
#include "i18n/i18n.h"
#include "sys/fs.h"
#include "sys/http.h"
#include "sys/luna.h"

#include <CoreGraphics/CoreGraphics.h>
#include <ImageIO/ImageIO.h>

#include <algorithm>
#include <condition_variable>
#include <csignal>
#include <cstdio>
#include <deque>
#include <memory>
#include <mutex>
#include <thread>
#include <unistd.h>

std::string hbc_exec (const std::string &, int, bool *ok, std::string *) { if (ok) *ok = false; return ""; }
std::string luna_call_sync (const std::string &, const std::string &, int) { return "{}"; }
std::string shell_quote (const std::string &v) { return "'" + v + "'"; }

static std::mutex lock;
static std::condition_variable woken;
static std::deque<std::function<void()>> posted;
void run_background (std::function<void()> job) { std::thread(std::move(job)).detach(); }
void post_main (std::function<void()> fn) { std::lock_guard<std::mutex> l(lock); posted.push_back(std::move(fn)); woken.notify_all(); }

static const std::string DATA = std::string(getcwd(nullptr, 0)) + "/build/phone-demo";
static UserConfig cfg;

/** An icon's logo, decoded by the Mac. */
static bool logo (const std::string &path, std::string &png) {
	CFURLRef url = CFURLCreateFromFileSystemRepresentation(nullptr, (const UInt8 *)path.data(), (CFIndex)path.size(), false);
	CGImageSourceRef src = CGImageSourceCreateWithURL(url, nullptr);
	CGImageRef im = src ? CGImageSourceCreateImageAtIndex(src, 0, nullptr) : nullptr;
	CFRelease(url);
	if (src) CFRelease(src);
	if (!im) return false;
	Pixels p;
	p.w = (int)CGImageGetWidth(im);
	p.h = (int)CGImageGetHeight(im);
	p.rgba.assign((size_t)p.w * p.h * 4, 0);
	CGColorSpaceRef space = CGColorSpaceCreateDeviceRGB();
	CGContextRef ctx = CGBitmapContextCreate(p.rgba.data(), p.w, p.h, 8, p.w * 4, space, kCGImageAlphaPremultipliedLast);
	CGContextDrawImage(ctx, CGRectMake(0, 0, p.w, p.h), im);
	CGContextRelease(ctx);
	CGColorSpaceRelease(space);
	CGImageRelease(im);
	for (size_t i = 0; i < p.rgba.size(); i += 4) if (int a = p.rgba[i + 3]) for (int k = 0; k < 3; k++) p.rgba[i + k] = (unsigned char)std::min(255, p.rgba[i + k] * 255 / a);
	auto shape = logo_shape(p);
	if (shape) png = shape_png(*shape);
	return shape != nullptr;
}

static std::vector<PhoneTile> tiles () {
	struct Made { const char *key, *label, *image, *glyph, *color, *kind; };
	static const Made MADE[] = {
		{"netflix", "Netflix", "netflix.png", "", "", "app"}, {"youtube.leanback.v4", "YouTube", "youtube.leanback.v4.png", "", "", "app"},
		{"com.webos.app.browser", "Browser", "com.webos.app.browser.png", "", "", "app"}, {"now.tv", "NOW", "now.tv.png", "", "", "app"},
		{"com.example.films", "Films", "", "", "#3A3A3C", "app"}, {"com.webos.app.hdmi1", "HDMI 1", "", "in-gamepad", "#1B8FA6", "input"},
		{"com.webos.app.hdmi2", "HDMI 2", "", "in-settop", "#1B8FA6", "input"}, {"lg-home", "LG Home", "", "sys-home", "#A50034", "own"},
		{"system-settings", "TV settings", "", "sys-gear", "#636366", "own"}};
	std::vector<PhoneTile> all;
	auto add = [&] (std::string key, std::string label, std::string image, std::string glyph, std::string color, std::string kind) {
		PhoneTile t{key, cfg.names.count(key) ? cfg.names[key] : label, label, kind, image.empty() ? "" : "assets/icons/apps/" + image, glyph, color, false, true};
		if (cfg.icons.count(key)) { t.image = join_path(own_icons_dir(DATA), cfg.icons[key]); t.glyph = ""; }
		if (cfg.hiddenIds) for (auto &h : *cfg.hiddenIds) if (h == key) t.shown = false;
		all.push_back(t);
	};
	for (auto &m : MADE) add(m.key, m.label, m.image, m.glyph, m.color, m.kind);
	for (auto &l : cfg.links) add(l.id, l.title, "", "", "#3A3A3C", "link");
	all = order_tiles<PhoneTile>(all, [] (const PhoneTile &t) { return t.key; }, cfg.tileOrder);
	std::stable_partition(all.begin(), all.end(), [] (const PhoneTile &t) { return t.shown; });
	return all;
}

int main (int argc, char **argv) {
	set_lang(argc > 1 ? argv[1] : "ru");
	http_init();
	make_dirs(DATA);
	std::string raw, pictured;
	cfg = read_file(DATA + "/config.json", raw) ? parse_config(raw) : fresh_config();
	if (raw.empty()) {
		set_wallpaper_pictures(cfg.wallpaper, first_wallpaper(DATA));
		place_first_photo("assets/app/first-wallpaper.jpg", DATA);
	}
	CollectionStore store;
	store.set_data_dir(DATA);
	PhoneHost h;
	h.data_dir = DATA;
	system("mkdir -p build/phone-package && cp assets/app/phone.html build/phone-package/ && rm -rf build/phone-package/glyphs build/phone-package/fonts && cp -R assets/glyphs build/phone-package/glyphs && cp -R fonts build/phone-package/fonts");
	h.package_dir = "build/phone-package";
	h.version = "demo";
	h.store = &store;
	h.config = [] { return cfg; };
	h.save = [&] (const UserConfig &c) { cfg = c; set_lang(c.language == "auto" ? "ru" : c.language); write_file(DATA + "/config.json", config_json(c)); store.set_wanted(wallpaper_pictures(c.wallpaper)); };
	h.tiles = tiles;
	h.order = [] (const std::vector<std::string> &k) { cfg.tileOrder = k; };
	h.show = [] (const std::string &key, bool on) {
		auto l = cfg.hiddenIds ? *cfg.hiddenIds : std::vector<std::string>();
		l.erase(std::remove(l.begin(), l.end(), key), l.end());
		if (!on) l.push_back(key);
		cfg.hiddenIds = l;
	};
	h.picture = [&] () -> std::string {
		auto l = wallpaper_pictures(cfg.wallpaper);
		if (file_exists(pictured) && std::find(l.begin(), l.end(), pictured) != l.end()) return pictured;
		for (auto &p : l) if (file_exists(p)) return pictured = p;
		return "";
	};
	h.dim = [] { return 0.f; };
	h.show_picture = [&] (const std::string &p) { pictured = p; };
	h.icon = [] (const std::string &p, std::string &d) { return read_file(p, d); };
	h.logo = logo;
	static SystemInfo info;
	info.version = "2.8.0";
	info.tv_tag = "ru-RU";
	info.root = (int)Root::yes;
	info.home_mode = "default";
	static HomeModeInfo mode;
	mode.mode = "default"; mode.can_default = true; mode.release = "10.3.2";
	// as on a TV where Home Chooser opens another launcher: CHOOSER=Luma make phone-demo
	if (const char *c = getenv("CHOOSER")) { mode.chooser = "com.example.launcher"; mode.chooser_title = c; info.home_mode = "chooser"; }
	static PhoneNotice notice;
	static std::optional<PhoneQuestion> asked;
	static std::function<void()> agreed;
	static auto tell = [] (const char *kind, const std::string &title) { notice = {notice.n + 1, kind, title, ""}; };
	static auto wait_for = [] (const std::string &title, std::function<void()> then) {
		asked = PhoneQuestion{title, "", "", "", {}, false};
		std::thread([then] { std::this_thread::sleep_for(std::chrono::seconds(4)); post_main([then] { asked.reset(); then(); }); }).detach();
	};
	h.system = [] { return info; };
	h.languages = [] { return LANG_SETTINGS; };
	h.home_mode = [] { return std::optional<HomeModeInfo>(mode); };
	h.press = [&] (const std::string &id) {
		using Step = UpdateState::Step;
		bool changed = false;
		UserConfig next = apply_pref(cfg, id, Press::ok, &changed);
		if (changed) { cfg = next; return; }
		if (id == "resetLook") { cfg = reset_look(cfg); tell("done", tr("Look and clock reset", "Вид и часы сброшены")); }
		else if (id == "update" && info.update.step == Step::none) {
			info.update.checking = true;
			std::thread([] { std::this_thread::sleep_for(std::chrono::seconds(2)); post_main([] { info.update.checking = false; info.update.step = Step::available; info.update.info.version = "2.9.0"; info.update.info.size = 8 << 20; }); }).detach();
		} else if (id == "update") {
			asked = PhoneQuestion{fmt(tr("Version {0}", "Версия {0}"), "2.9.0"), fmt(tr("You have {0}", "У вас {0}"), info.version), tr("Update", "Обновить"), tr("What is new", "Что нового"), {"Settings from a phone", "Web pages as tiles"}, false};
			agreed = [] { wait_for(tr("Installing the update…", "Ставлю обновление…"), [] { info.update = {}; info.update.latest = true; info.version = "2.9.0"; }); };
		} else {
			for (auto &o : options_for("home", cfg, info)) if (o.id == id) asked = PhoneQuestion{o.label + "?", o.description, o.label, "", {}, o.danger};
			agreed = [] { wait_for(tr("Please wait, this can take a few seconds.", "Подождите, это может занять несколько секунд."), [] { tell("error", "demo: nothing was done"); }); };
		}
	};
	h.pick_mode = [] (const std::string &m) {
		asked = PhoneQuestion{tr("Switch the way of opening?", "Переключить способ открытия?"), mode_text(m).name, tr("Switch", "Переключить"), "", {}, false};
		agreed = [m] { wait_for(fmt(tr("Switching: {0}…", "Переключаю: {0}…"), mode_text(m).name), [m] { mode.mode = m; info.home_mode = way_on(mode); tell("done", fmt(tr("Done: {0}", "Готово: {0}"), mode_text(m).name)); }); };
	};
	h.question = [] { return asked; };
	h.answer = [] (bool yes) { asked.reset(); if (yes && agreed) agreed(); };
	h.notice = [] { return notice; };
	h.on_main = [] (std::function<void()> fn) {
		auto done = std::make_shared<std::pair<std::mutex, std::condition_variable>>();
		auto ready = std::make_shared<bool>(false);
		post_main([=] { fn(); std::lock_guard<std::mutex> l(done->first); *ready = true; done->second.notify_all(); });
		std::unique_lock<std::mutex> l(done->first);
		done->second.wait(l, [&] { return *ready; });
		return true;
	};
	static PhoneApi api(h);
	api.set_open(true);
	int port = web_server_start(8788, [] (const WebRequest &r) { return api.handle(r); });
	printf("http://127.0.0.1:%d (this computer in its network: %s)\n", port, local_address().c_str());
	fflush(stdout);
	signal(SIGUSR1, [] (int) { api.set_open(false); });
	signal(SIGUSR2, [] (int) { api.set_open(true); });
	for (;;) {
		std::unique_lock<std::mutex> l(lock);
		woken.wait(l, [] { return !posted.empty(); });
		auto fn = std::move(posted.front());
		posted.pop_front();
		l.unlock();
		fn();
	}
}
