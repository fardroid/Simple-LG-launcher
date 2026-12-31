#include "ui/wallpaper.h"

#include "core/log.h"
#include "core/tasks.h"
#include "gfx/image.h"
#include "sys/fs.h"
#include "ui/anim.h"

#include <algorithm>
#include <cmath>
#include <cstring>
#include <random>

namespace {
const double FADE_MS = 1400;                   // WALLPAPER.fadeMs
const double RETURN_GRACE_MS = 12000;          // WALLPAPER.returnGraceMs
const size_t MAX_FILES = 400;

std::mt19937 &rng () { static std::mt19937 r{std::random_device{}()}; return r; }

}  // namespace

float frost_blur (int strength) {
	// the blur: 0.45 px at 10 % (0.9 on the screen) up to 5 px at 100 % (10 on the screen), about a pixel more on the screen each
	// step. Less than 0.9 px on the screen did not show on this half-size glass, so 10 % looked like off; up to 14 px, growing as
	// the square, the picture was blurred away by 60 % and the steps above it only made the glass murkier (seen on the TV).
	static const float POWER = std::log(0.09f) / std::log(0.1f);
	float k = std::max(0.f, std::min(1.f, strength / 100.f));
	return k > 0 ? 5 * std::pow(k, POWER) : 0;
}

namespace {

// frostOf (lib/wallpaper.ts): the picture at 960 x 540 (its margins padded first, so the blur does not fade out at the screen's
// edge), blurred by up to 5 px at full strength (10 on the screen), with the shade of
// .wallpaper__scrim over it. `small` is the picture at that size. At 480 x 270 (as the web version) stretching the glass over the
// screen blurred it about as much as the low steps of Frost did, so 30 % and 40 % looked the same (seen on the TV); at 960 x 540
// the stretching blurs half as much and each step shows.
std::shared_ptr<Pixels> frost_of (const Pixels &small, int strength) {
	float k = std::max(0.f, std::min(1.f, strength / 100.f));
	const int W = 960, H = 540, PAD = 80;
	auto padded = resize(small, W + 2 * PAD, H + 2 * PAD);
	auto inner = resize(small, W, H);
	for (int y = 0; y < H; y++) memcpy(&padded->rgba[((size_t)(y + PAD) * padded->w + PAD) * 4], &inner->rgba[(size_t)y * W * 4], (size_t)W * 4);
	if (k > 0) blur(*padded, frost_blur(strength));     // off: clear glass, the picture as it is
	auto out = std::make_shared<Pixels>();
	out->w = W;
	out->h = H;
	out->rgba.resize((size_t)W * H * 4);
	for (int y = 0; y < H; y++) {
		// the shade: 0.22 at the top, 0.08 at 35 %, none from 55 %, 0.5 at the bottom
		float t = (y + 0.5f) / H;
		float shade = t < 0.35f ? 0.22f + (0.08f - 0.22f) * t / 0.35f : t < 0.55f ? 0.08f * (1 - (t - 0.35f) / 0.2f) : 0.5f * (t - 0.55f) / 0.45f;
		const unsigned char *src = &padded->rgba[((size_t)(y + PAD) * padded->w + PAD) * 4];
		unsigned char *dst = &out->rgba[(size_t)y * W * 4];
		for (int x = 0; x < W; x++) {
			for (int c = 0; c < 3; c++) dst[x * 4 + c] = (unsigned char)(src[x * 4 + c] * (1 - shade));
			dst[x * 4 + 3] = 255;
		}
	}
	return out;
}
}  // namespace

std::string Wallpaper::source_key () const {
	std::string k = cfg_.mode + "|" + cfg_.path + "|" + std::to_string(cfg_.intervalSec) + "|" + (cfg_.shuffle ? "1" : "0");
	for (auto &p : cfg_.paths) k += "|" + p;
	return k;
}

// The glass made ahead belongs to the picture on screen: another picture starts afresh.
void Wallpaper::own_cache () {
	if (cache_of_ == cur_.small.get()) return;
	glass_cache_.clear();
	glass_making_.clear();
	cache_of_ = cur_.small.get();
}

void Wallpaper::make_ahead (int frost) {
	if (!ahead_ || !cur_.small || frost < ranges::frost.min || frost > ranges::frost.max || glass_cache_.count(frost) || glass_making_.count(frost)) return;
	glass_making_.insert(frost);
	auto small = cur_.small;
	run_soon([this, small, frost] {
		auto f = frost_of(*small, frost);
		post_main([this, small, frost, f] {
			if (cache_of_ != small.get()) return;
			glass_making_.erase(frost);
			if (ahead_) glass_cache_[frost] = make_texture(*f);
		});
	});
}

// The glass of the picture on screen for frost_: at once when it was made ahead, else made now. Several workers make it: a step
// asked for after another may finish first, so only the last one asked for is shown. Then the steps beside it are made ahead.
void Wallpaper::remake_glass () {
	if (!cur_.small) return;
	own_cache();
	if (frost_ == NO_GLASS) {
		frost_seq_++;          // one being made is not wanted any more
		cur_.glass.frost.reset();
		glass_frost_ = NO_GLASS;
		if (on_glass) on_glass();
		return;
	}
	if (cur_.glass.frost && glass_frost_ >= 0) glass_cache_[glass_frost_] = cur_.glass.frost;
	int gen = generation_, seq = ++frost_seq_, frost = frost_;
	auto it = glass_cache_.find(frost);
	if (it != glass_cache_.end()) {
		cur_.glass.frost = it->second;
		glass_frost_ = frost;
		if (on_glass) on_glass();
	} else {
		auto small = cur_.small;
		run_soon([this, gen, seq, small, frost] {
			auto f = frost_of(*small, frost);
			post_main([this, gen, seq, small, frost, f] {
				if (gen != generation_ || seq != frost_seq_ || cur_.small != small) return;
				cur_.glass.frost = make_texture(*f);
				glass_frost_ = frost;
				if (on_glass) on_glass();
			});
		});
	}
	// only the steps near this one are kept (each is 2 MB of video memory)
	for (auto c = glass_cache_.begin(); c != glass_cache_.end();) c = std::abs(c->first - frost) > 2 * ranges::frost.step ? glass_cache_.erase(c) : std::next(c);
	make_ahead(frost - ranges::frost.step);
	make_ahead(frost + ranges::frost.step);
}

void Wallpaper::configure (const WallpaperConfig &c, const std::string &theme, int frost) {
	theme_ = theme;
	cfg_ = c;
	if (frost != frost_) {
		// another frost: the glass of the picture on screen is made again (the picture itself stays)
		frost_ = frost;
		remake_glass();
	}
	std::string key = source_key();
	bool keep = keep_ && cur_.tex && (c.mode == "image" ? c.path == shown_ : c.mode == "pictures" && std::find(c.paths.begin(), c.paths.end(), shown_) != c.paths.end());
	keep_ = false;
	if (key == key_) return;
	key_ = key;
	generation_++;
	loading_ = false;          // a picture being read is for the old settings: it is dropped when it comes, and must not hold the slideshow up
	files_.clear();
	deck_.clear();
	next_at_ = -1;
	if (cfg_.mode == "gradient") {
		prev_ = cur_;
		prev_.shown_at = now_ms();
		cur_ = Layer();
		cur_.shown_at = now_ms();
		return;
	}
	if (cfg_.mode == "image") { if (!keep) load(cfg_.path); return; }
	int gen = generation_;
	WallpaperConfig cfg = cfg_;
	// the folder's pictures (or the ticked ones), listed off the main thread
	run_soon([this, gen, cfg, keep] {
		std::vector<std::string> files;
		if (cfg.mode == "folder") {
			for (auto &e : list_dir(cfg.path)) {
				if (e.dir || !is_picture(e.name)) continue;
				std::string f = join_path(cfg.path, e.name);
				long size = file_size(f);
				if (size > 0 && size <= LARGE_FILE) files.push_back(f);
				if (files.size() >= MAX_FILES) break;
			}
		} else
			// the ticked ones that are on the TV (the collection's come later, in the background: files_changed())
			for (auto &f : cfg.paths) if (file_exists(f)) files.push_back(f);
		post_main([this, gen, files, keep] {
			if (gen != generation_) return;
			files_ = files;
			logf("wallpaper: %zu pictures", files_.size());
			if (keep) { last_ = shown_; next_at_ = files_.size() > 1 ? now_ms() + step_ms() : -1; }
			else advance(now_ms());
		});
	});
}

void Wallpaper::files_changed (const std::string &arrived) {
	// the picture on screen came again (a newer version of a photo of the collection): shown again, with the new file
	if (!arrived.empty() && arrived == shown_) { load(arrived); if (cfg_.mode == "image") return; }
	if (cfg_.mode == "image") { if (shown_ != cfg_.path) load(cfg_.path); return; }
	if (cfg_.mode != "pictures") return;
	int gen = generation_;
	std::vector<std::string> paths = cfg_.paths;
	run_soon([this, gen, paths] {
		std::vector<std::string> files;
		for (auto &f : paths) if (file_exists(f)) files.push_back(f);
		post_main([this, gen, files] {
			if (gen != generation_) return;
			// the new ones join the shuffled deck too, so they come before the others come again
			for (auto &f : files)
				if (std::find(files_.begin(), files_.end(), f) == files_.end()) deck_.add(f, rng());
			bool first = files_.empty();
			if (files.size() != files_.size()) logf("wallpaper: %zu pictures now", files.size());
			files_ = files;
			if (first) advance(now_ms());
			else if (files_.size() > 1 && next_at_ < 0) next_at_ = now_ms() + step_ms();
		});
	});
}

void Wallpaper::show (const std::string &path, double now) {
	if (cfg_.mode == "gradient" || path == shown_) return;
	last_ = path;
	load(path);
	if (cfg_.mode != "image") next_at_ = now + step_ms();
}

void Wallpaper::advance (double now) {
	if (files_.empty()) return;
	// the screen saver's are always in random order, whatever Shuffle says
	std::string next = deck_.next(files_, last_, cfg_.shuffle || saver_, rng());
	last_ = next;
	load(next);
	next_at_ = files_.size() > 1 ? now + step_ms() : -1;
}

void Wallpaper::load (const std::string &path) {
	int gen = generation_, strength = frost_;
	loading_ = true;
	run_soon([this, gen, path, strength] {
		std::string data, why;
		std::shared_ptr<Pixels> fitted, small, frost;
		BrightnessMap map;
		bool opaque = true;
		Problem bad;
		long bytes = file_size(path);
		if (bytes > LARGE_FILE) { why = "too large a file"; bad = {Problem::file, bytes, LARGE_FILE}; }
		else if (read_file(path, data, LARGE_FILE)) {
			int w, h;
			image_size(data, w, h);
			auto px = decode_memory(data, 1920, 1080, &why);
			if (px) fitted = cover(*px, 1920, 1080);
			else if ((long)w * h > most_pixels(data)) bad = {Problem::pixels, (long)w * h, most_pixels(data)};
			else bad.kind = Problem::format;
		} else why = "cannot read";
		if (fitted) {
			for (size_t i = 3; opaque && i < fitted->rgba.size(); i += 4) opaque = fitted->rgba[i] == 255;
			small = resize(*fitted, 960, 540);
			map = map_from_pixels(resize(*small, 64, 36)->rgba.data());
			if (strength != NO_GLASS) frost = frost_of(*small, strength);
		}
		post_main([this, gen, path, strength, fitted, small, frost, map, opaque, why, bad] {
			if (gen != generation_) return;
			loading_ = false;
			if (!fitted) {
				logf("wallpaper %s: %s", path.c_str(), why.c_str());
				if (on_failed) on_failed(path, bad);
				return;
			}
			logf("wallpaper: %s", path.c_str());
			shown_ = path;
			prev_ = cur_;
			cur_.tex = make_texture(*fitted);
			cur_.opaque = opaque;
			cur_.small = small;
			cur_.glass = {frost ? make_texture(*frost) : nullptr, map};
			glass_frost_ = strength;
			cur_.shown_at = now_ms();
			// the frost was changed while the picture was being read
			if (strength != frost_) remake_glass();
		});
	});
}

bool Wallpaper::update (double now) {
	if (next_at_ > 0 && now >= next_at_ && paused_at_ < 0 && !loading_) advance(now);
	// the picture before is let go when its change is really over (10 MB of video memory with its glass); here and not as it is drawn,
	// as nothing may be drawn for a minute after the change
	if (now - cur_.shown_at < FADE_MS) return true;
	prev_ = Layer();
	return false;
}

// the screen saver changes the picture of a slideshow every 30 s
const double SAVER_STEP_MS = 30000;

double Wallpaper::step_ms () const { return saver_ ? SAVER_STEP_MS : cfg_.intervalSec * 1000.0; }

void Wallpaper::set_saver (bool on, double now) {
	if (on == saver_) return;
	saver_ = on;
	if (files_.size() > 1) next_at_ = now + step_ms();
}

double Wallpaper::next_event (double now) const {
	if (next_at_ < 0 || paused_at_ >= 0) return -1;
	return std::max(0.0, next_at_ - now);
}

void Wallpaper::set_paused (bool paused, double now) {
	if (paused) { if (paused_at_ < 0) paused_at_ = now; return; }
	if (paused_at_ < 0) return;
	// back in front: the next picture not sooner than the grace time, nor sooner than its own time
	if (next_at_ > 0) next_at_ = std::max(now + RETURN_GRACE_MS, next_at_);
	paused_at_ = -1;
}

float Wallpaper::fade (double now) const {
	return settled_ ? 1 : change(now);
}

float Wallpaper::change (double now) const {
	double f = std::min(1.0, (now - cur_.shown_at) / FADE_MS);
	return (float)ease(Ease::ease_in_out, f);
}

void Wallpaper::draw (double now, float shade, float smooth) {
	const Theme &t = theme_named(theme_);
	Rect screen{0, 0, 1920, 1080};
	double f = settled_ ? 1.0 : std::min(1.0, (now - cur_.shown_at) / FADE_MS);
	// the theme's gradient (155deg, start 0%, mid 55%, end 100%) is underneath, where a picture does not cover it whole
	const bool covered = cur_.tex && (f >= 1 ? cur_.opaque : prev_.tex && prev_.opaque);
	GradientStop stops[] = {{t.wallpaperStart, 0}, {t.wallpaperMid, 0.55f}, {t.wallpaperEnd, 1}};
	if (!covered) gfx::gradient(screen, 155, stops, 3);
	float fade = (float)ease(Ease::ease_in_out, f);
	// the old picture stays whole under the new one as it comes (both fading let the theme's background show through half-way,
	// a dip in the light, seen behind Settings); it fades only into the gradient
	auto picture = [&] (const Layer &l, float opacity) {
		const float zoomed = l.opaque ? smooth : 0;
		if (zoomed < 1) gfx::image(*l.tex, screen, opacity);
		if (zoomed > 0) gfx::smooth_image(*l.tex, screen, opacity * zoomed);
	};
	if (prev_.tex && f < 1) picture(prev_, cur_.tex ? 1 : 1 - fade);
	if (cur_.tex) picture(cur_, fade);
	// Settings → Wallpaper → Dim the picture
	if (dim() > 0) gfx::rect(screen, 0, {0, 0, 0, dim()});
	// .wallpaper__scrim
	GradientStop scrim[] = {{{0, 0, 0, 0.22f}, 0}, {{0, 0, 0, 0.08f}, 0.35f}, {{0, 0, 0, 0}, 0.55f}, {{0, 0, 0, 0.5f}, 1}};
	if (shade > 0) gfx::gradient(screen, 180, scrim, 4, shade);
}
