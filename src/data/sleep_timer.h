// The TV's own sleep timer (com.webos.service.tvReservationAgent): the TV counts it down and switches itself off, whatever app is on,
// so the launcher only sets it, reads what is left and cancels it. The setting time/sleepTimer of the TV's menu neither starts it nor
// follows it. Not on every webOS (none on 4).
#pragma once

#include <optional>
#include <string>
#include <vector>

/** What the launcher offers, in minutes (the TV takes any number). */
extern const std::vector<int> SLEEP_MINUTES;
extern const char *const SLEEP_LEFT_URI;
extern const char *const SLEEP_SET_URI;
/** The payload that sets it to `minutes` from now; 0 cancels it. */
std::string sleep_payload (int minutes);
/** Seconds left from getRemainTime's reply (whole minutes and the seconds over them), 0: no timer; none: the TV did not say. */
std::optional<int> sleep_left (const std::string &reply);
/** Minutes as they are shown: a minute begun counts as one. */
int sleep_minutes_left (int seconds);
