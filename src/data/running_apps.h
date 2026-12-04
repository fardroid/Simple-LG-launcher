#pragma once

#include <optional>
#include <string>
#include <vector>

enum class CloseAppResult { closed, not_running, reopened, protected_app, failed };

struct RunningApp { std::string id; bool can_close; };
struct CloseAppsResult { int closed = 0, not_running = 0, reopened = 0, failed = 0; };

bool can_target_running_app (const std::string &id, const std::string &launcher_id);
// Call on a worker thread. The app is reported closed once SAM stops listing it.
CloseAppResult close_running_app (const std::string &id, const std::string &launcher_id);
// Use the same protection rules for the list and each individual close request.
std::optional<std::vector<RunningApp>> list_running_apps (const std::string &launcher_id);
std::optional<CloseAppsResult> close_all_running_apps (const std::string &launcher_id);
