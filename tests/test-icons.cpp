// The kept copies of the apps' icons (src/ui/icons.cpp): shown at once, compared with the TV's in the background, and replaced only
// when an app has a new icon. The root shell is this computer's own; a "picture" is a file that begins with "ok".
#include "core/tasks.h"
#include "data/apps.h"
#include "gfx/image.h"
#include "gfx/mono.h"
#include "sys/fs.h"
#include "sys/luna.h"
#include "ui/icons.h"

#include <cstdio>
#include <cstdlib>
#include <deque>
#include <dirent.h>
#include <string>
#include <sys/stat.h>
#include <unistd.h>

static std::deque<std::function<void()>> slow_jobs, main_jobs;
static int root_calls, failed;
static bool no_root;
void run_background (std::function<void()> job) { slow_jobs.push_back(job); }
void run_quick (std::function<void()> job) { job(); }
void post_main (std::function<void()> fn) { main_jobs.push_back(fn); }
static void settle () {
	while (!slow_jobs.empty() || !main_jobs.empty()) {
		auto &q = slow_jobs.empty() ? main_jobs : slow_jobs;
		auto job = q.front();
		q.pop_front();
		job();
	}
	while (icons::upload_ready()) {}
}

std::string shell_quote (const std::string &v) { return "'" + v + "'"; }
// "root": the apps' folder is opened for the command and closed again
static std::string locked;
std::string hbc_exec (const std::string &command, int, bool *ok, std::string *) {
	root_calls++;
	if (no_root) { if (ok) *ok = false; return ""; }
	chmod(locked.c_str(), 0700);
	std::string out, full = command;
	FILE *p = popen(full.c_str(), "r");
	char buf[4096];
	for (size_t n; p && (n = fread(buf, 1, sizeof buf, p)) > 0;) out.append(buf, n);
	if (p) pclose(p);
	chmod(locked.c_str(), 0000);
	if (ok) *ok = true;
	return out;
}
const std::string &package_dir () { static std::string d = "/nowhere"; return d; }
// a picture's width is its file's length, to tell one from another
std::shared_ptr<Pixels> decode_memory (const std::string &d, int, int, std::string *why) {
	if (d.compare(0, 2, "ok") != 0) { if (why) *why = "not a picture"; return nullptr; }
	auto p = std::make_shared<Pixels>();
	p->w = (int)d.size(); p->h = 1; p->rgba.assign(d.size() * 4, 255);
	return p;
}
std::shared_ptr<Pixels> resize (const Pixels &p, int, int) { return std::make_shared<Pixels>(p); }
std::shared_ptr<Pixels> logo_shape (const Pixels &p) { return p.w == 9 ? nullptr : std::make_shared<Pixels>(p); }
std::string shape_png (const Pixels &) { return ""; }
Texture::~Texture () {}
TexturePtr make_texture (const Pixels &p) { auto t = std::make_shared<Texture>(); t->w = p.w; t->h = p.h; return t; }

static void check (bool ok, const char *what) { if (!ok) { failed++; printf("FAILED: %s\n", what); } }
static int width (const std::string &path) { auto t = icons::get(path, 100); return t ? t->w : 0; }
static void put (const std::string &path, const std::string &data) { chmod(locked.c_str(), 0700); write_file(path, data); chmod(locked.c_str(), 0000); }

static std::string a, b, c;
static int answers;       // 1: checked, 0: could not be asked, -1: no answer yet
static void refresh () { answers = -1; icons::refresh({a, b, c}, [] (bool ok) { answers = ok; }); }

int main () {
	if (geteuid() == 0) { printf("icons: skipped (as root every file can be read)\n"); return 0; }
	char dir[] = "/tmp/icons-test-XXXXXX";
	std::string root = mkdtemp(dir);
	locked = root + "/apps";
	mkdir(locked.c_str(), 0700);
	a = locked + "/a.png"; b = locked + "/b.png"; c = locked + "/c.png";
	put(a, "ok-1"); put(b, "ok-2"); put(c, "ok-3");
	icons::set_cache_dir(root + "/kept");

	check(width(a) == 0 && width(b) == 0, "nothing at first");
	TexturePtr logo;
	icons::shape(a, logo);
	settle();
	check(width(a) == 4 && width(b) == 4, "read as root the first time, and kept");
	check(icons::shape(a, logo) && logo && logo->w == 4, "the logo too");

	root_calls = 0;
	refresh(); settle();
	check(root_calls == 1 && width(a) == 4, "nothing changed: one command, nothing read again");

	put(a, "ok-newer");
	root_calls = 0;
	refresh();
	check(width(a) == 4, "the old icon stays while the new one is read");
	settle();
	check(root_calls == 2 && width(a) == 8 && width(b) == 4, "only the changed icon is read again");
	check(icons::shape(a, logo) && logo && logo->w == 8, "its logo is made again");
	root_calls = 0;
	refresh(); settle();
	check(root_calls == 1, "the copy is the new one now");

	std::string seen;
	icons::bytes(c, seen);
	put(c, "ok-newest");
	refresh(); settle();
	check(answers == 1 && width(c) == 0, "a tile not shown yet");
	settle();
	check(width(c) == 9, "comes with its new icon");
	put(b, "ok-later");
	no_root = true;
	refresh(); settle();
	check(answers == 0 && width(b) == 4, "no answer from the Homebrew Channel: said so, nothing changes");
	no_root = false;
	refresh(); refresh();
	check(answers == 0, "one look at a time");
	settle();
	check(width(b) == 8, "and the next look finds it");

	put(b, "ok" + std::string(400000, 'x'));
	refresh(); settle();
	check(width(b) == 400002, "an icon larger than what the Homebrew Channel's answer holds");
	DIR *kept = opendir((root + "/kept").c_str());
	int left = 0;
	while (dirent *e = readdir(kept)) if (std::string(e->d_name).find(".new") != std::string::npos) left++;
	closedir(kept);
	check(left == 0, "no copy is left behind");

	put(a, "half a file");
	refresh(); settle();
	check(width(a) == 8, "a broken file does not replace the icon");
	chmod(locked.c_str(), 0700); unlink(a.c_str()); chmod(locked.c_str(), 0000);
	refresh(); settle();
	check(width(a) == 8, "nor does one that is gone");
	put(a, "ok-nologo");
	refresh(); settle();
	check(width(a) == 9 && !icons::shape(a, logo), "a new icon with no logo in it is shown as it is");

	chmod(locked.c_str(), 0700);
	std::string rm = "rm -rf " + root;
	if (system(rm.c_str()) != 0) printf("left behind: %s\n", root.c_str());
	printf("icons: %s\n", failed ? "failed" : "ok");
	return failed ? 1 : 0;
}
