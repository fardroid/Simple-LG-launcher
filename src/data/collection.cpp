#include "data/collection.h"

#include "sys/fs.h"

#include <nlohmann/json.hpp>

#include <algorithm>

using json = nlohmann::json;

const char *COLLECTION_FEED = "https://raw.githubusercontent.com/fardroid/Simple-LG-launcher/main/repo/wallpapers.json";

const std::vector<std::string> &collection_groups () {
	static const std::vector<std::string> groups = {"mountains", "nature", "space", "abstract"};
	return groups;
}

namespace {

bool plain_id (const std::string &id) {
	if (id.empty() || id.size() > 40) return false;
	for (char c : id)
		if (!((c >= 'a' && c <= 'z') || (c >= '0' && c <= '9') || c == '-' || c == '_')) return false;
	return true;
}

bool secure (const std::string &url, bool local) {
	// a test list may also name files on the TV, or a server on the TV itself
	return url.rfind("https://", 0) == 0 || (local && (url.rfind("file:///", 0) == 0 || url.rfind("http://127.0.0.1:", 0) == 0));
}

std::string text (const json &o, const char *key) {
	auto it = o.find(key);
	return it != o.end() && it->is_string() ? it->get<std::string>() : std::string();
}

long number (const json &o, const char *key) {
	auto it = o.find(key);
	return it != o.end() && it->is_number_integer() ? it->get<long>() : 0;
}

}  // namespace

std::vector<CollectionPhoto> parse_collection (const std::string &json_text, bool local) {
	std::vector<CollectionPhoto> out;
	json j = json::parse(json_text, nullptr, false);
	if (!j.is_object() || !j.contains("photos") || !j["photos"].is_array()) return out;
	const auto &groups = collection_groups();
	std::set<std::string> seen;
	for (const auto &p : j["photos"]) {
		if (!p.is_object()) continue;
		CollectionPhoto c;
		c.id = text(p, "id");
		c.group = text(p, "group");
		c.title = text(p, "title");
		c.author = text(p, "author");
		c.licence = text(p, "licence");
		c.source = text(p, "source");
		c.url = text(p, "url");
		c.sha256 = text(p, "sha256");
		c.thumb = text(p, "thumb");
		c.thumbSha256 = text(p, "thumbSha256");
		c.size = number(p, "size");
		c.thumbSize = number(p, "thumbSize");
		if (!plain_id(c.id) || seen.count(c.id)) continue;
		if (std::find(groups.begin(), groups.end(), c.group) == groups.end()) continue;
		if (!secure(c.url, local) || !secure(c.thumb, local) || c.sha256.size() != 64 || c.thumbSha256.size() != 64) continue;
		if (c.title.empty()) c.title = c.id;
		seen.insert(c.id);
		out.push_back(c);
	}
	return out;
}

std::vector<std::string> first_wallpaper (const std::string &data_dir) {
	// the first is assets/app/first-wallpaper.jpg; tests.cpp holds them against repo/wallpapers.json
	static const char *MOUNTAINS[] = {
		"mfc774a30", "m246aac5f", "m2a8ce012", "mdb7ce702", "m8650a136", "mfc3b2b10", "m7b082403", "ma089c85f",
		"m75ac97fb", "m916f9bfd", "m4f0fe3ef", "m6d75c6c7", "medd01559", "m06b99a1d", "m06c9deb4", "m0aaf7f13",
		"m52baa9f9", "m7591f993", "mcdc7f412", "m527a9dca", "maec6cba2", "ma0a02cb2", "m99c9693d", "m926f1975",
		"me7f6c0d4", "m9e62c262", "m31e582a0", "me303016c", "mfa500ec3"
	};
	std::vector<std::string> out;
	for (const char *id : MOUNTAINS) out.push_back(collection_file(data_dir, id));
	return out;
}

bool place_first_photo (const std::string &packed, const std::string &data_dir) {
	std::string data;
	return read_file(packed, data, 8u << 20) && make_dirs(collection_dir(data_dir)) && write_file(first_wallpaper(data_dir)[0], data);
}

std::string collection_list_file (const std::string &data_dir) { return join_path(data_dir, "collection-list.json"); }
std::string collection_dir (const std::string &data_dir) { return join_path(data_dir, "collection"); }
std::string collection_thumbs_dir (const std::string &data_dir) { return join_path(data_dir, "collection-thumbs"); }
std::string collection_file (const std::string &data_dir, const std::string &id) { return join_path(collection_dir(data_dir), id + ".jpg"); }
std::string collection_thumb (const std::string &data_dir, const std::string &id) { return join_path(collection_thumbs_dir(data_dir), id + ".jpg"); }

std::vector<std::string> unused_collection_files (const std::string &data_dir, const std::set<std::string> &keep) {
	std::vector<std::string> out;
	std::string dir = collection_dir(data_dir);
	for (auto &e : list_dir(dir)) {
		if (e.dir) continue;
		std::string path = join_path(dir, e.name);
		if (!keep.count(path)) out.push_back(path);
	}
	return out;
}
