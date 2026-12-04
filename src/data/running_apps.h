#pragma once

#include <string>

enum class CloseAppResult { closed, not_running, reopened, protected_app, failed };

bool can_target_running_app (const std::string &id, const std::string &launcher_id);
// Call on a worker thread. The app is reported closed once SAM stops listing it.
CloseAppResult close_running_app (const std::string &id, const std::string &launcher_id);
