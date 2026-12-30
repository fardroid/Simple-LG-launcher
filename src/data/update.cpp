#include "data/update.h"

#include "sys/luna.h"

#include <nlohmann/json.hpp>

#include <algorithm>
#include <cstdlib>

using json = nlohmann::json;

const char *UPDATE_FEED = "https://raw.githubusercontent.com/fardroid/Simple-LG-launcher/main/repo/apps.json";

std::optional<UpdateInfo> parse_update_feed (const std::string &json_text, const std::string &app_id, bool local) {
	json j = json::parse(json_text, nullptr, false);
	if (!j.is_object() || !j.contains("packages") || !j["packages"].is_array()) return std::nullopt;
	for (const auto &p : j["packages"]) {
		if (!p.is_object() || !p.contains("manifest") || !p["manifest"].is_object()) continue;
		const json &m = p["manifest"];
		if (m.value("id", std::string()) != app_id) continue;
		UpdateInfo u;
		u.version = m.value("version", std::string());
		u.url = m.value("ipkUrl", std::string());
		if (m.contains("ipkHash") && m["ipkHash"].is_object()) u.sha256 = m["ipkHash"].value("sha256", std::string());
		if (m.contains("ipkSize") && m["ipkSize"].is_number()) u.size = m["ipkSize"].get<long>();
		// a package that cannot be checked is not offered
		bool secure = u.url.rfind("https://", 0) == 0 || (local && u.url.rfind("file:///", 0) == 0);
		if (u.version.empty() || !secure || u.sha256.size() != 64) return std::nullopt;
		return u;
	}
	return std::nullopt;
}

bool version_newer (const std::string &a, const std::string &b) {
	const char *x = a.c_str(), *y = b.c_str();
	while (*x || *y) {
		char *ex, *ey;
		long nx = strtol(x, &ex, 10), ny = strtol(y, &ey, 10);
		if (nx != ny) return nx > ny;
		x = *ex == '.' ? ex + 1 : ex;
		y = *ey == '.' ? ey + 1 : ey;
		// anything that is not a number ends the comparison (2.0.0 and 2.0.0-rc are the same here)
		if ((*x && (*x < '0' || *x > '9')) || (*y && (*y < '0' || *y > '9'))) break;
	}
	return false;
}

std::string update_file (const std::string &data_dir, const std::string &version) {
	std::string safe;
	for (char c : version) if (isalnum((unsigned char)c) || c == '.' || c == '-') safe += c;
	return data_dir + "/update-" + safe + ".ipk";
}

std::vector<std::string> whats_new (const std::string &json_text, const std::string &from, const std::string &to, const std::string &lang) {
	std::vector<std::string> out;
	json j = json::parse(json_text, nullptr, false);
	if (!j.is_object()) return out;
	std::vector<std::string> versions;
	for (auto it = j.begin(); it != j.end(); ++it)
		if (it.value().is_object() && version_newer(it.key(), from) && !version_newer(it.key(), to)) versions.push_back(it.key());
	std::sort(versions.begin(), versions.end(), [] (const std::string &a, const std::string &b) { return version_newer(a, b); });
	for (auto &v : versions) {
		const json &e = j[v];
		const json *lines = e.contains(lang) && e[lang].is_array() ? &e[lang] : e.contains("en") && e["en"].is_array() ? &e["en"] : nullptr;
		if (!lines) continue;
		for (auto &l : *lines) if (l.is_string() && !l.get<std::string>().empty()) out.push_back(l.get<std::string>());
	}
	return out;
}

std::string whats_new_url (const std::string &feed) {
	const std::string name = "apps.json";
	if (feed.size() < name.size() || feed.compare(feed.size() - name.size(), name.size(), name) != 0) return "";
	return feed.substr(0, feed.size() - name.size()) + "whatsnew.json";
}

std::string install_script (const std::string &file, const std::string &version, const std::string &appinfo, const std::string &result, const std::string &open_id) {
	const std::string payload = json({{"id", "com.ares.defaultName"}, {"ipkUrl", file}, {"subscribe", true}}).dump(), log = result + ".log", ended = result + ".ended", pid = result + ".pid";
	std::string dots;                                      // the version in a pattern: its dots are dots
	for (char c : version) dots += c == '.' ? std::string("\\.") : std::string(1, c);
	const std::string there = "grep -q '\"version\": *\"" + dots + "\"' " + shell_quote(appinfo) + " 2>/dev/null";
	// (a package the TV cannot install is told by "state":"install failed" with a "reason", in a subscription that goes on; a call it
	// refuses by an errorText)
	// (on webOS 5 luna-send ends before the reply when its input is at the end: /dev/zero never is. The installer may go on all
	// the same, so the 30 s)
	return "rm -f " + ended + " " + pid + "; "
		"( luna-send -w 300000 -i luna://com.webos.appInstallService/dev/install " + shell_quote(payload) + " > " + log + " 2>&1 </dev/zero & echo $! > " + pid + "; wait $!; echo > " + ended + " ) & "
		"i=0; quiet=0; "
		"until " + there + " || grep -qE " + shell_quote(R"(errorText|"state" *: *"[^"]*fail)") + " " + log + " || [ $i -ge 240 ] || [ $quiet -ge 30 ]; do sleep 1; i=$((i + 1)); [ -f " + ended + " ] && quiet=$((quiet + 1)); done; "
		"sleep 2; kill $(cat " + pid + ") 2>/dev/null; "
		"if " + there + "; then echo installed > " + result + "; rm -f " + shell_quote(file) + "; "
		"luna-send -n 1 luna://com.webos.applicationManager/launch " + shell_quote(json({{"id", open_id}}).dump()) + " </dev/zero; "
		"else why=$(grep -E 'errorText|fail' " + log + " | sed -n -e 's/.*\"errorText\" *: *\"\\([^\"]*\\)\".*/\\1/p' -e 's/.*\"reason\" *: *\"\\([^\"]*\\)\".*/\\1/p' | tail -n 1 | cut -c 1-120); echo \"failed $why\" > " + result + "; fi; "
		"rm -f " + ended + " " + pid;
}

int install_result (const std::string &line, std::string &why) {
	why.clear();
	if (line.rfind("installed", 0) == 0) return 1;
	if (line.rfind("failed", 0) != 0) return -1;
	why = line.substr(6);
	while (!why.empty() && isspace((unsigned char)why.back())) why.pop_back();
	while (!why.empty() && isspace((unsigned char)why.front())) why.erase(why.begin());
	return 0;
}
