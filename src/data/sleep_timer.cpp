#include "data/sleep_timer.h"

#include <nlohmann/json.hpp>

#include <algorithm>

using json = nlohmann::json;

const std::vector<int> SLEEP_MINUTES = {15, 30, 60, 90, 120};
const char *const SLEEP_LEFT_URI = "luna://com.webos.service.tvReservationAgent/timer/sleep/getRemainTime";
const char *const SLEEP_SET_URI = "luna://com.webos.service.tvReservationAgent/timer/sleep/add";

std::string sleep_payload (int minutes) { return json({{"sleepTimeMinute", minutes}}).dump(); }

std::optional<int> sleep_left (const std::string &reply) {
	size_t b = reply.find('{');
	json j = json::parse(b == std::string::npos ? std::string() : reply.substr(b), nullptr, false);
	if (!j.is_object() || !j.contains("returnValue") || j["returnValue"] != true) return std::nullopt;
	auto number = [&] (const char *key) { return j.contains(key) && j[key].is_number() ? j[key].get<int>() : 0; };
	return std::max(0, number("sleepTimeMinute") * 60 + number("sleepTimeSecond"));
}

int sleep_minutes_left (int seconds) { return (seconds + 59) / 60; }
