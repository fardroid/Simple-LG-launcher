#include "ui/icons.h"

#include "core/log.h"
#include "core/tasks.h"
#include "data/apps.h"
#include "gfx/ground.h"
#include "gfx/image.h"
#include "gfx/mono.h"
#include "sys/fs.h"
#include "sys/luna.h"

#include <algorithm>
#include <deque>
#include <functional>
#include <mutex>
#include <sstream>
#include <unistd.h>
#include <unordered_map>

namespace {

struct Entry { TexturePtr tex; int limit = 0; bool asked = false, failed = false, grounded = false; std::array<float, 3> ground{}; };
std::unordered_map<std::string, Entry> entries;
std::mutex ready_lock;
std::deque<std::pair<std::string, std::shared_ptr<Pixels>>> ready;
const int UPLOADS_PER_FRAME = 4;
std::string cache_dir;

// Icon paths go into a root shell: plain absolute paths only (as the web version's SAFE_PATH).
bool safe_path (const std::string &p) {
	if (p.empty() || p[0] != '/') return false;
	for (unsigned char c : p) if (!(isalnum(c) || c == '.' || c == '_' || c == '/' || c == '+' || c == '@' || c == '-')) return false;
	return true;
}

std::string cache_file (const std::string &path) {
	unsigned long long h = 1469598103934665603ULL;          // FNV-1a
	for (unsigned char c : path) { h ^= c; h *= 1099511628211ULL; }
	char name[32];
	snprintf(name, sizeof name, "%016llx.img", h);
	return join_path(cache_dir, name);
}

std::string from_base64 (const std::string &in) {
	static int table[256];
	static bool ready = false;
	if (!ready) {
		for (int &t : table) t = -1;
		const char *a = "ABCDEFGHIJKLMNOPQRSTUVWXYZabcdefghijklmnopqrstuvwxyz0123456789+/";
		for (int i = 0; i < 64; i++) table[(unsigned char)a[i]] = i;
		ready = true;
	}
	std::string out;
	int bits = 0, value = 0;
	for (unsigned char c : in) {
		if (table[c] < 0) continue;
		value = (value << 6) | table[c];
		bits += 6;
		if (bits >= 8) { bits -= 8; out += (char)((value >> bits) & 0xFF); }
	}
	return out;
}

// The icon file's bytes without the Homebrew Channel: read directly, else the copy kept from an earlier read. Fast.
bool bytes_here (const std::string &path, std::string &data) {
	if (read_file(path, data, 4u << 20)) return true;
	return !cache_dir.empty() && safe_path(path) && read_file(cache_file(path), data, 4u << 20);
}

// The file as root reads it now; empty when it could not be read.
std::string bytes_by_root (const std::string &path) {
	bool ok = false;
	std::string b64 = hbc_exec("base64 " + shell_quote(path) + " 2>/dev/null | tr -d '\\n'", 15000, &ok);
	return ok ? from_base64(b64) : "";
}

// The same, else through the Homebrew Channel (root), as most apps' icons are in folders this app may not read
// (/media/cryptofs, /mnt/otncabi), and kept for next time.
bool icon_bytes (const std::string &path, std::string &data) {
	if (bytes_here(path, data)) return true;
	if (cache_dir.empty() || !safe_path(path)) return false;
	data = bytes_by_root(path);
	if (data.empty()) return false;
	make_dirs(cache_dir);
	write_file(cache_file(path), data);
	return true;
}

void hand_over (const std::string &key, std::shared_ptr<Pixels> px) {
	{
		std::lock_guard<std::mutex> l(ready_lock);
		ready.emplace_back(key, px);
	}
	post_main([] {});      // wakes the main loop, which uploads it and draws again
}

// An icon no larger than `limit` on its longer side.
std::shared_ptr<Pixels> icon_pixels (const std::string &data, int limit, std::string &why) {
	std::shared_ptr<Pixels> px = decode_memory(data, 0, 0, &why);
	if (px && (px->w > limit || px->h > limit)) {
		double k = (double)limit / std::max(px->w, px->h);
		px = resize(*px, std::max(1, (int)(px->w * k)), std::max(1, (int)(px->h * k)));
	}
	return px;
}

std::shared_ptr<Pixels> logo_of (const std::string &data) {
	std::string why;
	auto px = icon_pixels(data, 400, why);
	return px ? logo_shape(*px) : nullptr;
}

// Off the main thread: the icon's bytes, `make` of them into pixels (null data: could not be read), and those handed over under
// `key`. An icon that is here does not wait for the slow jobs of the start; one only root may read goes among them.
void load (const std::string &path, const std::string &key, std::function<std::shared_ptr<Pixels>(const std::string *)> make) {
	auto finish = [key, make] (const std::string *data) { hand_over(key, make(data)); };
	run_quick([path, finish] {
		std::string data;
		if (bytes_here(path, data)) { finish(&data); return; }
		run_background([path, finish] {
			std::string data;
			finish(icon_bytes(path, data) ? &data : nullptr);
		});
	});
}

void load_icon (const std::string &path, int limit) {
	load(path, path, [path, limit] (const std::string *data) {
		std::string why = "cannot read";
		auto px = data ? icon_pixels(*data, limit, why) : nullptr;
		if (!px) logf("icon %s: %s", path.c_str(), why.c_str());
		return px;
	});
}
void load_logo (const std::string &path) {
	load(path, "shape:" + path, [] (const std::string *data) { return data ? logo_of(*data) : nullptr; });
}

// Which of the kept copies are no longer what the TV has: one command as root for all of them. An app that is gone, or a file
// that cannot be read now, is left as it is. False: the Homebrew Channel did not answer.
bool find_changed (const std::vector<std::string> &paths, std::vector<std::string> &out) {
	std::string command = "md5sum";
	std::vector<std::string> kept;
	for (auto &p : paths) {
		if (!safe_path(p) || access(p.c_str(), R_OK) == 0 || !file_exists(cache_file(p))) continue;
		command += " " + shell_quote(p) + " " + shell_quote(cache_file(p));
		kept.push_back(p);
	}
	if (kept.empty()) return true;
	bool ok = false;
	std::istringstream lines(hbc_exec(command + " 2>/dev/null; true", 15000, &ok));
	if (!ok) return false;
	std::unordered_map<std::string, std::string> sums;         // by the file's path
	for (std::string line; std::getline(lines, line);) {
		while (!line.empty() && line.back() == '\r') line.pop_back();
		if (line.size() > 34) sums[line.substr(34)] = line.substr(0, 32);
	}
	for (auto &p : kept) {
		auto now = sums.find(p), copy = sums.find(cache_file(p));
		if (now != sums.end() && copy != sums.end() && now->second != copy->second) out.push_back(p);
	}
	return true;
}

}  // namespace

namespace icons {

void set_cache_dir (const std::string &dir) { cache_dir = dir; }

bool bytes (const std::string &path, std::string &data) { return icon_bytes(path, data); }

TexturePtr get (const std::string &path, int size) {
	if (path.empty()) return nullptr;
	Entry &e = entries[path];
	if (e.tex || e.failed) return e.tex;
	if (!e.asked) {
		e.asked = true;
		// twice the size it is shown at, at most: sharp when it grows, and small in memory
		int limit = e.limit = size * 2;
		// the package's own symbols (a few KB each) at once, on this thread: in the background they waited behind the
		// apps' icons, which the Homebrew Channel reads for seconds, and Settings and the cards showed empty places meanwhile
		std::string data;
		if (path.rfind(package_dir() + "/glyphs/", 0) == 0 && read_file(path, data, 64u << 10)) {
			std::string why;
			auto px = icon_pixels(data, limit, why);
			if (px) e.tex = make_texture(*px);
			else { logf("icon %s: %s", path.c_str(), why.c_str()); e.failed = true; }
			return e.tex;
		}
		load_icon(path, limit);
	}
	return nullptr;
}

bool logo_png (const std::string &path, std::string &data) {
	std::string icon;
	auto px = icon_bytes(path, icon) ? logo_of(icon) : nullptr;
	if (px) data = shape_png(*px);
	return px != nullptr;
}

bool shape (const std::string &path, TexturePtr &out) {
	// kept beside the icons themselves, under a name no path has
	const std::string key = "shape:" + path;
	Entry &e = entries[key];
	out = e.tex;
	if (e.tex) return true;
	if (e.failed) return false;
	if (!e.asked) {
		e.asked = true;
		load_logo(path);
	}
	return true;
}

void refresh (const std::vector<std::string> &paths, std::function<void(bool)> done) {
	static bool busy = false;
	if (busy || cache_dir.empty()) { done(false); return; }
	busy = true;
	run_background([paths, done] {
		std::vector<std::string> changed;
		bool ok = find_changed(paths, changed);
		for (auto &path : changed) {
			// the copy is replaced only by a whole picture (the app may be being installed at this very moment)
			std::string data = bytes_by_root(path), why = "cannot read";
			if (data.empty() || !decode_memory(data, 0, 0, &why)) { logf("icon %s, a new one: %s", path.c_str(), why.c_str()); continue; }
			write_file(cache_file(path), data);
			logf("icon %s: a new one", path.c_str());
			// what is on the screen is made again from the new copy
			post_main([path] {
				auto icon = entries.find(path), logo = entries.find("shape:" + path);
				if (icon != entries.end() && icon->second.asked) load_icon(path, icon->second.limit);
				if (logo != entries.end() && logo->second.asked) load_logo(path);
			});
		}
		post_main([ok, done] { busy = false; done(ok); });
	});
}

bool ground (const std::string &path, Color &out) {
	auto it = entries.find(path);
	if (it == entries.end() || !it->second.grounded) return false;
	out = {it->second.ground[0], it->second.ground[1], it->second.ground[2]};
	return true;
}

bool upload_ready () {
	bool any = false;
	for (int i = 0; i < UPLOADS_PER_FRAME; i++) {
		std::pair<std::string, std::shared_ptr<Pixels>> item;
		{
			std::lock_guard<std::mutex> l(ready_lock);
			if (ready.empty()) break;
			item = ready.front();
			ready.pop_front();
		}
		Entry &e = entries[item.first];
		// (a second time for the same icon: a new one, in the old one's place)
		e.failed = !item.second;
		e.tex = item.second ? make_texture(*item.second) : nullptr;
		e.grounded = item.second && ground_of(*item.second, e.ground);
		any = true;
	}
	if (any) {
		// (how long the letters stood in the icons' place)
		int waiting = 0, shown = 0;
		for (auto &e : entries) if (e.second.asked) { if (e.second.tex) shown++; else if (!e.second.failed) waiting++; }
		static bool said = false;
		if (!said && !waiting) { said = true; logf("icons: all %d on the screen are ready", shown); }
	}
	return any;
}

}  // namespace icons
