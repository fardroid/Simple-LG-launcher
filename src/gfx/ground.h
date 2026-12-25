// The colour an icon stands on: the commonest one of its outer fifth. The card a tile grows into is filled with it, so that the
// icon has no edge on it.
#pragma once

#include "gfx/image.h"

#include <algorithm>
#include <array>
#include <vector>

/** False when most of that part is see-through (the tile's own colour shows there). */
inline bool ground_of (const Pixels &p, std::array<float, 3> &out) {
	struct Bin { long n = 0, r = 0, g = 0, b = 0; };
	std::vector<Bin> bins(4096);
	long seen = 0, solid = 0;
	int mx = std::max(1, p.w / 5), my = std::max(1, p.h / 5);
	for (int y = 0; y < p.h; y++)
		for (int x = 0; x < p.w; x++) {
			if (x >= mx && x < p.w - mx && y >= my && y < p.h - my) continue;
			const unsigned char *c = &p.rgba[((size_t)y * p.w + x) * 4];
			seen++;
			if (c[3] < 200) continue;
			solid++;
			Bin &b = bins[(c[0] >> 4) << 8 | (c[1] >> 4) << 4 | c[2] >> 4];
			b.n++; b.r += c[0]; b.g += c[1]; b.b += c[2];
		}
	if (!seen || solid * 2 < seen) return false;
	const Bin &top = *std::max_element(bins.begin(), bins.end(), [] (const Bin &a, const Bin &b) { return a.n < b.n; });
	out = {top.r / 255.f / top.n, top.g / 255.f / top.n, top.b / 255.f / top.n};
	return true;
}
