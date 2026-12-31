// The TV switched off by itself: two settings (Settings → Home screen → TV power).
// "Auto off when idle" is the launcher's (15 minutes to 4 hours without a key, and no film or music). On its own screens the launcher
// counts itself, here: a minute before, a banner says so, and a key keeps the TV on. In the apps tools/idleoff.sh counts, beside the
// launcher; the inputs and live TV are not counted. The first one is also a tile of Quick settings.
// "Auto Power Off (LG)" is the TV's own (time/automaticStandBy: 2, 4, 6 or 8 hours without a key, whatever is on).
#pragma once

#include <optional>
#include <string>
#include <vector>

/** The launcher's setting, in minutes; 0: off. */
extern const std::vector<int> IDLE_OFF_MINUTES;
/** The TV's own setting. */
extern const char *const TV_IDLE_CATEGORY;
extern const char *const TV_IDLE_KEY;

struct TvIdle {
	std::vector<int> hours;      // the ones its menu shows, without off
	int now = 0;                 // the one that is on, 0: off
};
/** The TV's setting from its replies (getSystemSettings and getSystemSettingDesc); none: the TV has none, or its menu does not show it. */
std::optional<TvIdle> tv_idle (const std::string &settings, const std::string &desc);

/** "15 minutes", "4 hours", or "Off". */
std::string idle_minutes_text (int minutes);
std::string idle_hours_text (int hours);

class IdleOff {
public:
	static constexpr double WARN_MS = 60000;
	enum class Step { none, warn, off };
	/** What is to be done now. `since`: the last key (or the launcher coming to the front, the TV waking up); `counting`: the launcher
	 *  is in front of a TV that is on. The TV goes off only a whole minute after the banner came, however late it came, and once: if
	 *  it stays on, not again until a key. */
	Step tick (double now, double since, int minutes, bool counting);
	/** When there is something to do next (of `now_ms`), or -1. */
	double next (double since, int minutes, bool counting) const;
	/** The minute of the banner. */
	bool warning () const { return warned_ >= 0 && !done_; }

private:
	double since_ = -1, warned_ = -1;
	bool done_ = false;
};

/** The command that switches the TV off (as root), if it is on: a TV already in standby is left alone. Its reply is the TV's. */
std::string idle_off_command ();
/** The command (as root) that starts the count in the apps, or ends it (0 minutes). `home`: the id the launcher runs under. */
std::string idle_apps_command (const std::string &app_id, const std::string &home, int minutes, const std::string &warning);
