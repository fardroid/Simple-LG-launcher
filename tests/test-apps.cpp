// How the TV's lists are read (src/data/apps.cpp): directly up to webOS 25, as root first on webOS 26, and the other way when
// the first gives no answer. The bus, the Homebrew Channel and the files are stand-ins.
#include "core/tasks.h"
#include "data/apps.h"
#include "sys/luna.h"

#include <cstdio>
#include <cstdlib>
#include <string>
#include <vector>

namespace {
std::string sdk;                    // what the TV says its release is
bool direct_ok, root_ok;            // does each way get an answer
std::vector<std::string> calls;     // "direct <method>" and "root <method>", in order
int failed;

const std::string DENIED = R"({"returnValue":false,"errorText":"Denied method call"})";

std::string answer (const std::string &call) {
	if (call.find("listLaunchPoints") != std::string::npos)
		return R"({"returnValue":true,"launchPoints":[{"id":"netflix","title":"Netflix"},{"id":"com.webos.app.discovery","title":"Apps"},{"id":"tld.my.simplelauncher","title":"Me"}]})";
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
bool read_file (const std::string &, std::string &, size_t) { return false; }
bool write_file (const std::string &, const std::string &) { return true; }
std::string join_path (const std::string &a, const std::string &b) { return a + "/" + b; }
std::string shell_quote (const std::string &v) { return "'" + v + "'"; }
void luna_call (const std::string &uri, const std::string &, std::function<void(const std::string &)> done, int) {
	if (uri.find("getSystemInfo") != std::string::npos) { done(sdk.empty() ? DENIED : R"({"returnValue":true,"sdkVersion":")" + sdk + "\"}"); return; }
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
	eq(ids, "netflix com.webos.app.discovery ", "the apps, LG's store among them and not the launcher");
	eq(joined(), one + "listLaunchPoints", "the first way is enough when it answers");
	first_ok = false;
	apps();
	eq(ids, "netflix com.webos.app.discovery ", "the apps when the first way is refused");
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
	first_ok = false; second_ok = true;
	read();
	eq(inputs, "com.webos.app.livetv com.webos.app.hdmi1 com.webos.app.hdmi2 ", "Live TV and the inputs, by port, when the first way is refused");
	eq(joined(), one + "getAllInputStatus, " + two + "getAllInputStatus, " + one + "getAppLoadStatus, " + two + "getAppLoadStatus", "both the inputs and the tuner go the other way");
	second_ok = false;
	read();
	eq(inputs, "none", "an unread list is told from an empty one");
	return failed ? 1 : 0;
}
