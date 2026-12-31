// The slideshow (src/ui/wallpaper.cpp) while its settings change: with stand-ins for the drawing and the pictures, and the
// background jobs run by hand, so that a change can come while a picture is being read.
#include "core/log.h"
#include "core/tasks.h"
#include "gfx/image.h"
#include "sys/fs.h"
#include "ui/anim.h"
#include "ui/wallpaper.h"

#include <algorithm>
#include <cstdio>
#include <deque>
#include <unistd.h>

namespace {
std::deque<std::function<void()>> jobs, posted;
bool one (std::deque<std::function<void()>> &q) {
	if (q.empty()) return false;
	auto f = std::move(q.front());
	q.pop_front();
	f();
	return true;
}
void settle () { while (one(jobs) || one(posted)) {} }
bool see_through = false;
std::shared_ptr<Pixels> pixels (int w, int h) {
	auto p = std::make_shared<Pixels>();
	p->w = w;
	p->h = h;
	p->rgba.assign((size_t)w * h * 4, see_through ? 128 : 255);
	return p;
}
Theme theme;
}  // namespace

void run_soon (std::function<void()> job) { jobs.push_back(std::move(job)); }
void post_main (std::function<void()> fn) { posted.push_back(std::move(fn)); }
void logf (const char *, ...) {}
std::shared_ptr<Pixels> decode_memory (const std::string &d, int, int, std::string *) { return d == "heavy" ? nullptr : pixels(64, 36); }
void image_size (const std::string &, int &w, int &h) { w = 64; h = 36; }
long most_pixels (const std::string &) { return 1000; }
std::shared_ptr<Pixels> resize (const Pixels &, int w, int h) { return pixels(w, h); }
std::shared_ptr<Pixels> cover (const Pixels &, int, int) { return pixels(64, 36); }
void blur (Pixels &, float) {}
BrightnessMap map_from_pixels (const unsigned char *) { return {}; }
const Theme &theme_named (const std::string &) { return theme; }
static int alive;
Texture::~Texture () { alive--; }
static bool under;             // the theme's gradient was drawn under the picture
static float plain, smooth;     // how opaque a picture was drawn last, each way
TexturePtr make_texture (const Pixels &) { alive++; return std::make_shared<Texture>(); }
namespace gfx {
void rect (Rect, float, Color) {}
void image (const Texture &, Rect, float opacity, float, Color, float, Rect, const Color *) { plain = opacity; }
void gradient (Rect, float angle, const GradientStop *, int, float, float) { if (angle == 155) under = true; }
void smooth_image (const Texture &, Rect, float opacity) { smooth = opacity; }
}  // namespace gfx

int main () {
	char dir[] = "/tmp/launcher-wallpaper-XXXXXX";
	if (!mkdtemp(dir)) return 1;
	WallpaperConfig c;
	c.mode = "pictures";
	c.intervalSec = 60;
	for (const char *n : {"a", "b", "c", "d"}) { c.paths.push_back(std::string(dir) + "/" + n + ".jpg"); write_file(c.paths.back(), "x"); }
	int failed = 0;
	auto ok = [&] (bool good, const char *what) { printf("%s  %s\n", good ? "ok  " : "FAIL", what); if (!good) failed++; };
	{
		// under the screen saver, which zooms it, the picture is drawn another way
		Wallpaper w;
		w.configure(c, "dusk", 50);
		settle();
		const double t = now_ms() + 5000;
		auto drawn = [&] (float s) { plain = smooth = 0; w.draw(t, 1 - s, s); return std::to_string((int)(plain * 100)) + " " + std::to_string((int)(smooth * 100)); };
		ok(drawn(0) == "100 0", "at rest: the picture as it is");
		ok(drawn(0.5f) == "100 50" && drawn(1) == "0 100", "the way for a zoom comes over it as the screen saver comes on, then is drawn alone");
		under = false; w.draw(t);
		ok(!under, "nothing is drawn under a picture that hides it");
	}
	{
		// the glass switched off: none is made, and it comes back with the switch
		Wallpaper w;
		w.configure(c, "dusk", Wallpaper::NO_GLASS);
		settle();
		ok(!w.shown().empty() && !w.glass().frost, "glass off: the picture alone");
		w.configure(c, "dusk", 50);
		settle();
		ok(w.glass().frost != nullptr, "glass on again: made for the picture on the screen");
		w.configure(c, "dusk", 60);
		w.configure(c, "dusk", Wallpaper::NO_GLASS);
		settle();
		ok(!w.glass().frost, "switched off while it is being made: none");
	}
	{
		see_through = true;
		Wallpaper w;
		w.configure(c, "dusk", 50);
		settle();
		under = false; smooth = 0;
		w.draw(now_ms() + 5000, 0, 1);
		ok(under && smooth == 0, "a see-through picture keeps the theme's gradient under it, zoomed too");
		see_through = false;
	}
	for (bool reading : {false, true}) {
		Wallpaper w;
		w.configure(c, "dusk", 50);
		settle();
		double t = now_ms() + 61000;
		w.update(t);                                 // the next picture is being read now
		if (!reading) settle();
		// a picture that is not on the screen is unticked on the phone, which keeps the one that is
		WallpaperConfig fewer = c;
		fewer.paths.erase(std::find_if(fewer.paths.begin(), fewer.paths.end(), [&] (const std::string &p) { return p != w.shown(); }));
		w.keep_shown();
		w.configure(fewer, "dusk", 50);
		settle();
		int changes = 0;
		std::string shown = w.shown();
		for (int i = 0; i < 10; i++) {
			t += 62000;
			w.update(t);
			settle();
			if (w.shown() != shown) changes++;
			shown = w.shown();
		}
		// the change over, the picture before it and its glass are gone, with nothing drawn
		w.update(now_ms() + 1500);
		if (alive != 2) { failed++; printf("FAIL after a change %d textures are kept, wanted the picture and its glass\n", alive); }
		if (changes != 10) { failed++; printf("FAIL the slideshow goes on after a change%s (%d of 10)\n", reading ? " made while a picture is being read" : "", changes); }
	}
	{
		// a picture that cannot be shown: the one before it stays, and why is told
		Wallpaper w;
		std::string told;
		w.on_failed = [&] (const std::string &path, const Wallpaper::Problem &p) { told += path.substr(path.size() - 5) + " " + std::to_string(p.kind) + " " + std::to_string(p.is) + "/" + std::to_string(p.most) + ";"; };
		WallpaperConfig one;
		one.mode = "image";
		one.path = c.paths[0];
		w.configure(one, "dusk", 50);
		settle();
		write_file(c.paths[1], "heavy");
		one.path = c.paths[1];
		w.configure(one, "dusk", 50);
		settle();
		if (truncate(c.paths[2].c_str(), LARGE_FILE + 1) != 0) failed++;
		one.path = c.paths[2];
		w.configure(one, "dusk", 50);
		settle();
		one.path = std::string(dir) + "/z.jpg";
		w.configure(one, "dusk", 50);
		settle();
		const std::string want = "b.jpg 2 2304/1000;c.jpg 1 41943041/41943040;z.jpg 0 0/0;";
		if (told != want || w.shown() != c.paths[0]) { failed++; printf("FAIL a picture that cannot be shown (told '%s', on the screen %s)\n", told.c_str(), w.shown().c_str()); }
	}
	for (auto &p : c.paths) unlink(p.c_str());
	rmdir(dir);
	if (!failed) printf("test-wallpaper: ok\n");
	return failed ? 1 : 0;
}
