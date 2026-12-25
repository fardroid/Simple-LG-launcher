#include "ui/notices.h"

#include "data/apps.h"
#include "gfx/text.h"
#include "sys/fs.h"
#include "ui/card.h"
#include "ui/icons.h"
#include "ui/theme.h"
#include "ui/wallpaper.h"

#include <algorithm>
#include <cmath>

namespace {
const double IN_MS = 350, OUT_MS = 350, MOVE_MS = 350;
const double SWAP_MS = 220;                       // one that goes for another is quicker: the other waits for it
const float TOP = 26, GAP = 14;                   // the first one's top, and the space between two
const size_t MAX_SHOWN = 3;                       // more wait for a place
const float PAD = 34, PAD_V = 24, ICON = 60, ICON_GAP = 24, MIN_H = 100;
// the text takes the room the ring of the time left had (46 px and a gap of 24 on each side): the widest banner stays as wide
const float MAX_TEXT = 1100 + 2 * 24 + 46;
const float TITLE_LINE = 34, TEXT_LINE = 27, LINES_GAP = 6;
const TextStyle TITLE{Face::ui, 28, 500, 0}, TEXT{Face::ui, 20, 400, 0};

double hold_of (NoticeKind k) {
	switch (k) {
		case NoticeKind::update: case NoticeKind::restart: return 8000;
		case NoticeKind::error: return 7000;
		default: return 5000;
	}
}

}  // namespace

Color notice_color (NoticeKind k) {
	switch (k) {
		case NoticeKind::done: case NoticeKind::update: return Color::hex("#30D158", 0.85f);
		case NoticeKind::error: case NoticeKind::restart: return Color::hex("#FF453A", 0.9f);
		default: return Color::hex("#0A84FF", 0.9f);
	}
}

const char *notice_glyph (NoticeKind k) {
	switch (k) {
		case NoticeKind::done: return "check-bold";
		case NoticeKind::error: return "note-alert";
		case NoticeKind::download: case NoticeKind::update: return "download";
		case NoticeKind::restart: return "restart";
		default: return "note-info";
	}
}

void round_icon (Rect r, Color c, const char *glyph) {
	gfx::rect(r, r.w / 2, c);
	float g = std::round(r.w * 0.56f);
	if (TexturePtr t = icons::get(join_path(package_dir(), std::string("glyphs/") + glyph + ".png"), 40))
		gfx::image(*t, {std::round(r.x + (r.w - g) / 2), std::round(r.y + (r.h - g) / 2), g, g});
}

Notices::Item::Item () : out(OUT_MS) {}

double Notices::gone_at (const Item &it) const { return it.at + IN_MS + it.hold + it.out; }

void Notices::measure (Item &it) const {
	it.title_lines = text::wrap(it.title, TITLE, (int)MAX_TEXT, 2);
	it.text_lines = it.text.empty() ? std::vector<std::string>() : text::wrap(it.text, TEXT, (int)MAX_TEXT, 2);
	float widest = 0;
	for (auto &l : it.title_lines) widest = std::max(widest, (float)text::line(l, TITLE).w);
	for (auto &l : it.text_lines) widest = std::max(widest, (float)text::line(l, TEXT).w);
	it.w = 2 * std::ceil((PAD + ICON + ICON_GAP + widest + PAD) / 2);
	float block = it.title_lines.size() * TITLE_LINE + (it.text_lines.empty() ? 0 : LINES_GAP + it.text_lines.size() * TEXT_LINE);
	it.h = std::max(MIN_H, std::round(block + 2 * PAD_V));
}

void Notices::show (NoticeKind kind, const std::string &title, const std::string &text, double now) {
	// the same one again: it stays longer (shown fully, its time starting again)
	for (auto &it : items_)
		if (!it.replaced && it.title == title && it.text == text) { it.at = std::max(it.at, now - IN_MS); return; }
	for (auto &it : waiting_)
		if (it.title == title && it.text == text) return;
	Item it;
	it.kind = kind;
	it.title = title;
	it.text = text;
	it.hold = hold_of(kind);
	measure(it);
	waiting_.push_back(it);
	settle(now);
}

void Notices::show_instead (NoticeKind kind, const std::string &title, const std::string &text, const std::string &instead, double now) {
	for (size_t i = 0; i < items_.size(); i++) {
		Item &old = items_[i];
		if (old.replaced || old.title != title || old.text != instead) continue;
		Item it;
		it.kind = kind;
		it.title = title;
		it.text = text;
		it.hold = hold_of(kind);
		measure(it);
		// it goes now, or as soon as it is in; the new one after it, from where it stood
		if (now < old.at + IN_MS + old.hold) {
			old.hold = std::max(0.0, now - old.at - IN_MS);
			old.out = SWAP_MS;
		}
		old.replaced = true;
		it.at = gone_at(old);
		it.y = old.y;
		items_.insert(items_.begin() + i + 1, it);
		settle(now);
		return;
	}
	for (auto &it : waiting_)
		if (it.title == title && it.text == instead) {
			it.kind = kind;
			it.text = text;
			it.hold = hold_of(kind);
			measure(it);
			return;
		}
	show(kind, title, text, now);
}

bool Notices::animating (double now) const {
	// coming in, going (or gone and not yet taken away) or moving; a banner that only stands needs no frames
	for (auto &it : items_) {
		double t = now - it.at;
		if (t < IN_MS || t > IN_MS + it.hold || it.y.moving(now)) return true;
	}
	return false;
}

double Notices::next_event (double now) const {
	double next = -1;
	for (auto &it : items_) {
		double t = it.at + IN_MS + it.hold - now;
		if (t > 0 && (next < 0 || t < next)) next = t;
	}
	return next;
}

void Notices::settle (double now) {
	items_.erase(std::remove_if(items_.begin(), items_.end(), [&] (const Item &it) { return now >= gone_at(it); }), items_.end());
	size_t shown = std::count_if(items_.begin(), items_.end(), [] (const Item &it) { return !it.replaced; });
	while (shown < MAX_SHOWN && !waiting_.empty()) {
		Item it = waiting_.front();
		waiting_.pop_front();
		it.at = now;
		it.y.jump(TOP);
		items_.insert(items_.begin(), it);
		shown++;
	}
	float y = TOP;
	for (auto &it : items_) {
		if (it.replaced) continue;            // its place is the next one's
		if (it.y.to != y) it.y.set(y, now, MOVE_MS, Ease::ease_in_out);
		y += it.h + GAP;
	}
}

Rect Notices::place (const Item &it, double now, float &k) const {
	double t = now - it.at;
	k = t < IN_MS ? (float)ease(Ease::ease_out, t / IN_MS)
		: t > IN_MS + it.hold ? 1 - (float)ease(Ease::ease_in_out, std::min(1.0, (t - IN_MS - it.hold) / it.out)) : 1;
	return {(1920 - it.w) / 2, std::round((float)it.y.at(now) - 24 * (1 - k)), it.w, it.h};
}

void Notices::draw (double now, const Wallpaper *wp, const UserConfig &cfg, const PlateLook &look, const PlateLook &old_look, bool keep_under) {
	settle(now);
	if (items_.empty()) { if (!keep_under) gfx::release_under(); return; }
	const Theme &th = theme_named(cfg.theme);
	// What is under them, made into glass before any of them is drawn (so one is not in the glass of another): the area of all.
	std::vector<Rect> rects;
	float x0 = 1e9f, y0 = 1e9f, x1 = -1e9f, y1 = -1e9f;
	for (auto &it : items_) {
		float k;
		Rect r = place(it, now, k);
		if (k <= 0) continue;
		rects.push_back(r);
		x0 = std::min(x0, r.x); y0 = std::min(y0, r.y); x1 = std::max(x1, r.x + r.w); y1 = std::max(y1, r.y + r.h);
	}
	TexturePtr under = x1 > x0 ? gfx::frost_under({x0, y0, x1 - x0, y1 - y0}, cfg.glass ? frost_blur(cfg.frost) : 0) : nullptr;
	// how bright it is under each, worked out on the GPU for their colour in this same frame
	if (under) gfx::measure_under(rects);
	// the oldest first, so that a new one coming in at the top is over the ones moving down from under it
	int band = (int)rects.size();
	for (auto i = items_.rbegin(); i != items_.rend(); ++i) {
		const Item &it = *i;
		float k;
		Rect r = place(it, now, k);
		if (k <= 0) continue;
		band--;
		gfx::set_alpha(k);
		gfx::shadow(r, CARD_RADIUS, 30, 80, {0, 0, 0, 0.5f});
		// under the glass, so that what is under the banner never shows through (with Glass off the plate's colour alone is not
		// opaque)
		gfx::rect(r, CARD_RADIUS, th.bg);
		if (under) draw_plate_over(r, under, cfg, band);
		else if (wp) { UserConfig pc = cfg; pc.plates = plate_mode_for_popups(cfg.plates); draw_plate(r, *wp, pc, look, old_look, 0, wp->change(now)); }
		round_icon({r.x + PAD, std::round(r.y + (it.h - ICON) / 2), ICON, ICON}, notice_color(it.kind), notice_glyph(it.kind));
		float tx = r.x + PAD + ICON + ICON_GAP;
		float block = it.title_lines.size() * TITLE_LINE + (it.text_lines.empty() ? 0 : LINES_GAP + it.text_lines.size() * TEXT_LINE);
		float ly = std::round(r.y + (it.h - block) / 2);
		for (auto &l : it.title_lines) {
			const TextLine &tl = text::line(l, TITLE);
			text::draw(l, TITLE, tx, std::round(ly + (TITLE_LINE - tl.h) / 2), {1, 1, 1, 0.96f});
			ly += TITLE_LINE;
		}
		if (!it.text_lines.empty()) ly += LINES_GAP;
		for (auto &l : it.text_lines) {
			const TextLine &bl = text::line(l, TEXT);
			text::draw(l, TEXT, tx, std::round(ly + (TEXT_LINE - bl.h) / 2), {1, 1, 1, 0.66f});
			ly += TEXT_LINE;
		}
		gfx::set_alpha(1);
	}
}
