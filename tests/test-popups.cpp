// The dialogs and the banners in time (ui/app_menu.cpp, ui/notices.cpp), on this computer: the drawing only notes what was drawn.
#include "data/apps.h"
#include "gfx/text.h"
#include "i18n/i18n.h"
#include "sys/fs.h"
#include "ui/app_menu.h"
#include "ui/card.h"
#include "ui/icons.h"
#include "ui/notices.h"
#include "ui/theme.h"

#include <SDL.h>

#include <cmath>
#include <cstdio>
#include <map>
#include <thread>

namespace {
float alpha = 1;
std::map<std::string, float> said;           // each line of text drawn in the frame, and how opaque
std::map<std::string, float> top;            // and where
int measured = 0, bad_band = 0, failed = 0, passed = 0;
void ok (bool good, const char *what) { if (good) passed++; else { failed++; printf("FAIL  %s\n", what); } }
}  // namespace

Texture::~Texture () {}
Color Color::hex (const char *, float a) { return {1, 1, 1, a}; }
namespace gfx {
void rect (Rect, float, Color) {}
void shadow (Rect, float, float, float, Color) {}
void image (const Texture &, Rect, float, float, Color, float, Rect, const Color *) {}
void set_alpha (float a) { alpha = a; }
TexturePtr frost_under (Rect, float) { return std::make_shared<Texture>(); }
void measure_under (const std::vector<Rect> &r) { measured = (int)r.size(); }
void release_under () {}
}  // namespace gfx
namespace text {
const TextLine &line (const std::string &s, const TextStyle &) { static TextLine l; l.w = (int)s.size() * 10; l.h = 20; return l; }
std::vector<std::string> wrap (const std::string &s, const TextStyle &, int, int) { return {s}; }
std::string ellipsize (const std::string &s, const TextStyle &, int) { return s; }
std::string upper (const std::string &s) { return s; }
void draw (const std::string &s, const TextStyle &, float, float y, Color, float, const Color *) { said[s] = std::max(said[s], alpha); top[s] = y; }
}  // namespace text
namespace icons { TexturePtr get (const std::string &, int) { return nullptr; } }
std::string tr (const char *en, const char *, const char *) { return en; }
std::string fmt (const std::string &t, const std::vector<std::string> &v) { return t.substr(0, t.find('{')) + v[0]; }
const std::string &package_dir () { static std::string d; return d; }
std::string join_path (const std::string &a, const std::string &b) { return a + "/" + b; }
const Theme &theme_named (const std::string &) { static Theme t; return t; }
float frost_blur (int) { return 0; }
float Wallpaper::change (double) const { return 1; }
bool one_colour (const TileModel &) { return false; }
bool glass_tile (const TileModel &) { return false; }
Color tile_box (const TileModel &, const Theme &, bool) { return {}; }
void draw_tile_art (const TileModel &, Rect, float, float, int, int, const Theme &, Color) {}
TexturePtr popup_glass (Rect, const UserConfig &) { return std::make_shared<Texture>(); }
void draw_popup_plate (Rect, float, const TexturePtr &, const UserConfig &, Color) {}
void draw_plate (Rect, const Wallpaper &, const UserConfig &, const PlateLook &, const PlateLook &, float, float, float) {}
void draw_plate_over (Rect, const TexturePtr &, const UserConfig &, int band, float) { if (band < 0 || band >= measured) bad_band++; }

int main () {
	UserConfig cfg;
	auto wait = [] (int ms) { std::this_thread::sleep_for(std::chrono::milliseconds(ms)); };
	{
		AppMenu m;
		auto frame = [&] { said.clear(); alpha = 1; m.draw("dusk", now_ms(), &cfg); };
		frame();
		ok(said.empty() && !m.showing(now_ms()), "a dialog: nothing before it opens");
		bool asked = false;
		m.open_question("Close all", "text", "Yes", [&] { asked = true; }, now_ms());
		wait(240); frame();
		ok(said["Close all"] == 1 && !m.animating(now_ms() + 300), "open: all of it there, and still");
		m.close();
		wait(60); frame();
		ok(!m.open() && m.animating(now_ms()) && said["Close all"] > 0.1f && said["Close all"] < 1, "closed: it fades");
		ok(said.count("Yes") && said.count("text"), "with all that was on it");
		m.answer(true);
		ok(!asked, "and takes no answer any more");
		wait(160); frame();
		ok(said.empty() && !m.showing(now_ms()) && !m.animating(now_ms() + 300), "then it is gone, and the screen is still");
		m.close();
		ok(!m.showing(now_ms()), "closed twice: nothing");

		// a question whose answer opens another dialog: no blink between them
		m.open_question("One", "", "Yes", [&] { m.open_working("Two", "wait", now_ms()); }, now_ms());
		wait(240);
		m.key_down(SDL_SCANCODE_DOWN, false, now_ms());
		m.key_down(SDL_SCANCODE_RETURN, false, now_ms());
		m.key_up(SDL_SCANCODE_RETURN, now_ms());
		frame();
		ok(m.open() && said.count("Two") && !said.count("One") && said["Two"] > 0.9f, "a question that opens another: it only changes what it says");
	}
	{
		Notices n;
		PlateLook look{};
		auto frame = [&] (double t) { said.clear(); top.clear(); alpha = 1; n.draw(t, nullptr, cfg, look, look); };
		auto shows = [] (const char *s) { return said.count(s) ? said[s] : 0.f; };
		n.show(NoticeKind::info, "Films", "Closing", 1000);
		frame(2000);
		ok(shows("Closing") == 1, "a banner is up");
		float place = top["Closing"];
		n.show_instead(NoticeKind::done, "Films", "Closed", "Closing", 2000);
		bool both = false, jump = false;
		float last = 1;
		for (double t = 2000; t <= 2220; t += 10) { frame(t); both = both || (shows("Closing") > 0 && shows("Closed") > 0); jump = jump || last - shows("Closing") > 0.2f; last = shows("Closing"); }
		ok(!both && !jump, "another for it: the first goes smoothly, alone");
		ok(n.animating(2225) && n.next_event(2225) > 0, "frames go on between the two");
		frame(2300);
		ok(shows("Closing") == 0 && shows("Closed") > 0 && shows("Closed") < 1, "then the other comes in");
		frame(2600);
		ok(shows("Closed") == 1 && top["Closed"] == place, "in the same place");
		frame(2220 + 350 + 5000 + 340); bool there = shows("Closed") > 0;
		frame(2220 + 350 + 5000 + 360);
		ok(there && shows("Closed") == 0, "and stays its whole time");

		// the answer comes before the first is even in
		n.show(NoticeKind::info, "A", "Closing", 20000);
		n.show_instead(NoticeKind::done, "A", "Closed", "Closing", 20050);
		frame(20340); ok(shows("Closing") > 0.9f && shows("Closed") == 0, "one still coming in comes in first");
		frame(20930); ok(shows("Closed") == 1 && shows("Closing") == 0, "and then goes for the other");
		// closed again at once: a banner of its own, not the one that is going
		n.show_instead(NoticeKind::done, "B", "Closed", "Closing", 21000);
		frame(21400); ok(shows("B") == 1 && top["B"] < top["A"], "with nothing to go for it, a banner of its own, over the others");

		// full, and one of them changes
		n.show(NoticeKind::info, "C", "Closing", 21500);
		n.show(NoticeKind::info, "D", "", 21500);
		bool many = false;
		n.show_instead(NoticeKind::done, "C", "Closed", "Closing", 22000);
		for (double t = 22000; t < 30000; t += 16) { frame(t); many = many || measured > 3; }
		ok(!many && !bad_band, "never more than three at once, each with its own colour");
	}
	printf("popups: %d passed, %d failed\n", passed, failed);
	return failed ? 1 : 0;
}
