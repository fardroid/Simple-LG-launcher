#include "ui/pictures.h"

#include "core/log.h"
#include "core/tasks.h"
#include "gfx/image.h"
#include "sys/fs.h"
#include "sys/luna.h"
#include "ui/anim.h"

#include <nlohmann/json.hpp>

#include <sys/stat.h>
#include <unistd.h>

#include <algorithm>
#include <deque>
#include <map>
#include <set>

using json = nlohmann::json;

namespace {

const int SPLASH_W = 960, SPLASH_H = 540;        // 2 MB of video memory each
const int SHOT_W = 1280, SHOT_H = 720;           // 3.7 MB
const size_t SPLASHES = 6;                       // kept loaded, the last used ones

std::string splash_dir, shot_dir;
bool refused = false, shot_dir_ready = false;

struct Kept { TexturePtr tex; double used = 0; };
std::map<std::string, Kept> splashes;
std::map<std::string, std::string> files;        // an app's start-up picture: the copy's path, empty when it has none
std::set<std::string> asked, loading;
std::deque<std::string> queue;
bool looking = false;
std::string wanted;       // the selected tile's app: loaded as soon as its picture is known

void trim () {
	while (splashes.size() > SPLASHES)
		splashes.erase(std::min_element(splashes.begin(), splashes.end(), [] (const auto &a, const auto &b) { return a.second.used < b.second.used; }));
}

std::string copy_name (const std::string &source, const std::string &version) {
	unsigned long long h = 1469598103934665603ULL;          // FNV-1a
	for (unsigned char c : source + "|" + version) { h ^= c; h *= 1099511628211ULL; }
	char name[32];
	snprintf(name, sizeof name, "%016llx.jpg", h);
	return name;
}

// The start-up picture made into a small copy (worker thread); most apps' folders can be read by root only.
bool make_copy (const std::string &source, const std::string &file) {
	const size_t MOST = 12u << 20;
	std::string data, why;
	if (!read_file(source, data, MOST)) {
		std::string part = file + ".part";
		hbc_exec("cp -f " + shell_quote(source) + " " + shell_quote(part) + " && chmod 644 " + shell_quote(part), 15000);
		bool ok = read_file(part, data, MOST);
		remove(part.c_str());
		if (!ok) return false;
	}
	auto px = decode_memory(data, SPLASH_W, SPLASH_H, &why);
	if (!px) { logf("start-up picture %s: %s", source.c_str(), why.c_str()); return false; }
	return write_file(file, encode_jpeg(*cover(*px, SPLASH_W, SPLASH_H), 88));
}

void look_next ();

void looked (const std::string &id, const std::string &file) {
	files[id] = file;
	looking = false;
	if (id == wanted) pictures::want(id);
	look_next();
}

void look_next () {
	if (looking || queue.empty()) return;
	looking = true;
	std::string id = queue.front();
	queue.pop_front();
	luna_call("luna://com.webos.applicationManager/getAppInfo", json({{"id", id}}).dump(), [id] (const std::string &r) {
		json j = json::parse(r, nullptr, false);
		std::string source, version;
		if (j.is_object() && j.contains("appInfo") && j["appInfo"].is_object()) {
			const json &a = j["appInfo"];
			auto text = [&a] (const char *k) { return a.contains(k) && a[k].is_string() ? a[k].get<std::string>() : std::string(); };
			bool none = a.contains("noSplashOnLaunch") && a["noSplashOnLaunch"].is_boolean() && a["noSplashOnLaunch"].get<bool>();
			std::string name = text("splashBackground"), folder = text("folderPath");
			version = text("version");
			if (!none && !name.empty()) source = name[0] == '/' ? name : folder.empty() ? "" : join_path(folder, name);
		}
		if (source.empty() || !is_picture(source)) { looked(id, ""); return; }
		std::string file = join_path(splash_dir, copy_name(source, version));
		if (file_exists(file)) { looked(id, file); return; }
		run_background([id, source, file] {
			bool ok = make_dirs(splash_dir) && make_copy(source, file);
			post_main([id, file, ok] { looked(id, ok ? file : ""); });
		});
	});
}

// A picture file read off the main thread.
void load_pixels (const std::string &file, bool then_delete, std::function<void(std::shared_ptr<Pixels>)> done) {
	run_soon([file, then_delete, done] {
		std::string data, why;
		std::shared_ptr<Pixels> px;
		if (read_file(file, data, 12u << 20)) px = decode_memory(data, 0, 0, &why);
		else why = "cannot read";
		if (then_delete) remove(file.c_str());
		if (!px) logf("picture %s: %s", file.c_str(), why.c_str());
		post_main([px, done] { done(px); });
	});
}
void load (const std::string &file, bool then_delete, std::function<void(TexturePtr)> done) {
	load_pixels(file, then_delete, [done] (std::shared_ptr<Pixels> px) { done(px ? make_texture(*px) : nullptr); });
}

// What is on the screen, into a file of the launcher's own folder; its path, or empty.
void capture (int w, int h, std::function<void(std::string)> done) {
	static int count = 0;
	std::string file = join_path(shot_dir, std::to_string(++count) + ".jpg");
	json ask = {{"path", file}, {"method", "DISPLAY"}, {"format", "JPG"}, {"width", w}, {"height", h}};
	luna_call("luna://com.webos.service.capture/executeOneShot", ask.dump(), [file, done] (const std::string &r) {
		json j = json::parse(r, nullptr, false);
		if (j.is_object() && j.value("returnValue", false)) { done(file); return; }
		logf("no screenshot: %s", r.substr(0, 160).c_str());
		refused = true;
		remove(file.c_str());
		done("");
	}, 1500);
}

}  // namespace

namespace pictures {

void set_dirs (const std::string &splash, const std::string &shot) {
	splash_dir = splash;
	shot_dir = shot;
	// only this user may look into it, and what an earlier run left there goes
	mkdir(shot_dir.c_str(), 0700);
	struct stat st;
	shot_dir_ready = lstat(shot_dir.c_str(), &st) == 0 && S_ISDIR(st.st_mode) && st.st_uid == geteuid() && chmod(shot_dir.c_str(), 0700) == 0;
	if (!shot_dir_ready) { logf("no folder for the screenshots: %s", shot_dir.c_str()); return; }
	for (auto &e : list_dir(shot_dir)) if (!e.dir) remove(join_path(shot_dir, e.name).c_str());
}

void prepare (const std::vector<std::string> &ids) {
	for (auto &id : ids) if (!id.empty() && asked.insert(id).second) queue.push_back(id);
	look_next();
}

void want (const std::string &id) {
	wanted = id;
	auto f = files.find(id);
	if (f == files.end()) { prepare({id}); return; }
	if (f->second.empty() || splash(id) || !loading.insert(id).second) return;
	load(f->second, false, [id] (TexturePtr t) {
		loading.erase(id);
		if (!t) { files[id].clear(); return; }
		splashes[id] = {t, now_ms()};
		trim();
	});
}

TexturePtr splash (const std::string &id) {
	auto it = splashes.find(id);
	if (it == splashes.end()) return nullptr;
	it->second.used = now_ms();
	return it->second.tex;
}

bool can_shoot () { return shot_dir_ready && !refused; }

void shoot (std::function<void(TexturePtr)> done) {
	double t0 = now_ms();
	capture(SHOT_W, SHOT_H, [t0, done] (const std::string &file) {
		if (file.empty()) { done(nullptr); return; }
		double t1 = now_ms();
		load(file, true, [t0, t1, done] (TexturePtr t) {
			logf("the app's last screen: taken in %.0f ms, ready in %.0f", t1 - t0, now_ms() - t0);
			done(t);
		});
	});
}

}  // namespace pictures
