#include "data/running_apps.h"

#include <cassert>
#include <string>
#include <vector>

namespace {
std::vector<std::string> commands;
std::string running;
std::string after;
}

std::string hbc_exec (const std::string &cmd, int, bool *, std::string *) {
	commands.push_back(cmd);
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
}
