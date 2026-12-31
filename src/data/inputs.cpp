#include "data/inputs.h"

#include <nlohmann/json.hpp>

#include <cstdlib>
#include <vector>

using json = nlohmann::json;

const char *CEC_LIST_URI = "luna://com.webos.service.tv.externaldevice/getExternalInputStatusList";

static std::string trimmed (std::string name) {
	while (!name.empty() && isspace((unsigned char)name.front())) name.erase(name.begin());
	while (!name.empty() && isspace((unsigned char)name.back())) name.pop_back();
	return name;
}

std::map<int, std::string> device_names (const std::string &reply) {
	std::map<int, std::string> out;
	// luna-send prints the reply; anything before its first brace is not part of it
	size_t brace = reply.find('{');
	if (brace == std::string::npos) return out;
	json j = json::parse(reply.substr(brace), nullptr, false);
	if (!j.is_object() || !j.contains("cec") || !j["cec"].is_object()) return out;
	const json &cec = j["cec"];
	if (!cec.contains("cecDeviceList") || !cec["cecDeviceList"].is_array()) return out;
	for (auto &d : cec["cecDeviceList"]) {
		if (!d.is_object() || !d.contains("osdName") || !d["osdName"].is_string()) continue;
		std::string name = trimmed(d["osdName"].get<std::string>());
		int port = 0;
		if (d.contains("portId") && d["portId"].is_number_integer() && d["portId"].get<int>() > 0) port = d["portId"].get<int>();
		else if (d.contains("physicalAddr") && d["physicalAddr"].is_number_integer() && d["physicalAddr"].get<int>() > 0) port = (d["physicalAddr"].get<int>() >> 12) & 0xf;
		if (name.empty() || port <= 0 || out.count(port)) continue;
		out[port] = name;
	}
	return out;
}

int hdmi_port (const std::string &app) {
	const std::string start = "com.webos.app.hdmi";
	if (app.size() != start.size() + 1 || app.compare(0, start.size(), start) != 0) return 0;
	char n = app.back();
	return n >= '1' && n <= '9' ? n - '0' : 0;
}

namespace {

/** A number the TV may give as text; `none` when it is not there, -1 when it is something else. */
long number (const json &d, const char *key, long none) {
	if (!d.contains(key) || d[key].is_null()) return none;
	const json &v = d[key];
	if (v.is_number_integer()) return v.get<long>();
	if (!v.is_string()) return -1;
	std::string s = v.get<std::string>();
	if (s.empty() || s.size() > 6 || s.find_first_not_of("0123456789") != std::string::npos) return -1;
	return atol(s.c_str());
}

/** An HDMI physical address as four hex digits ("3100" for 3.1.0.0); "" when there is none, "?" when it is not one. The TV gives
 *  a decimal number (12544); some firmware writes 0x3100, 3.1.0.0 or 3100. */
std::string address (const json &d, char port) {
	if (!d.contains("physicalAddress") || d["physicalAddress"].is_null()) return "";
	const json &v = d["physicalAddress"];
	const char *HEX = "0123456789abcdef";
	if (v.is_string()) {
		std::string s = v.get<std::string>(), digits;
		for (auto &c : s) c = (char)tolower((unsigned char)c);
		if (s.empty()) return "";
		if (s.size() == 6 && s.compare(0, 2, "0x") == 0) digits = s.substr(2);
		else if (s.size() == 7 && s[1] == '.' && s[3] == '.' && s[5] == '.') digits = {s[0], s[2], s[4], s[6]};
		else if (s.size() == 4 && s[0] == port) digits = s;
		if (!digits.empty()) return digits.find_first_not_of(HEX) == std::string::npos ? digits : "?";
	}
	long n = number(d, "physicalAddress", -1);
	if (n < 0 || n > 0xffff) return "?";
	std::string out(4, '0');
	for (int i = 3; i >= 0; i--, n >>= 4) out[i] = HEX[n & 15];
	return out;
}

}  // namespace

std::string device_on (const std::string &input) {
	json j = json::parse(input, nullptr, false);
	if (!j.is_object() || !j.contains("subList") || !j["subList"].is_array()) return "";
	std::string first;
	for (auto &d : j["subList"]) {
		if (!d.is_object() || !d.contains("id") || d["id"] != "SIMPLINK" || !d.contains("osdName") || !d["osdName"].is_string()) continue;
		std::string name = trimmed(d["osdName"].get<std::string>());
		const long type = number(d, "cecpDevType", -1);
		if (name.empty() || type == 0) continue;                  // 0: the TV itself
		if (type != 5) return name;                               // not a soundbar or receiver
		if (first.empty()) first = name;
	}
	return first;
}

std::string player_behind (const std::string &reply, const std::string &app) {
	int n = hdmi_port(app);
	json j = json::parse(reply, nullptr, false);
	if (!n || !j.is_object() || !j.contains("devices") || !j["devices"].is_array()) return "";
	const char port = (char)('0' + n);
	const json *input = nullptr;
	for (auto &d : j["devices"]) {
		if (!d.is_object() || !d.contains("appId") || d["appId"] != app) continue;
		if (input) return "";                              // listed twice: not clear which
		input = &d;
	}
	if (!input || !input->contains("subList") || !(*input)["subList"].is_array()) return "";
	// CEC device types: 1 recorder, 3 tuner, 4 player (CoreELEC says any of them), 5 a soundbar or receiver
	bool audio = false, player = false;
	std::vector<long> ids;                                 // of the devices plugged into the TV itself
	const json *child = nullptr;
	for (auto &d : (*input)["subList"]) {
		if (!d.is_object() || !d.contains("id") || d["id"] != "SIMPLINK") continue;
		std::string at = address(d, port);
		long depth = number(d, "depth", 0), type = number(d, "cecpDevType", 0);
		if ((at.empty() || at == std::string(1, port) + "000") && (depth ? depth == 1 : !at.empty())) {
			audio = audio || type == 5;
			player = player || type == 4;
			ids.push_back(number(d, "uniqueId", -1));
			continue;
		}
		if (child) return "";                              // two behind it: not for us to choose
		child = &d;
	}
	if (!child || player) return "";
	std::string at = address(*child, port);
	long depth = number(*child, "depth", 0), type = number(*child, "cecpDevType", 0), id = number(*child, "uniqueId", -1);
	if (depth && depth != 2) return "";
	// 3.1.0.0 says by itself that it is behind something; with no address the receiver has to be in the list too
	if (!at.empty() ? at[0] != port || at[1] < '1' || at[1] == 'f' || at[1] == '?' || at.compare(2, 2, "00") != 0 : !audio || depth != 2) return "";
	bool said = child->contains("cecpDevType") && !(*child)["cecpDevType"].is_null();
	if (said ? type != 1 && type != 3 && type != 4 : at.empty()) return "";
	if (id < 1 || id > 254) return "";
	for (long other : ids) if (other == id) return "";
	json out = {{"id", "uniqueId"}, {"value", std::to_string(id)}};
	if (!at.empty()) out["PhysicalAddress"] = at;
	return out.dump();
}
