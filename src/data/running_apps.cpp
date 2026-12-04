#include "data/running_apps.h"
#include "sys/luna.h"

#include <nlohmann/json.hpp>
#include <chrono>
#include <optional>
#include <regex>
#include <set>
#include <thread>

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

// Missing optional: the running list could not be read. Null value: the app is absent.
std::optional<json> running_app (const std::string &id) {
	auto reply = call(SAM + "running");
	if (!reply.is_object() || !reply["running"].is_array()) return std::nullopt;
	for (const auto &app : reply["running"])
		if (app.is_object() && app.contains("id") && app["id"] == id) return app;
	return json(nullptr);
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
	const auto type = (*app)["appType"];
	if (!type.is_string() || !TYPES.count(type.get<std::string>()) || (*app)["defaultWindowType"] == "home")
		return Result::protected_app;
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
