#include "data/running_apps.h"
#include "sys/luna.h"

#include <nlohmann/json.hpp>
#include <algorithm>
#include <chrono>
#include <optional>
#include <regex>
#include <set>
#include <thread>
#include <utility>

namespace {

using json = nlohmann::json;
const std::regex APP_ID("[A-Za-z0-9][A-Za-z0-9._-]{0,127}");
const std::regex HDMI_ID(R"(com\.webos\.app\.hdmi[0-9]+)");
const std::set<std::string> PROTECTED{
	"tld.my.simplelauncher", "com.webos.app.home", "com.webos.app.fullhome",
	"com.webos.app.livetv", "org.webosbrew.hbchannel", "com.webos.app.inputcommon",
	"com.webos.app.externalinput", "com.webos.app.tvhotkey", "airplay",
	"com.palm.app.settings", "com.webos.app.settings"
};
const std::set<std::string> TYPES{"web", "native", "native_mvpd", "native_qt", "qml"};
const std::string SAM = "com.webos.applicationManager/";
const std::string WAM = "com.webos.service.webappmanager/";

json call (const std::string &method, const json &payload = json::object()) {
	// CX firmware's luna-send exits before the reply if stdin is at EOF.
	auto out = hbc_exec("/usr/bin/luna-send -n 1 -w 2500 luna://" + method + " " + shell_quote(payload.dump()) + " </dev/zero", 5000);
	auto reply = json::parse(out, nullptr, false);
	if (!reply.is_object() || reply["returnValue"] != true) return nullptr;
	return reply;
}

std::optional<json> running_list () {
	auto reply = call(SAM + "running");
	if (!reply.is_object() || !reply["running"].is_array()) return std::nullopt;
	return std::move(reply["running"]);
}

// Missing optional: the running list could not be read. Null value: the app is absent.
std::optional<json> running_app (const std::string &id) {
	auto list = running_list();
	if (!list) return std::nullopt;
	for (auto &app : *list)
		if (app.is_object() && app.contains("id") && app["id"] == id) return std::move(app);
	return json(nullptr);
}

bool closeable_type (const json &app) {
	auto type = app.find("appType");
	return type != app.end() && type->is_string() && TYPES.count(type->get<std::string>())
		&& !("home" == app.value("defaultWindowType", json{}));
}

}  // namespace

bool can_target_running_app (const std::string &id, const std::string &launcher_id) {
	return id != launcher_id && std::regex_match(id, APP_ID) && !PROTECTED.count(id) && !std::regex_match(id, HDMI_ID);
}

CloseAppResult close_running_app (const std::string &id, const std::string &launcher_id) {
	using Result = CloseAppResult;
	if (!can_target_running_app(id, launcher_id)) return Result::protected_app;
	auto app = running_app(id);
	if (!app) return Result::failed;
	if (app->is_null()) return Result::not_running;
	if (!closeable_type(*app)) return Result::protected_app;
	const auto type = (*app)["appType"];
	const auto pid = (*app)["processid"];
	const auto reply = type == "web" ? call(WAM + "killApp", {{"appId", id}})
		: call(SAM + "closeByAppId", {{"id", id}, {"forceMode", true}});

	const auto deadline = std::chrono::steady_clock::now() + std::chrono::milliseconds(12500);
	do {
		auto current = running_app(id);
		if (!current) return Result::failed;
		if (current->is_null()) return reply.is_null() ? Result::not_running : Result::closed;
		const auto current_pid = (*current)["processid"];
		if (!pid.is_null() && pid != "" && !current_pid.is_null() && current_pid != "" && pid != current_pid) return Result::reopened;
		if (reply.is_null() || std::chrono::steady_clock::now() >= deadline) break;
		std::this_thread::sleep_for(std::chrono::milliseconds(500));
	} while (true);
	return Result::failed;
}

namespace {

// The running apps that may be listed and closed: on the launcher's list, not protected, of a type that closes; once each.
std::vector<json> eligible (const json &running, const std::string &launcher_id, const std::set<std::string> &known) {
	std::vector<json> out;
	std::set<std::string> seen;
	for (const auto &app : running) {
		if (!app.is_object()) continue;
		auto value = app.find("id");
		if (value == app.end() || !value->is_string()) continue;
		auto id = value->get<std::string>();
		if (!known.count(id) || !can_target_running_app(id, launcher_id) || !closeable_type(app) || !seen.insert(id).second) continue;
		out.push_back(app);
	}
	return out;
}

bool same_process (const json &before, const json &now) {
	auto a = before.value("processid", json()), b = now.value("processid", json());
	return a.is_null() || a == "" || b.is_null() || b == "" || a == b;
}

}  // namespace

std::optional<std::vector<std::string>> list_running_apps (const std::string &launcher_id, const std::set<std::string> &known) {
	auto list = running_list();
	if (!list) return std::nullopt;
	std::vector<std::string> ids;
	for (const auto &app : eligible(*list, launcher_id, known)) ids.push_back(app["id"].get<std::string>());
	return ids;
}

std::optional<CloseAppsResult> close_all_running_apps (const std::string &launcher_id, const std::set<std::string> &known) {
	// a fresh list at the moment of the press: only what runs now is closed
	auto list = running_list();
	if (!list) return std::nullopt;
	auto targets = eligible(*list, launcher_id, known);
	CloseAppsResult result;
	if (targets.empty()) return result;
	// every request at once, in one call; whether each app went is read from the running list below
	std::string command;
	for (const auto &app : targets) {
		std::string id = app["id"].get<std::string>();
		bool web = app["appType"] == "web";
		json payload = web ? json{{"appId", id}} : json{{"id", id}, {"forceMode", true}};
		command += "/usr/bin/luna-send -n 1 -w 2500 luna://" + (web ? WAM + "killApp" : SAM + "closeByAppId") + " " + shell_quote(payload.dump()) + " </dev/zero >/dev/null 2>&1 & ";
	}
	hbc_exec(command + "wait", 8000);

	std::vector<int> state(targets.size(), 0);     // 0: still running, 1: closed, 2: reopened
	const auto deadline = std::chrono::steady_clock::now() + std::chrono::milliseconds(12500);
	for (;;) {
		auto now = running_list();
		if (now) {
			for (size_t i = 0; i < targets.size(); i++) {
				if (state[i]) continue;
				auto found = std::find_if(now->begin(), now->end(), [&] (const json &a) { return a.is_object() && a.value("id", json()) == targets[i]["id"]; });
				if (found == now->end()) state[i] = 1;
				else if (!same_process(targets[i], *found)) state[i] = 2;
			}
		}
		if (std::all_of(state.begin(), state.end(), [] (int s) { return s != 0; }) || std::chrono::steady_clock::now() >= deadline) break;
		std::this_thread::sleep_for(std::chrono::milliseconds(500));
	}
	for (int s : state) {
		if (s == 1) ++result.closed;
		else if (s == 2) ++result.reopened;
		else ++result.failed;
	}
	return result;
}
