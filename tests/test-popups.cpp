// The dialogs and the banners in time (ui/app_menu.cpp, ui/notices.cpp), on this computer: the drawing only notes what was drawn.
#include "data/apps.h"
#include "gfx/text.h"
#include "i18n/dates.h"
#include "i18n/i18n.h"
#include "sys/fs.h"
#include "ui/app_menu.h"
#include "ui/card.h"
#include "ui/icons.h"
#include "ui/notices.h"
#include "ui/quick_panel.h"
#include "ui/clock.h"
#include "ui/saver_plate.h"
#include "ui/theme.h"
#include "ui/under_glass.h"

#include <SDL.h>

#include <cmath>
#include <cstdio>
#include <map>
#include <thread>

namespace {
float alpha = 1;
std::map<std::string, float> said;           // each line of text drawn in the frame, and how opaque
std::map<std::string, float> top;            // and where
std::string weather_icon;
float popup_dim = -1, popup_dim_open = -1;
int live_plates = 0, banners = 0, failed = 0, passed = 0;
void ok (bool good, const char *what) { if (good) passed++; else { failed++; printf("FAIL  %s\n", what); } }
}  // namespace

Texture::~Texture () {}
Color Color::hex (const char *, float a) { return {1, 1, 1, a}; }
namespace gfx {
void rect (Rect, float, Color) {}
void shadow (Rect, float, float, float, Color) {}
void image (const Texture &, Rect, float, float, Color, float, Rect, const Color *) {}
void set_alpha (float a) { alpha = a; }
float alpha_now () { return alpha; }
void gradient (Rect, float, const GradientStop *, int, float, float) {}
}  // namespace gfx
namespace text {
const TextLine &line (const std::string &s, const TextStyle &) { static TextLine l; l.w = (int)s.size() * 10; l.h = 20; return l; }
int width (const std::string &s, const TextStyle &) { return (int)s.size() * 10; }
std::vector<std::string> wrap (const std::string &s, const TextStyle &, int, int) { return {s}; }
std::string ellipsize (const std::string &s, const TextStyle &, int) { return s; }
std::string upper (const std::string &s) { return s; }
void draw (const std::string &s, const TextStyle &, float, float y, Color, float, const Color *) { said[s] = std::max(said[s], alpha); top[s] = y; }
void draw_shadow (const std::string &, const TextStyle &, float, float, float, float, Color) {}
void set_halo (bool) {}
}  // namespace text
namespace icons { TexturePtr get (const std::string &, int) { return nullptr; } }
Face clock_face (const std::string &) { return Face::inter; }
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
void draw_weather_icon (const std::string &icon, Rect) { weather_icon = icon; }
bool have_under_glass () { return true; }
void draw_popup_plate (Rect, float, const UserConfig &, Color, float dim, float dim_open) { popup_dim = dim; popup_dim_open = dim_open; }
void draw_plate (Rect, const Wallpaper &, const UserConfig &, const PlateLook &, const PlateLook &, float, float, float, const gfx::GlassView *view) { if (view) live_plates++; }
void draw_plate_over (Rect, const UserConfig &, float, float, float) { banners++; }

int main () {
	{
		// when the glass under the dialogs and banners is made
		UnderGlass g;
		ok(!g.due(false, true, 4), "nothing over the screen: no glass");
		ok(g.due(true, false, 4), "a dialog comes: made, even if nothing under it moved");
		bool again = false;
		for (int i = 0; i < 20; i++) again = again || g.due(true, false, 4);
		ok(!again, "it slides in, and its focus moves: the same glass");
		ok(g.due(true, true, 4) && !g.due(true, false, 4), "the picture or the minute under it changed: made again, once");
		bool every = true;
		for (int i = 0; i < 20; i++) every = every && g.due(true, true, 4);
		ok(every, "the wallpaper cross-fades under it: in every frame of that");
		ok(g.due(true, false, 2), "a banner alone after the dialog: blurred as the cards are");
		ok(!g.due(false, false, 2) && g.due(true, false, 2), "gone, and another one: a new glass");
	}
	{
		// a banner that stays for its own time, and goes when asked
		Notices n;
		UserConfig u;
		n.show(NoticeKind::info, "Off in a minute", "OK", 0, 60000);
		auto up = [&] (double at) { banners = 0; n.draw(at, nullptr, u, {}, {}); return banners; };
		ok(up(1000) == 1 && !n.animating(30000) && up(59000) == 1 && n.animating(60500) && up(60800) == 0, "a banner that stays a minute");
		n.show(NoticeKind::info, "Off in a minute", "OK", 100000, 60000);
		n.show(NoticeKind::done, "Another", "", 100000);
		ok(up(101000) == 2, "two at once");
		n.drop("Off in a minute", 101000);
		ok(n.animating(101100) && up(101800) == 1, "taken away: it goes at once, the other stays");
		n.drop("Off in a minute", 102000);
		ok(up(102000) == 1, "one that is not up: nothing");
	}
	{
		AppMenu list;
		std::string picked;
		list.on_select = [&] (const std::string &k) { picked = k; };
		list.open_list("List", "", {{"a", "A"}, {"b", "B"}, {"c", "C"}, {"d", "D"}, {"e", "E"}, {"f", "F"}}, 0);
		list.key_down(SDL_SCANCODE_RETURN, false, 0);
		list.key_up(SDL_SCANCODE_RETURN, 0);
		ok(picked == "a", "a list opens on its first row");
	}

	{
		// the quick settings: the sleep timer's tile, only on a TV that has one
		QuickPanel q;
		std::string pressed;
		q.on_activate = [&] (const std::string &id) { pressed = id; };
		auto press = [&] (int sc) { q.key_down(sc, false, 0); q.key_up(sc, 0); };
		auto frame = [&] { said.clear(); alpha = 1; q.draw("dusk", 10000); };
		q.open(0);
		q.set_sleep(true, 0);
		frame();
		ok(said.count("Sleep timer") && said.count("Off"), "the sleep timer's tile: off");
		q.set_sleep(true, 43);
		frame();
		ok(said.count("43") && !said.count("Off"), "and the minutes left");
		for (int i = 0; i < 3; i++) press(SDL_SCANCODE_RIGHT);
		press(SDL_SCANCODE_RETURN);
		ok(pressed == "sleep", "OK on it");
		press(SDL_SCANCODE_RIGHT);
		q.set_idle_off("15 minutes");
		press(SDL_SCANCODE_RETURN);
		frame();
		ok(pressed == "idleoff" && said.count("Auto off") && said.count("15 minutes") && !said.count("Energy saving"), "to the right of it: auto off, with its time");
		press(SDL_SCANCODE_RIGHT);
		q.set_sleep(false, 0);
		press(SDL_SCANCODE_RETURN);
		frame();
		ok(pressed == "screenoff" && !said.count("Sleep timer") && said.count("Screen off"), "a TV without the timer: no tile, the focus stays on its own");
	}
	{
		std::tm t{};
		t.tm_year = 126; t.tm_mon = 11; t.tm_mday = 30; t.tm_wday = 3; t.tm_hour = 17; t.tm_min = 31;
		UserConfig u;
		ClockConfig &c = u.clock;
		Wallpaper wp;
		SaverPlate p;
		p.now = t; p.lang = "en";
		auto frame = [&] (int minutes, float opacity, bool h24 = true) { said.clear(); weather_icon.clear(); live_plates = 0; alpha = 1; p.h24 = h24; p.sleep = minutes; draw_saver_plate(p, u, wp, {}, {}, 1, {960, 540, 1.1f, 1}, opacity); };
		const std::string date = day_name("en", t) + ", " + date_text("en", t);
		frame(43, 1); ok(said["17:31"] == 1 && said["43"] == 1 && said[date] == 1 && alpha == 1, "over the screen saver: the time, the date and the minutes left");
		frame(43, 0.4f); ok(std::fabs(said["17:31"] - 0.4f) < 0.01f, "it comes with the screen saver");
		frame(43, 0); ok(said.empty(), "no screen saver: nothing");
		frame(0, 1); ok(said.size() == 2 && said.count(date), "no timer: the time and the date");
		c.showDate = false;
		frame(43, 1); ok(said.size() == 2 && said.count("43"), "the date off in the widget: none here");
		frame(0, 1); ok(said.size() == 1 && said.count("17:31"), "neither: the time alone");
		frame(0, 1, false); ok(said.count("5:31") && said.count("PM"), "12 hours: with PM");
		p.weather_icon = "cloud"; p.weather_temp = "5°"; p.weather_text = "Overcast"; c.showDate = true;
		frame(43, 1); ok(said.size() == 4 && said.count("5°  Overcast") && weather_icon == "cloud" && top[date] < top["5°  Overcast"] && top["5°  Overcast"] < top["43"], "the date, the weather and the timer, one under another");
		ok(live_plates == 1, "on one plate, over the wallpaper where it is now");
		bool inside = true, moves = true;
		const long long MIN = 60000, day = 20000LL * 24 * 60 * MIN;
		auto far = [] (const Rect &a, const Rect &b) { return std::fabs(a.x - b.x) + std::fabs(a.y - b.y); };
		auto whole = [] (float v) { return v == std::round(v); };
		bool step = true, rests = true;
		std::map<std::pair<float, float>, int> places;
		Rect b = saver_plate_box(day - 1, true, 600, 112);
		for (int m = 0; m < 2 * 24 * 60; m++) {
			Rect a = saver_plate_box(day + m * MIN + 30000, true, 600, 112);
			inside = inside && a.x > 1200 && a.y > 850 && a.x + a.w <= 1920 - 40 && a.y + a.h <= 1080 - 40;
			moves = moves && (a.x != b.x || a.y != b.y);
			step = step && far(a, b) == 8;
			rests = rests && whole(a.x) && whole(a.y) && far(a, saver_plate_box(day + m * MIN + 59999, true, 600, 112)) == 0;
			places[{a.x, a.y}]++;
			b = a;
		}
		ok(inside && moves, "in the corner, and never in one place for two minutes");
		ok(step && places.size() == 20, "8 px a minute over all of its 20 places, with no jump, over midnight too");
		ok(rests, "between the moves it stands still, on whole pixels");
		float longest = 0;
		b = saver_plate_box(day, true, 600, 112);
		for (long long at = day; at < day + 40 * MIN; at += 33) { Rect a = saver_plate_box(at, true, 600, 112); longest = std::max(longest, far(a, b)); b = a; }
		ok(longest > 0 && longest < 0.15f, "it glides: a fraction of a pixel in a frame");
		float left = 0, up = 0;
		saver_shift(day + 5 * MIN + 1500, left, up);
		b = saver_plate_box(day + 5 * MIN + 1500, true, 600, 112);
		ok(b.x == 1264 - left && b.y == 912 - up && saver_shifting(day + 5 * MIN + 1500) && !saver_shifting(day + 5 * MIN + 4000), "the wallpaper can move with it");
		bool still = true;
		for (int m = 0; m < 60; m++) still = still && far(saver_plate_box(day + m * MIN + 1000, false, 600, 112), {1264, 912, 600, 112}) == 0;
		ok(still, "the pixel shift off: it stays in its corner");
	}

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
		ok(popup_dim == AppMenu::DIM && popup_dim_open == AppMenu::DIM, "its glass as dark as the screen round it");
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
		for (double t = 22000; t < 30000; t += 16) { banners = 0; frame(t); many = many || banners > 3; }
		ok(!many, "never more than three at once");
	}
	printf("popups: %d passed, %d failed\n", passed, failed);
	return failed ? 1 : 0;
}
