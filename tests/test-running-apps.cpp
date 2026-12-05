#include "data/running_apps.h"

#include <cassert>
#include <functional>
#include <set>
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
	const std::set<std::string> known{"org.xbmc.kodi", "youtube.leanback.v4", "netflix", "airplay", "com.webos.app.livetv", "com.webos.app.hdmi1"};
	const std::string kodi = R"({"id":"org.xbmc.kodi","appType":"native","processid":"456"})";
	const std::string next_kodi = R"({"id":"org.xbmc.kodi","appType":"native","processid":"789"})";
	const std::string youtube = R"({"id":"youtube.leanback.v4","appType":"web","processid":"123"})";
	const std::string netflix = R"({"id":"netflix","appType":"native_mvpd","processid":"321"})";
	const std::string home = R"({"id":"com.webos.app.home","appType":"native_flutter","defaultWindowType":"card"})";
	const std::string livetv = R"({"id":"com.webos.app.livetv","appType":"native"})";
	const std::string airplay = R"({"id":"airplay","appType":"native"})";
	const std::string hdmi = R"({"id":"com.webos.app.hdmi1","appType":"native"})";
	const std::string stranger = R"({"id":"com.webos.app.lgchannels","appType":"web"})";
	auto list = [&] (const std::string &apps) { return "{\"returnValue\":true,\"running\":[" + apps + "]}"; };

	// only the launcher's own apps, and never a protected one even when the launcher lists it (Live TV, AirPlay, HDMI)
	running = list(home + "," + livetv + "," + kodi + "," + kodi + "," + airplay + "," + hdmi + "," + stranger + "," + youtube + ",null");
	auto ids = list_running_apps(launcher, known);
	assert(ids && (*ids == std::vector<std::string>{"org.xbmc.kodi", "youtube.leanback.v4"}));

	// all at once: one call with every request, then the list read until each is gone or came back
	std::vector<std::string> actions;
	mock = [&] (const std::string &cmd) {
		if (cmd.find("/running ") != std::string::npos) return running;
		actions.push_back(cmd);
		running = list(home + "," + livetv + "," + next_kodi + "," + airplay);
		return std::string(R"({"returnValue":true})");
	};
	running = list(home + "," + livetv + "," + kodi + "," + airplay + "," + youtube + "," + netflix);
	auto result = close_all_running_apps(launcher, known);
	assert(result && result->closed == 2 && result->reopened == 1 && result->failed == 0);
	assert(actions.size() == 1);
	assert(actions[0].find("/closeByAppId '{\"forceMode\":true,\"id\":\"org.xbmc.kodi\"}'") != std::string::npos);
	assert(actions[0].find("/killApp '{\"appId\":\"youtube.leanback.v4\"}'") != std::string::npos);
	assert(actions[0].find("/closeByAppId '{\"forceMode\":true,\"id\":\"netflix\"}'") != std::string::npos);
	assert(actions[0].find("livetv") == std::string::npos && actions[0].find("airplay") == std::string::npos);
	assert(actions[0].rfind(" wait") == actions[0].size() - 5);

	// nothing of ours runs: no call at all
	actions.clear();
	running = list(home + "," + livetv + "," + airplay + "," + stranger);
	result = close_all_running_apps(launcher, known);
	assert(result && result->closed == 0 && result->failed == 0 && actions.empty());

	// the list cannot be read
	mock = [] (const std::string &) { return std::string("bad reply"); };
	assert(!close_all_running_apps(launcher, known));
	assert(!list_running_apps(launcher, known));
}
