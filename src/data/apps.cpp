#include "data/apps.h"

#include "core/log.h"
#include "core/tasks.h"
#include "data/inputs.h"
#include "sys/fs.h"
#include "sys/luna.h"

#include <nlohmann/json.hpp>

#include <algorithm>

using json = nlohmann::json;

namespace {

struct CatalogApp { const char *id, *title, *icon, *color; };
#include "data/catalog.inc"

// apps LG lists that make no sense on the launcher (the launcher itself, promotions)
const char *HIDDEN_IDS[] = {"tld.my.simplelauncher", "tld.my.simplelauncher.native", "google.assistant.promo"};
const char *SETTINGS_IDS[] = {"com.palm.app.settings", "com.webos.app.settings"};
const char *LIVE_TV = "com.webos.app.livetv";
const char *BOOKMARK_COLOR = "#3A3A3C";             // under a site's small icon, or its first letter

std::string pkg_dir = ".";

const CatalogApp *known (const std::string &id) {
	for (const auto &c : CATALOG) if (id == c.id) return &c;
	return nullptr;
}

bool hidden (const std::string &id) {
	for (const char *h : HIDDEN_IDS) if (id == h) return true;
	return false;
}

// What the TV is asked about its apps and inputs. An app may ask by itself up to webOS 25. On webOS 26 (release 11) an installed
// app lost the "public" group and the TV refuses it (issue 34): there the same call is made as root, through the Homebrew
// Channel, as the web version did and as ecklf/lg-luma does. Everywhere the other way is tried when the first gives no answer.
const int ROOT_FIRST = 11;

int release = -1;                                    // the webOS release (10 is webOS 25); 0: the TV did not say
std::vector<std::function<void()>> release_waiting;

void with_release (std::function<void()> fn) {
	if (release >= 0) { fn(); return; }
	release_waiting.push_back(std::move(fn));
	if (release_waiting.size() > 1) return;
	luna_call("luna://com.webos.service.tv.systemproperty/getSystemInfo", R"({"keys":["sdkVersion"]})", [] (const std::string &r) {
		json j = json::parse(r, nullptr, false);
		std::string v = j.is_object() && j.contains("sdkVersion") && j["sdkVersion"].is_string() ? j["sdkVersion"].get<std::string>() : "";
		release = atoi(v.c_str());
		logf("webOS release %s: the TV's lists are read %s first", v.empty() ? "unknown" : v.c_str(), release >= ROOT_FIRST ? "as root" : "directly");
		auto waiting = std::move(release_waiting);
		release_waiting.clear();
		for (auto &fn : waiting) fn();
	}, 4000);
}

using Reply = std::function<void(const json &)>;     // null: no answer with the part asked for

/** The reply when it has `key`, else null (and the refusal in the log). */
json with_key (const std::string &reply, const std::string &uri, const char *key, const char *way) {
	json j = json::parse(reply, nullptr, false);
	if (j.is_object() && j.contains(key)) return j;
	logf("%s (%s): %s", uri.c_str(), way, reply.empty() ? "no answer" : reply.substr(0, 200).c_str());
	return nullptr;
}

void ask_directly (const std::string &uri, const std::string &payload, const char *key, int timeout_ms, Reply done) {
	luna_call(uri, payload, [=] (const std::string &r) { done(with_key(r, uri, key, "directly")); }, timeout_ms);
}

void ask_as_root (const std::string &uri, const std::string &payload, const char *key, int timeout_ms, Reply done) {
	run_background([=] {
		bool ok = false;
		std::string why;
		// webOS 5's luna-send ends before the reply when its input is at the end (as in running_apps.cpp)
		std::string out = hbc_exec("/usr/bin/luna-send -n 1 -w " + std::to_string(timeout_ms) + " " + uri + " " + shell_quote(payload) + " </dev/zero", timeout_ms + 2000, &ok, &why);
		post_main([=] { done(with_key(ok ? out : why, uri, key, "as root")); });
	});
}

const char *INPUTS_URI = "luna://com.webos.service.eim/getAllInputStatus";
std::string inputs_seen;                             // the TV's last reply about its inputs

/** The inputs as they are now, for a launch that waits for them: `done` with the reply, or with the last one when the TV does not
 *  answer at once. On webOS 26 the Homebrew Channel is called straight, not from a worker (those may be busy with slower jobs). */
void inputs_now (std::function<void(const std::string &)> done) {
	auto take = [done] (const std::string &r) {
		if (!with_key(r, INPUTS_URI, "devices", "for a launch").is_null()) inputs_seen = r;
		done(inputs_seen);
	};
	if (release < ROOT_FIRST) { luna_call(INPUTS_URI, "{}", take, 400); return; }
	std::string command = std::string("/usr/bin/luna-send -n 1 -w 600 ") + INPUTS_URI + " '{}' </dev/zero";
	luna_call("luna://org.webosbrew.hbchannel.service/exec", json({{"command", command}}).dump(), [take] (const std::string &r) {
		json j = json::parse(r, nullptr, false);
		take(j.is_object() && j.contains("stdoutString") && j["stdoutString"].is_string() ? j["stdoutString"].get<std::string>() : r);
	}, 700);
}

void ask_tv (const std::string &uri, const std::string &payload, const char *key, int timeout_ms, Reply done) {
	with_release([=] {
		bool root_first = release >= ROOT_FIRST;
		auto first = root_first ? ask_as_root : ask_directly, second = root_first ? ask_directly : ask_as_root;
		first(uri, payload, key, timeout_ms, [=] (const json &j) {
			if (!j.is_null()) done(j);
			else second(uri, payload, key, timeout_ms, done);
		});
	});
}

void app_exists (const std::string &id, std::function<void(bool)> done) {
	ask_tv("luna://com.webos.applicationManager/getAppLoadStatus", json({{"appId", id}}).dump(), "exist", 4000, [done] (const json &j) {
		done(j.is_object() && j["exist"].is_boolean() && j["exist"].get<bool>());
	});
}

}  // namespace

void set_package_dir (const std::string &dir) { pkg_dir = dir; }
const std::string &package_dir () { return pkg_dir; }
int tv_release () { return release; }

void list_apps (std::function<void(std::vector<AppEntry>)> done) {
	ask_tv("luna://com.webos.applicationManager/listLaunchPoints", "{}", "launchPoints", 10000, [done] (const json &j) {
		std::vector<AppEntry> out;
		if (j.is_object() && j["launchPoints"].is_array()) {
			for (auto &p : j["launchPoints"]) {
				std::string id = p.value("id", std::string()), title = p.value("title", std::string());
				if (id.empty() || title.empty() || hidden(id)) continue;
				AppEntry a;
				a.id = id;
				std::string point = p.value("launchPointId", std::string());
				bool page = p.value("lptype", std::string()) == "bookmark" && !point.empty() && point != id;
				const CatalogApp *c = page ? nullptr : known(id);       // a pinned page has its own name and icon, not the browser's
				// the catalogue's titles are shorter than LG's ("IPTV Player" vs "webOS IPTV Player")
				a.title = c ? c->title : title;
				std::string large = p.value("largeIcon", std::string()), icon = p.value("icon", std::string());
				a.iconPath = !large.empty() ? large : icon;
				if (a.iconPath.empty() && c && *c->icon) a.iconPath = join_path(pkg_dir, std::string("icons/apps/") + c->icon);
				if (c) a.color = c->color;
				a.removable = p.contains("removable") && p["removable"].is_boolean() ? (p["removable"].get<bool>() ? 1 : 0) : -1;
				if (page) {
					a.id = point;
					a.appId = id;
					a.params = p.contains("params") && p["params"].is_object() ? p["params"].dump() : "{}";
					a.color = BOOKMARK_COLOR;
					a.removable = 0;                 // "Uninstall" would be the browser's
				}
				out.push_back(a);
			}
		}
		done(out);
	});
}

void list_inputs (const std::string &live_tv_label, const std::string &launcher_label, std::function<void(std::optional<std::vector<InputSource>>)> done) {
	ask_tv(INPUTS_URI, "{}", "devices", 8000, [=] (const json &j) {
		if (!j.is_object() || !j["devices"].is_array()) { done(std::nullopt); return; }
		inputs_seen = j.dump();
		std::vector<InputSource> external;
		for (auto &d : j["devices"]) {
			std::string app = d.value("appId", std::string()), label = d.value("label", std::string());
			bool self = app == "tld.my.simplelauncher" || app == "tld.my.simplelauncher.native";
			if (app.empty() || (label.empty() && !self)) continue;
			InputSource s;
			s.id = d.value("id", std::string());
			s.appId = app;
			s.label = label.empty() ? launcher_label : label;
			s.port = d.value("port", 0);
			s.connected = d.value("connected", true);
			if (hdmi_port(app)) s.device = device_on(d.dump());
			s.icon = d.value("icon", std::string("hdmigeneric.png"));
			if (s.icon.empty()) s.icon = "hdmigeneric.png";
			external.push_back(s);
		}
		std::stable_sort(external.begin(), external.end(), [] (const InputSource &a, const InputSource &b) { return a.port < b.port; });
		app_exists(LIVE_TV, [=] (bool tuner) {
			std::vector<InputSource> out;
			if (tuner) out.push_back({"LIVE_TV", LIVE_TV, live_tv_label, 0, true, "", "tv.png"});
			out.insert(out.end(), external.begin(), external.end());
			done(out);
		});
	});
}

std::vector<AppEntry> with_links (std::vector<AppEntry> apps, const std::vector<WebLink> &links) {
	apps.erase(std::remove_if(apps.begin(), apps.end(), [] (const AppEntry &a) { return a.link(); }), apps.end());
	for (auto &l : links) {
		AppEntry a;
		a.id = l.id;
		a.title = l.title;
		a.color = BOOKMARK_COLOR;
		a.removable = 0;
		a.appId = "com.webos.app.browser";
		a.params = json({{"target", l.url}}).dump();
		apps.push_back(a);
	}
	return apps;
}

std::vector<AppEntry> cached_apps (const std::string &file) {
	std::vector<AppEntry> out;
	std::string raw;
	if (!read_file(file, raw)) return out;
	json j = json::parse(raw, nullptr, false);
	if (!j.is_array()) return out;
	for (auto &a : j) {
		if (!a.is_object()) continue;
		out.push_back({a.value("id", std::string()), a.value("title", std::string()), a.value("icon", std::string()),
			a.value("color", std::string()), a.contains("removable") && a["removable"].is_number_integer() ? a["removable"].get<int>() : -1,
			a.value("appId", std::string()), a.value("params", std::string())});
	}
	return out;
}

void cache_apps (const std::string &file, const std::vector<AppEntry> &apps) {
	json j = json::array();
	for (auto &a : apps) {
		json e = {{"id", a.id}, {"title", a.title}, {"icon", a.iconPath}, {"color", a.color}, {"removable", a.removable}};
		if (a.bookmark()) { e["appId"] = a.appId; e["params"] = a.params; }
		j.push_back(e);
	}
	write_file(file, j.dump());
}

/** `refused`: called instead of `done` when the TV says no (not when it says nothing: it may be opening the app already). */
static void launch (const std::string &id, const json &request, std::function<void(bool)> done, std::function<void()> refused = nullptr) {
	logf("launch %s", id.c_str());
	luna_call("luna://com.webos.applicationManager/launch", request.dump(), [done, refused, id] (const std::string &r) {
		json j = json::parse(r, nullptr, false);
		bool ok = j.is_object() && j.value("returnValue", false);
		if (!ok) logf("launch %s: %s", id.c_str(), r.substr(0, 200).c_str());
		if (!ok && refused && !(j.is_object() && j.value("errorText", std::string()) == "timeout")) { refused(); return; }
		if (done) done(ok);
	});
}

// An HDMI input with a player behind a soundbar or receiver is opened with that player named, as LG's own input list does: the
// receiver switches to it and it wakes up. A TV that refuses the address gets the device's id alone, then the plain input.
static void launch_input (const std::string &id, std::function<void(bool)> done) {
	inputs_now([id, done] (const std::string &reply) {
		auto plain = [id, done] { launch(id, {{"id", id}, {"params", json::object()}}, done); };
		std::string player = player_behind(reply, id);
		if (player.empty()) { plain(); return; }
		logf("%s: the player behind the receiver: %s", id.c_str(), player.c_str());
		json params = json::parse(player);
		std::function<void()> next = plain;
		if (params.contains("PhysicalAddress")) {
			json bare = params;
			bare.erase("PhysicalAddress");
			next = [id, done, bare, plain] { launch(id, {{"id", id}, {"params", bare}}, done, plain); };
		}
		launch(id, {{"id", id}, {"params", params}}, done, next);
	});
}

void launch_app (const std::string &id, std::function<void(bool)> done) {
	if (hdmi_port(id)) launch_input(id, done);
	else launch(id, {{"id", id}, {"params", json::object()}}, done);
}

void launch_entry (const AppEntry &a, std::function<void(bool)> done) {
	if (!a.bookmark()) { launch_app(a.id, done); return; }
	json params = json::parse(a.params, nullptr, false);
	json request = {{"id", a.appId}, {"params", params.is_object() ? params : json::object()}};
	if (!a.link()) request["launchPointId"] = a.id;           // the TV knows only its own
	launch(a.id, request, done);
}

bool opens_over (const std::string &id) {
	for (const char *s : SETTINGS_IDS) if (id == s) return true;
	return false;
}

// the first of the Settings app's ids that exists on this TV; when none can be confirmed, the most likely one anyway
static void try_settings (size_t i, std::function<void(bool)> done) {
	if (i >= sizeof SETTINGS_IDS / sizeof *SETTINGS_IDS) { launch_app(SETTINGS_IDS[0], done); return; }
	app_exists(SETTINGS_IDS[i], [i, done] (bool found) {
		if (found) launch_app(SETTINGS_IDS[i], done);
		else try_settings(i + 1, done);
	});
}

void launch_system_settings (std::function<void(bool)> done) { try_settings(0, done); }
