#include "data/idle_off.h"

#include "data/homemode.h"
#include "data/prefs.h"
#include "data/quick.h"
#include "sys/luna.h"
#include "i18n/i18n.h"

#include <nlohmann/json.hpp>

#include <cstdlib>

using json = nlohmann::json;

const std::vector<int> IDLE_OFF_MINUTES = {0, 15, 30, 60, 120, 240};
const char *const TV_IDLE_CATEGORY = "time";
const char *const TV_IDLE_KEY = "automaticStandBy";

std::optional<TvIdle> tv_idle (const std::string &settings, const std::string &desc) {
	const std::string now = setting_from_reply(settings, TV_IDLE_KEY);
	size_t b = desc.find('{');
	json j = json::parse(b == std::string::npos ? std::string() : desc.substr(b), nullptr, false);
	if (now.empty() || !j.is_object() || !j["results"].is_array() || j["results"].empty()) return std::nullopt;
	const json &r = j["results"][0];
	// (the key is there in every country, its menu only in some)
	if (!r.is_object() || !r.contains("ui") || !r["ui"].is_object() || !r["ui"].value("visible", false)) return std::nullopt;
	TvIdle tv;
	for (auto &v : values_from_desc(desc, TV_IDLE_KEY)) if (int h = std::atoi(v.c_str()); h > 0) tv.hours.push_back(h);
	if (tv.hours.empty()) return std::nullopt;
	tv.now = std::atoi(now.c_str());
	return tv;
}

std::string idle_minutes_text (int minutes) { return minutes > 0 ? interval_text(minutes * 60) : tr("Off", "Выкл."); }
std::string idle_hours_text (int hours) { return idle_minutes_text(hours * 60); }

IdleOff::Step IdleOff::tick (double now, double since, int minutes, bool counting) {
	if (since != since_ || !counting || minutes <= 0) { since_ = since; warned_ = -1; done_ = false; }
	if (!counting || minutes <= 0 || done_) return Step::none;
	if (warned_ < 0) {
		if (now < since + minutes * 60000.0 - WARN_MS) return Step::none;
		warned_ = now;
		return Step::warn;
	}
	if (now < warned_ + WARN_MS) return Step::none;
	done_ = true;
	return Step::off;
}

double IdleOff::next (double since, int minutes, bool counting) const {
	if (!counting || minutes <= 0) return -1;
	if (since != since_) return since + minutes * 60000.0 - WARN_MS;
	return done_ ? -1 : warned_ >= 0 ? warned_ + WARN_MS : since + minutes * 60000.0 - WARN_MS;
}

// "autoOff" is the reason the TV's own switch-off gives; one that does not know it takes the remote's
std::string idle_off_command () {
	const std::string power = "luna-send -n 1 luna://com.webos.service.tvpower/power/";
	return power + "getPowerState '{}' | grep -qE '\"state\": *\"(Active|Screen Off|Screen Saver)\"' && for r in autoOff remoteKey; do "
		"R=$(" + power + "powerOff \"{\\\"reason\\\":\\\"$r\\\"}\"); echo \"$R\"; case \"$R\" in *'\"returnValue\": true'*|*'\"returnValue\":true'*) break;; esac; done";
}

std::string idle_apps_command (const std::string &app_id, const std::string &home, int minutes, const std::string &warning) {
	const std::string script = "sh '" + tools_dir(app_id) + "/idleoff.sh' ";
	return minutes > 0 ? script + "start " + std::to_string(minutes) + " '" + home + "' " + shell_quote(warning) : script + "stop";
}
