// How the TV's lists are read (src/data/apps.cpp): directly up to webOS 25, as root first on webOS 26, and the other way when
// the first gives no answer. The bus, the Homebrew Channel and the files are stand-ins.
#include "core/tasks.h"
#include "data/apps.h"
#include "sys/luna.h"

#include <algorithm>
#include <cstdio>
#include <cstdlib>
#include <string>
#include <vector>

namespace {
std::string sdk;                    // what the TV says its release is
bool direct_ok, root_ok;            // does each way get an answer
std::vector<std::string> calls;     // "direct <method>" and "root <method>", in order
int failed;
std::string launched;               // what the app manager was last asked to open
std::vector<std::string> launches;  // everything it was asked to open
std::vector<std::string> says;      // its next answers ("no", "silent"); it says yes after those
bool behind = false;                // a player behind a soundbar on HDMI 1

const std::string DENIED = R"({"returnValue":false,"errorText":"Denied method call"})";

std::string answer (const std::string &call) {
	if (call.find("listLaunchPoints") != std::string::npos)
		return R"({"returnValue":true,"launchPoints":[{"id":"netflix","title":"Netflix"},{"id":"com.webos.app.discovery","title":"Apps"},{"id":"com.webos.app.browser","launchPointId":"com.webos.app.browser_default","lptype":"default","title":"Web Browser","params":{}},{"id":"com.webos.app.browser","launchPointId":"com.webos.app.browser_1","lptype":"bookmark","title":"News","icon":"/f/1.png","params":{"target":"https://news.example/"},"removable":true},{"id":"com.webos.app.browser","launchPointId":"com.webos.app.browser_2","lptype":"bookmark","title":"Mail","params":{"target":"https://mail.example/"}},{"id":"tld.my.simplelauncher","title":"Me"}]})";
	if (call.find("getAllInputStatus") != std::string::npos && behind)
		return R"({"returnValue":true,"devices":[{"id":"HDMI_1","appId":"com.webos.app.hdmi1","label":"HDMI 1","port":1,"subList":[{"id":"SIMPLINK","depth":1,"cecpDevType":5,"uniqueId":5,"physicalAddress":4096},{"id":"SIMPLINK","depth":2,"cecpDevType":4,"uniqueId":7,"physicalAddress":4352}]}]})";
	if (call.find("getAllInputStatus") != std::string::npos)
		return R"({"returnValue":true,"devices":[{"id":"HDMI_2","appId":"com.webos.app.hdmi2","label":"HDMI 2","port":2},{"id":"HDMI_1","appId":"com.webos.app.hdmi1","label":"HDMI 1","port":1}]})";
	if (call.find("getAppLoadStatus") != std::string::npos) return R"({"returnValue":true,"exist":true})";
	return DENIED;
}
std::string method (const std::string &text) {
	for (const char *m : {"listLaunchPoints", "getAllInputStatus", "getAppLoadStatus"}) if (text.find(m) != std::string::npos) return m;
	return text;
}
void eq (const std::string &got, const std::string &want, const char *what) {
	if (got == want) return;
	failed++;
	printf("FAIL %s (got '%s', wanted '%s')\n", what, got.c_str(), want.c_str());
}
std::string joined () { std::string s; for (auto &c : calls) s += (s.empty() ? "" : ", ") + c; return s; }
}  // namespace

void logf (const char *, ...) {}
void run_background (std::function<void()> job) { job(); }
void post_main (std::function<void()> fn) { fn(); }
std::string kept;
bool read_file (const std::string &, std::string &out, size_t) { out = kept; return !kept.empty(); }
bool write_file (const std::string &, const std::string &data) { kept = data; return true; }
std::string join_path (const std::string &a, const std::string &b) { return a + "/" + b; }
std::string shell_quote (const std::string &v) { return "'" + v + "'"; }
void luna_call (const std::string &uri, const std::string &payload, std::function<void(const std::string &)> done, int) {
	if (uri.find("getSystemInfo") != std::string::npos) { done(sdk.empty() ? DENIED : R"({"returnValue":true,"sdkVersion":")" + sdk + "\"}"); return; }
	if (uri.find("applicationManager/launch") != std::string::npos) {
		launched = payload;
		launches.push_back(payload);
		std::string say = says.empty() ? "yes" : says.front();
		if (!says.empty()) says.erase(says.begin());
		done(say == "yes" ? R"({"returnValue":true})" : say == "no" ? R"({"returnValue":false,"errorText":"bad parameters"})" : R"({"returnValue":false,"errorText":"timeout"})");
		return;
	}
	if (uri.find("hbchannel.service/exec") != std::string::npos) {          // the Homebrew Channel, called straight
		calls.push_back("root " + method(payload));
		std::string out = answer(payload), quoted;
		for (char c : out) { if (c == '"') quoted += '\\'; quoted += c; }
		done(root_ok ? "{\"returnValue\":true,\"stdoutString\":\"" + quoted + "\"}" : DENIED);
		return;
	}
	calls.push_back("direct " + method(uri));
	done(direct_ok ? answer(uri) : DENIED);
}
std::string hbc_exec (const std::string &command, int, bool *ok, std::string *why) {
	calls.push_back("root " + method(command));
	if (ok) *ok = root_ok;
	if (!root_ok) { if (why) *why = "timeout"; return ""; }
	return answer(command);
}

int main (int argc, char **argv) {
	// the release is asked once in a run: each release is a run of its own
	if (argc < 2) {
		int bad = 0;
		for (const char *r : {"10.3.2", "11.2.0", "none"}) if (system((std::string(argv[0]) + " " + r).c_str()) != 0) bad++;
		if (!bad) printf("test-apps: ok\n");
		return bad ? 1 : 0;
	}
	std::string arg = argv[1];
	sdk = arg == "none" ? "" : arg;
	bool root_first = arg == "11.2.0";
	const std::string one = root_first ? "root " : "direct ", two = root_first ? "direct " : "root ";
	bool &first_ok = root_first ? root_ok : direct_ok, &second_ok = root_first ? direct_ok : root_ok;

	std::string ids;
	auto apps = [&] { ids.clear(); calls.clear(); list_apps([&] (std::vector<AppEntry> a) { for (auto &e : a) ids += e.id + " "; }); };
	first_ok = true; second_ok = true;
	apps();
	eq(ids, "netflix com.webos.app.discovery com.webos.app.browser com.webos.app.browser_1 com.webos.app.browser_2 ", "the apps, LG's store among them and not the launcher");
	eq(joined(), one + "listLaunchPoints", "the first way is enough when it answers");
	first_ok = false;
	apps();
	eq(ids, "netflix com.webos.app.discovery com.webos.app.browser com.webos.app.browser_1 com.webos.app.browser_2 ", "the apps when the first way is refused");
	eq(joined(), one + "listLaunchPoints, " + two + "listLaunchPoints", "the other way is tried then");
	second_ok = false;
	apps();
	eq(ids, "", "no apps when neither way answers");

	std::string inputs;
	auto read = [&] {
		inputs.clear(); calls.clear();
		list_inputs("Live TV", "Launcher", [&] (std::optional<std::vector<InputSource>> l) {
			if (!l) { inputs = "none"; return; }
			for (auto &i : *l) inputs += i.appId + " ";
		});
	};
	// web pages pinned from the browser: each a tile of its own, opened with its address
	first_ok = true;
	std::vector<AppEntry> list;
	list_apps([&] (std::vector<AppEntry> a) { list = a; });
	cache_apps("apps.json", list);
	for (auto &from : {list, cached_apps("apps.json")}) {
		auto find = [&] (const std::string &id) { for (auto &e : from) if (e.id == id) return e; return AppEntry(); };
		AppEntry news = find("com.webos.app.browser_1"), browser = find("com.webos.app.browser");
		eq(news.title + " " + news.iconPath + " " + std::to_string(news.removable), "News /f/1.png 0", "a pinned page has its own name and icon and is not uninstalled");
		launch_entry(news);
		eq(launched, R"({"id":"com.webos.app.browser","launchPointId":"com.webos.app.browser_1","params":{"target":"https://news.example/"}})", "a pinned page opens at its address");
		eq(browser.bookmark() ? "page" : browser.title, "Browser", "the browser itself stays an app");
		launch_entry(browser);
		eq(launched, R"({"id":"com.webos.app.browser","params":{}})", "the browser opens as before");
	}

	list = with_links(with_links(list, {{"link:abcdef", "https://old.example/", "Old"}}), {{"link:123456", "https://site.example/", "Site"}});
	eq(std::to_string(std::count_if(list.begin(), list.end(), [] (const AppEntry &a) { return a.link(); })) + list.back().title, "1Site", "the pages added from the phone are after the TV's apps, and replace the ones before");
	launch_entry(list.back());
	eq(launched, R"({"id":"com.webos.app.browser","params":{"target":"https://site.example/"}})", "such a page opens in the browser, with no launch point of the TV's");

	first_ok = false; second_ok = true;
	read();
	eq(inputs, "com.webos.app.livetv com.webos.app.hdmi1 com.webos.app.hdmi2 ", "Live TV and the inputs, by port, when the first way is refused");
	eq(joined(), one + "getAllInputStatus, " + two + "getAllInputStatus, " + one + "getAppLoadStatus, " + two + "getAppLoadStatus", "both the inputs and the tuner go the other way");
	second_ok = false;
	read();
	eq(inputs, "none", "an unread list is told from an empty one");

	// HDMI inputs: the player behind a receiver is named, as the TV has it now
	auto open = [&] (const std::string &id, std::vector<std::string> answers) {
		launches.clear(); calls.clear(); says = answers;
		int told = 0; bool ok = false;
		launch_app(id, [&] (bool r) { told++; ok = r; });
		std::string s;
		for (auto &l : launches) s += l + " ";
		return s + (told != 1 ? "told " + std::to_string(told) : ok ? "ok" : "failed");
	};
	const std::string plain1 = R"({"id":"com.webos.app.hdmi1","params":{}} )", id1 = R"({"id":"com.webos.app.hdmi1","params":{"id":"uniqueId","value":"7"}} )",
		full1 = R"({"id":"com.webos.app.hdmi1","params":{"PhysicalAddress":"1100","id":"uniqueId","value":"7"}} )";
	first_ok = second_ok = true;
	eq(open("com.webos.app.hdmi1", {}), plain1 + "ok", "HDMI: a device plugged in directly: the plain input");
	eq(joined(), one + "getAllInputStatus", "HDMI: the TV is asked once, the way that works on it");
	behind = true;
	eq(open("com.webos.app.hdmi1", {}), full1 + "ok", "HDMI: the player behind the soundbar, seen just now");
	eq(open("com.webos.app.hdmi1", {"no"}), full1 + id1 + "ok", "HDMI: the address refused: the device alone");
	eq(open("com.webos.app.hdmi1", {"no", "no"}), full1 + id1 + plain1 + "ok", "HDMI: that refused too: the plain input");
	eq(open("com.webos.app.hdmi1", {"no", "no", "no"}), full1 + id1 + plain1 + "failed", "HDMI: nothing works: told once");
	eq(open("com.webos.app.hdmi1", {"silent"}), full1 + "failed", "HDMI: no answer: not opened a second time");
	first_ok = false;
	eq(open("com.webos.app.hdmi1", {}), full1 + "ok", "HDMI: the inputs not read now: as they were last");
	eq(open("com.webos.app.livetv", {}) + joined(), std::string(R"({"id":"com.webos.app.livetv","params":{}} ok)"), "Live TV and apps open with no question to the TV");
	return failed ? 1 : 0;
}
