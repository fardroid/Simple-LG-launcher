#pragma once

#include <optional>
#include <set>
#include <string>
#include <vector>

enum class CloseAppResult { closed, not_running, reopened, protected_app, failed };

struct CloseAppsResult { int closed = 0, reopened = 0, failed = 0; };

bool can_target_running_app (const std::string &id, const std::string &launcher_id);
// Call on a worker thread. The app is reported closed once SAM stops listing it.
CloseAppResult close_running_app (const std::string &id, const std::string &launcher_id);
// The running apps that are on the launcher's list (`known`) and not protected, in the TV's order. Missing: the list could not
// be read. Call on a worker thread.
std::optional<std::vector<std::string>> list_running_apps (const std::string &launcher_id, const std::set<std::string> &known);
// Closes those that run at the moment of the call, all at once, and waits for them together (about 12 s at most).
std::optional<CloseAppsResult> close_all_running_apps (const std::string &launcher_id, const std::set<std::string> &known);
