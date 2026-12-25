#include "gfx/mono.h"

#include <algorithm>
#include <array>
#include <cmath>
#include <cstdint>
#include <vector>

namespace {

float luminance (const unsigned char *c) { return (0.2126f * c[0] + 0.7152f * c[1] + 0.0722f * c[2]) / 255; }
float step (float a, float b, float x) { float t = std::clamp((x - a) / (b - a), 0.f, 1.f); return t * t * (3 - 2 * t); }

/** The value that parts a histogram in two best (Otsu), 0-1; `apart`: how far the means of the two are. */
float parting (const std::vector<long> &bins, float &apart) {
	int n = (int)bins.size();
	double total = 0, sum = 0;
	for (int i = 0; i < n; i++) { total += bins[i]; sum += (double)i * bins[i]; }
	double low = 0, low_sum = 0, best = -1;
	int first = 0, last = 0;
	apart = 0;
	for (int i = 0; i < n - 1; i++) {
		low += bins[i];
		low_sum += (double)i * bins[i];
		if (low <= 0 || low >= total) continue;
		double d = (sum - low_sum) / (total - low) - low_sum / low, v = low * (total - low) * d * d;
		if (v > best * 1.000001) { best = v; first = i; apart = (float)(d / n); }
		if (v >= best * 0.999999) last = i;                    // an empty stretch between the two: its middle
	}
	return ((first + last) / 2.f + 1) / n;
}

}  // namespace

std::shared_ptr<Pixels> logo_shape (const Pixels &icon) {
	const int w = icon.w, h = icon.h, n = w * h;
	if (w < 24 || h < 24) return nullptr;
	auto at = [&] (int p) { return &icon.rgba[(size_t)p * 4]; };

	// the background: the commonest colour along the edges, when they are not see-through (rounded corners may be)
	std::array<std::vector<int>, 3> edge;
	long ring = 0, clear = 0;
	for (int y = 0; y < h; y++)
		for (int x = 0; x < w; x++) {
			if (x >= 3 && x < w - 3 && y >= 3 && y < h - 3) { x = w - 4; continue; }
			const unsigned char *c = at(y * w + x);
			ring++;
			if (c[3] < 128) clear++;
			else for (int k = 0; k < 3; k++) edge[k].push_back(c[k]);
		}
	bool ground = clear * 2 < ring;
	float bg[3] = {0, 0, 0};
	if (ground)
		for (int k = 0; k < 3; k++) {
			std::nth_element(edge[k].begin(), edge[k].begin() + edge[k].size() / 2, edge[k].end());
			bg[k] = (float)edge[k][edge[k].size() / 2];
		}

	// how far each pixel is from it
	std::vector<float> far(n), light(n), alpha(n);
	std::vector<long> bins(64);
	float most = 0;
	for (int p = 0; p < n; p++) {
		const unsigned char *c = at(p);
		float a = c[3] / 255.f, d = a;
		if (ground) {
			float r = c[0] - bg[0], g = c[1] - bg[1], b = c[2] - bg[2];
			d = a < 0.5f ? 0 : std::sqrt((r * r + g * g + b * b) / 3) / 255;
		}
		far[p] = d;
		light[p] = luminance(c);
		if (d > 0.06f) bins[std::min(63, (int)(d * 64))]++;
	}
	long seen = 0, all = 0;
	for (long b : bins) all += b;
	for (int i = 63; i >= 0 && most == 0; i--) if ((seen += bins[i]) * 20 >= all && all > 0) most = (i + 1) / 64.f;      // but for the odd brighter pixel
	if (most < 0.12f) return nullptr;

	// The parts that stand out at all, each cut half-way up its own height, so that a logo's paler colour is as good as its brightest.
	// A part whose outer edge is soft is a glow or a shade with the logo in it: it is cut where the two part.
	std::vector<int> part(n, -1), stack, member;
	auto spread = [&] (int from, auto in) {
		member.clear();
		stack.assign(1, from);
		part[from] = from;
		while (!stack.empty()) {
			int p = stack.back(), x = p % w, y = p / w;
			stack.pop_back();
			member.push_back(p);
			for (int q : {x > 0 ? p - 1 : -1, x < w - 1 ? p + 1 : -1, y > 0 ? p - w : -1, y < h - 1 ? p + w : -1})
				if (q >= 0 && part[q] < 0 && in(q)) { part[q] = from; stack.push_back(q); }
		}
	};
	const float base = std::max(0.08f, most * 0.2f);
	for (int s = 0; s < n; s++) {
		if (part[s] >= 0 || far[s] < base) continue;
		spread(s, [&] (int q) { return far[q] >= base; });
		std::vector<float> heights;
		std::vector<long> own(64);
		long rim = 0, sharp = 0;
		for (int p : member) { heights.push_back(far[p]); own[std::min(63, (int)(far[p] * 64))]++; }
		std::nth_element(heights.begin(), heights.begin() + heights.size() / 2, heights.end());
		float height = heights[heights.size() / 2];
		for (int p : member) {
			int x = p % w, y = p / w;
			bool on_rim = false;
			float up = 0;
			for (auto &d : {std::pair<int, int>{1, 0}, {-1, 0}, {0, 1}, {0, -1}}) {
				int ox = x + d.first, oy = y + d.second, ix = x - 2 * d.first, iy = y - 2 * d.second;
				if (ox < 0 || oy < 0 || ox >= w || oy >= h || far[oy * w + ox] >= base) continue;
				on_rim = true;
				if (ix >= 0 && iy >= 0 && ix < w && iy < h) up = std::max(up, far[iy * w + ix] - far[oy * w + ox]);
			}
			rim += on_rim;
			sharp += on_rim && up > height * 0.45f;
		}
		float level = height * 0.5f;
		bool soft = sharp * 2 < rim;
		if (soft) {
			float apart, cut = parting(own, apart);
			if (apart > 0.12f) { level = cut; height = std::max(height, cut * 1.3f); }
		}
		// a sharp edge keeps the icon's own smoothing: half as far from the background is half covered
		for (int p : member) alpha[p] = soft ? step(level - height * 0.18f, level + height * 0.18f, far[p]) : std::clamp((far[p] / height - 0.1f) / 0.8f, 0.f, 1.f);
	}

	// each part of the logo by itself: what in it is much lighter or darker than the rest is a hole (a triangle in a button), but not
	// where it only shades from one to the other; and specks go
	std::fill(part.begin(), part.end(), -1);
	long covered = 0;
	std::vector<std::vector<int>> small;          // parts lower than a fourteenth of the icon: many are a line of small print under a logo
	for (int s = 0; s < n; s++) {
		if (part[s] >= 0 || alpha[s] < 0.5f) continue;
		spread(s, [&] (int q) { return alpha[q] >= 0.5f; });
		if ((long)member.size() * 2500 < n) { for (int p : member) alpha[p] = 0; continue; }
		int low = h, high = 0;
		for (int p : member) { low = std::min(low, p / w); high = std::max(high, p / w); }
		if ((high - low + 1) * 14 < h) small.push_back(member);
		std::vector<long> l(64);
		for (int p : member) l[std::min(63, (int)(light[p] * 64))]++;
		float gap, half = parting(l, gap);
		long under = 0, between = 0;
		for (int p : member) { under += light[p] < half; between += std::fabs(light[p] - half) < gap * 0.28f; }
		long total = (long)member.size(), few = std::min(under, total - under);
		if (gap > 0.28f && few * 40 > total && between * 5 < total) {
			bool dark_body = under * 2 > total;
			for (int p : member) { float k = std::clamp((light[p] - half) / (gap * 0.8f) + 0.5f, 0.f, 1.f); alpha[p] *= dark_body ? 1 - k : k; }
			covered += total - few;
		} else covered += total;
	}
	if (small.size() >= 6) for (auto &one : small) for (int p : one) alpha[p] = 0;
	// next to nothing, or nearly all of the icon: a picture, not a logo
	if (covered * 100 < n || covered * 100 > n * 72L) return nullptr;

	// what is left of a part that went, or of a glow, away from any edge
	std::vector<char> near(n, 0);
	for (int p = 0; p < n; p++) {
		if (alpha[p] < 0.5f) continue;
		int x = p % w, y = p / w;
		for (int j = std::max(0, y - 1); j <= std::min(h - 1, y + 1); j++) for (int i = std::max(0, x - 1); i <= std::min(w - 1, x + 1); i++) near[j * w + i] = 1;
	}
	for (int p = 0; p < n; p++) if (!near[p]) alpha[p] = 0;

	int x0 = w, y0 = h, x1 = -1, y1 = -1;
	for (int p = 0; p < n; p++) if (alpha[p] > 0.3f) { int x = p % w, y = p / w; x0 = std::min(x0, x); x1 = std::max(x1, x); y0 = std::min(y0, y); y1 = std::max(y1, y); }
	if (x1 < x0) return nullptr;
	x0 = std::max(0, x0 - 1); y0 = std::max(0, y0 - 1); x1 = std::min(w - 1, x1 + 1); y1 = std::min(h - 1, y1 + 1);
	auto out = std::make_shared<Pixels>();
	out->w = x1 - x0 + 1;
	out->h = y1 - y0 + 1;
	out->rgba.assign((size_t)out->w * out->h * 4, 255);
	for (int y = 0; y < out->h; y++)
		for (int x = 0; x < out->w; x++) out->rgba[((size_t)y * out->w + x) * 4 + 3] = (unsigned char)std::lround(alpha[(y + y0) * w + x + x0] * 255);
	return out;
}

void logo_size (int w, int h, float side, float &out_w, float &out_h) {
	// the same area for all, within the tile's margins
	float k = std::min({side * 0.53f / std::sqrt((float)w * h), side * 0.76f / w, side * 0.6f / h});
	out_w = w * k;
	out_h = h * k;
}

std::string shape_png (const Pixels &p) {
	std::string raw;
	for (int y = 0; y < p.h; y++) {
		raw += '\0';
		for (int x = 0; x < p.w; x++) { raw += (char)255; raw += (char)p.rgba[((size_t)y * p.w + x) * 4 + 3]; }
	}
	auto be = [] (uint32_t v) { return std::string{(char)(v >> 24), (char)(v >> 16), (char)(v >> 8), (char)v}; };
	auto chunk = [&] (const std::string &type, const std::string &data) {
		uint32_t c = 0xFFFFFFFF;
		for (unsigned char b : type + data) { c ^= b; for (int k = 0; k < 8; k++) c = c & 1 ? c >> 1 ^ 0xEDB88320 : c >> 1; }
		return be((uint32_t)data.size()) + type + data + be(~c);
	};
	std::string z = "\x78\x01";
	for (size_t i = 0; i < raw.size() || i == 0; i += 65535) {
		size_t len = std::min<size_t>(65535, raw.size() - i);
		z += (char)(i + len >= raw.size());
		z += {(char)len, (char)(len >> 8), (char)~len, (char)(~len >> 8)};
		z += raw.substr(i, len);
	}
	uint32_t a = 1, b = 0;
	for (unsigned char c : raw) { a = (a + c) % 65521; b = (b + a) % 65521; }
	z += be(b << 16 | a);
	return std::string("\x89PNG\r\n\x1A\n", 8) + chunk("IHDR", be(p.w) + be(p.h) + std::string("\x08\x04\0\0\0", 5)) + chunk("IDAT", z) + chunk("IEND", "");
}
