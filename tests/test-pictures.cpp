// The apps' start-up pictures (src/ui/pictures.cpp): only the one of the app in front is kept, and none once the launcher is back.
// The bus and the pictures are stand-ins; the background jobs are run by hand.
#include "core/tasks.h"
#include "gfx/image.h"
#include "sys/fs.h"
#include "sys/luna.h"
#include "ui/pictures.h"

#include <cstdio>
#include <cstdlib>
#include <deque>
#include <unistd.h>

namespace {
std::deque<std::function<void()>> jobs, posted;
int alive, failed;
std::string dir;
bool one (std::deque<std::function<void()>> &q) {
	if (q.empty()) return false;
	auto f = std::move(q.front());
	q.pop_front();
	f();
	return true;
}
void settle () { while (one(jobs) || one(posted)) {} }
void check (bool ok, const char *what) { if (!ok) { failed++; printf("FAIL %s (%d kept)\n", what, alive); } }
std::shared_ptr<Pixels> pixels () { auto p = std::make_shared<Pixels>(); p->w = p->h = 1; p->rgba.resize(4); return p; }
}  // namespace

void run_soon (std::function<void()> job) { jobs.push_back(std::move(job)); }
void run_background (std::function<void()> job) { jobs.push_back(std::move(job)); }
void post_main (std::function<void()> fn) { posted.push_back(std::move(fn)); }
void logf (const char *, ...) {}
std::string shell_quote (const std::string &v) { return v; }
std::string hbc_exec (const std::string &, int, bool *ok, std::string *) { if (ok) *ok = false; return ""; }
void luna_call (const std::string &, const std::string &payload, std::function<void(const std::string &)> done, int) {
	std::string id = payload.substr(7, payload.size() - 9);          // {"id":"..."}
	done(id == "plain" ? R"({"appInfo":{"version":"1"}})" : R"({"appInfo":{"version":"1","splashBackground":"splash.jpg","folderPath":")" + dir + "/" + id + "\"}}");
}
std::shared_ptr<Pixels> decode_memory (const std::string &, int, int, std::string *) { return pixels(); }
std::shared_ptr<Pixels> cover (const Pixels &, int, int) { return pixels(); }
std::string encode_jpeg (const Pixels &, int) { return "jpeg"; }
Texture::~Texture () { alive--; }
TexturePtr make_texture (const Pixels &) { alive++; return std::make_shared<Texture>(); }

int main () {
	char t[] = "/tmp/launcher-pictures-XXXXXX";
	dir = mkdtemp(t);
	for (const char *id : {"netflix", "youtube", "prime"}) { make_dirs(dir + "/" + id); write_file(dir + "/" + id + "/splash.jpg", "x"); }
	pictures::set_dirs(dir + "/kept", dir + "/shots");
	int came = 0;
	pictures::on_kept = [&] { came++; };
	pictures::prepare({"netflix", "youtube", "plain"});
	settle();
	check(alive == 0, "looked up, none loaded");
	pictures::want("netflix");
	check(!pictures::splash("netflix"), "not there before it is read");
	settle();
	check(pictures::splash("netflix") && alive == 1 && came == 1, "the app in front: its picture, and the launcher is told");
	pictures::want("netflix");
	settle();
	check(alive == 1 && came == 1, "the same app again: nothing is read twice");
	pictures::want("youtube");
	settle();
	check(pictures::splash("youtube") && !pictures::splash("netflix") && alive == 1, "another app: only its own is kept");
	pictures::drop();
	check(alive == 0 && !pictures::splash("youtube"), "the launcher in front: none");
	pictures::want("netflix");
	pictures::drop();
	settle();
	check(alive == 0 && came == 2, "back before it was read: not kept");
	pictures::want("netflix");
	pictures::want("youtube");
	settle();
	check(pictures::splash("youtube") && alive == 1, "two apps one after the other: the last one's");
	pictures::want("prime");
	settle();
	check(pictures::splash("prime") != nullptr, "an app not looked up yet (just installed)");
	pictures::want("plain");
	settle();
	check(alive == 0, "an app without a picture");
	if (system(("rm -rf " + dir).c_str()) != 0) printf("left behind: %s\n", dir.c_str());
	if (!failed) printf("test-pictures: ok\n");
	return failed ? 1 : 0;
}
