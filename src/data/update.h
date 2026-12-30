// New versions of the launcher (Settings → Home screen → About → Check for new versions): the repository the Homebrew Channel
// reads (repo/apps.json on GitHub) names the latest version, its package and that package's SHA-256. The launcher downloads it
// only when asked, checks the sum, and installs it through the root shell as the Homebrew Channel would.
#pragma once

#include <optional>
#include <string>
#include <vector>

extern const char *UPDATE_FEED;     // repo/apps.json on GitHub
/** How often the launcher looks, while it is on (a look that could not reach GitHub waits as long: the next day will do). */
constexpr double UPDATE_EVERY_MS = 24 * 3600 * 1000.0;

struct UpdateInfo {
	std::string version, url, sha256;
	long size = 0;               // bytes; 0 when the repository does not say
	std::string news;            // repo/whatsnew.json as it was read with the feed (empty: not read)
};

/** What is new, from repo/whatsnew.json beside the feed: {"2.6.0": {"en": ["…"], "ru": ["…"]}, …}. The short lines of every version
 *  after `from` up to `to`, the newest first, in `lang` (English when a version has none in it). */
std::vector<std::string> whats_new (const std::string &json_text, const std::string &from, const std::string &to, const std::string &lang);
/** The address of whatsnew.json beside a feed's apps.json (empty when the feed is not named so). */
std::string whats_new_url (const std::string &feed);

/** The package of `app_id` in a Homebrew Channel repository's apps.json, or none. Its address must be https; `local` lets a
 *  file:// one through too (a test repository, named in the data folder's update-feed file). */
std::optional<UpdateInfo> parse_update_feed (const std::string &json_text, const std::string &app_id, bool local = false);
/** a is a later version than b (dotted numbers: 2.0.10 after 2.0.9; a missing part counts as 0). */
bool version_newer (const std::string &a, const std::string &b);
/** Where a downloaded version is kept until it is installed (in the launcher's data folder). */
/** The shell script that installs a downloaded version and opens it (run on the TV by itself: the installer closes the launcher).
 *  It writes one line to `result`: "installed", or "failed" with the installer's own reason when it gave one. It waits for the
 *  new version's number in `appinfo`: 4 minutes at most, and 30 s once the installer has ended without a word. */
std::string install_script (const std::string &file, const std::string &version, const std::string &appinfo, const std::string &result, const std::string &open_id);
/** What that line says: 1 installed, 0 failed (`why`: the installer's reason, or ""), -1 nothing yet. */
int install_result (const std::string &line, std::string &why);

std::string update_file (const std::string &data_dir, const std::string &version);

/** The state shown in Settings, on the home screen's notice and on the row's tile. */
struct UpdateState {
	enum class Step { none, available, downloading, ready, failed } step = Step::none;
	UpdateInfo info;
	double progress = 0;         // 0-1 while downloading
	std::string why;             // failed: what went wrong
	// the look itself (the row under the setting checks again by hand)
	bool checking = false;
	bool latest = false;         // looked, and this is the latest version
	bool unreachable = false;    // the last look could not reach GitHub
};
