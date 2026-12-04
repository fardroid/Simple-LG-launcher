#include "data/running_apps.h"

#include <cassert>
#include <functional>
#include <string>
#include <vector>

namespace {
std::vector<std::string> commands;
std::string running;
std::string after;
std::function<std::string(const std::string &)> mock;
}

std::string hbc_exec (const std::string &cmd, int, bool *, std::string *) {
	commands.push_back(cmd);
	if (mock) return mock(cmd);
	if (cmd.find("/running ") != std::string::npos) return running;
	running = after;
	return R"({"returnValue":true})";
}

std::string shell_quote (const std::string &value) { return "'" + value + "'"; }

int main () {
	using Result = CloseAppResult;
	assert(!can_target_running_app("com.webos.app.hdmi3", "tld.my.simplelauncher"));
	assert(!can_target_running_app("com.webos.app.home", "tld.my.simplelauncher"));
	assert(!can_target_running_app("x;id", "tld.my.simplelauncher"));
	assert(close_running_app("tld.my.simplelauncher", "tld.my.simplelauncher") == Result::protected_app);
	assert(commands.empty());

	after = R"({"returnValue":true,"running":[]})";
	running = after;
	assert(close_running_app("org.xbmc.kodi", "tld.my.simplelauncher") == Result::not_running);
	running = R"({"returnValue":true,"running":[{"id":"youtube.leanback.v4","appType":"web","processid":"123"}]})";
	assert(close_running_app("youtube.leanback.v4", "tld.my.simplelauncher") == Result::closed);
	assert(commands[commands.size() - 2].find("/killApp '{\"appId\":\"youtube.leanback.v4\"}'") != std::string::npos);

	running = R"({"returnValue":true,"running":[{"id":"org.xbmc.kodi","appType":"native","processid":"456"}]})";
	after = R"({"returnValue":true,"running":[{"id":"org.xbmc.kodi","appType":"native","processid":"789"}]})";
	assert(close_running_app("org.xbmc.kodi", "tld.my.simplelauncher") == Result::reopened);
	assert(commands[commands.size() - 2].find("/closeByAppId '{\"forceMode\":true,\"id\":\"org.xbmc.kodi\"}'") != std::string::npos);

	running = R"({"returnValue":true,"running":[{"id":"org.xbmc.kodi","appType":"native","defaultWindowType":"home"}]})";
	assert(close_running_app("org.xbmc.kodi", "tld.my.simplelauncher") == Result::protected_app);
	running = R"({"returnValue":true,"running":[{"id":"org.xbmc.kodi","appType":false}]})";
	assert(close_running_app("org.xbmc.kodi", "tld.my.simplelauncher") == Result::protected_app);
	running = R"({"returnValue":true})";
	assert(close_running_app("org.xbmc.kodi", "tld.my.simplelauncher") == Result::failed);

	const std::string launcher = "tld.my.simplelauncher";
	const std::string kodi = R"({"id":"org.xbmc.kodi","appType":"native","processid":"456"})";
	const std::string next_kodi = R"({"id":"org.xbmc.kodi","appType":"native","processid":"789"})";
	const std::string youtube = R"({"id":"youtube.leanback.v4","appType":"web","processid":"123"})";
	const std::string home = R"({"id":"com.webos.app.fullhome","appType":"native","defaultWindowType":"home"})";
	const std::string hdmi = R"({"id":"com.webos.app.hdmi1","appType":"native"})";
	auto list = [&] (const std::string &apps) { return "{\"returnValue\":true,\"running\":[" + apps + "]}"; };
	running = list(home + "," + kodi + "," + kodi + "," + hdmi + "," + youtube + ",null");
	auto entries = list_running_apps(launcher);
	assert(entries && entries->size() == 4);
	assert(!(*entries)[0].can_close && (*entries)[1].can_close && !(*entries)[2].can_close && (*entries)[3].can_close);

	std::vector<std::string> actions;
	mock = [&] (const std::string &cmd) {
		if (cmd.find("/running ") != std::string::npos) return running;
		actions.push_back(cmd);
		if (cmd.find("org.xbmc.kodi") != std::string::npos)
			running = list(home + "," + next_kodi + "," + hdmi + "," + youtube);
		else
			running = list(home + "," + next_kodi + "," + hdmi);
		return std::string(R"({"returnValue":true})");
	};
	auto result = close_all_running_apps(launcher);
	assert(result && result->closed == 1 && result->reopened == 1 && result->failed == 0 && result->not_running == 0);
	assert(actions.size() == 2 && actions[0].find("/closeByAppId ") != std::string::npos && actions[1].find("/killApp ") != std::string::npos);
	running = list(home + "," + hdmi);
	auto none = close_all_running_apps(launcher);
	assert(none && none->closed == 0 && actions.size() == 2);

	running = list(kodi + "," + youtube);
	actions.clear();
	mock = [&] (const std::string &cmd) {
		if (cmd.find("/running ") != std::string::npos) return running;
		actions.push_back(cmd);
		if (cmd.find("org.xbmc.kodi") != std::string::npos)
			return std::string(R"({"returnValue":false})");
		running = list(kodi);
		return std::string(R"({"returnValue":true})");
	};
	result = close_all_running_apps(launcher);
	assert(result && result->failed == 1 && result->closed == 1 && actions.size() == 2);
	mock = [] (const std::string &) { return std::string("bad reply"); };
	assert(!close_all_running_apps(launcher));
}
