// Pictures (src/gfx/image.cpp): how large one may be, and the turn a camera noted in it. Real JPEGs, made here.
#include "gfx/image.h"

#include <turbojpeg.h>

#include <array>
#include <cstdio>
#include <string>

namespace {
int failed;
void check (bool ok, const std::string &what) { if (!ok) { failed++; printf("FAIL %s\n", what.c_str()); } }

/** 64 x 32: red, green over blue, white. */
std::string jpeg (bool progressive) {
	const unsigned char COLOURS[4][3] = {{255, 0, 0}, {0, 255, 0}, {0, 0, 255}, {255, 255, 255}};
	std::string rgb;
	for (int y = 0; y < 32; y++) for (int x = 0; x < 64; x++) rgb.append((const char *)COLOURS[(y / 16) * 2 + x / 32], 3);
	tjhandle tj = tjInitCompress();
	unsigned char *out = nullptr;
	unsigned long size = 0;
	tjCompress2(tj, (const unsigned char *)rgb.data(), 64, 0, 32, TJPF_RGB, &out, &size, TJSAMP_444, 95, progressive ? TJFLAG_PROGRESSIVE : 0);
	std::string data((const char *)out, size);
	tjFree(out);
	tjDestroy(tj);
	return data;
}
std::string noted (const std::string &data, int turn, bool little) {
	std::string t = little ? std::string("II*\0\x08\0\0\0\x01\0\x12\x01\x03\0\x01\0\0\0", 18) + (char)turn + std::string("\0\0\0\0\0\0\0", 7)
		: std::string("MM\0*\0\0\0\x08\0\x01\x01\x12\0\x03\0\0\0\x01\0", 19) + (char)turn + std::string("\0\0\0\0\0\0", 6);
	std::string body = std::string("Exif\0\0", 6) + t;
	size_t n = body.size() + 2;
	return data.substr(0, 2) + "\xff\xe1" + (char)(n >> 8) + (char)(n & 255) + body + data.substr(2);
}
/** The colours of the four quarters: left to right, top to bottom. */
std::string seen (const std::string &data, int w = 0, int h = 0) {
	auto p = decode_memory(data, w, h);
	if (!p) return "none";
	std::string s = std::to_string(p->w) + "x" + std::to_string(p->h) + " ";
	for (int q = 0; q < 4; q++) {
		const unsigned char *c = &p->rgba[((size_t)(p->h * (q / 2 * 2 + 1) / 4) * p->w + p->w * (q % 2 * 2 + 1) / 4) * 4];
		s += c[0] > 128 && c[1] > 128 ? 'W' : c[0] > 128 ? 'R' : c[1] > 128 ? 'G' : 'B';
	}
	return s;
}
}  // namespace

int main () {
	const std::string plain = jpeg(false), slow = jpeg(true);
	const std::array<const char *, 9> WANT = {"", "64x32 RGBW", "64x32 GRWB", "64x32 WBGR", "64x32 BWRG", "32x64 RBGW", "32x64 BRWG", "32x64 WGBR", "32x64 GWRB"};
	for (int turn = 1; turn <= 8; turn++)
		for (bool little : {true, false}) {
			std::string got = seen(noted(plain, turn, little));
			check(got == WANT[turn], "turn " + std::to_string(turn) + ": " + got + ", wanted " + WANT[turn]);
		}
	check(seen(plain) == WANT[1] && jpeg_turn(plain) == 1, "no note: as it is");
	check(seen(noted(plain, 9, true)) == WANT[1] && seen(noted(plain, 0, true)) == WANT[1], "a note that means nothing");
	for (size_t n = 0; n < 60; n++) jpeg_turn(noted(plain, 6, true).substr(0, n));      // cut off anywhere: no reading past the end
	check(seen(noted(plain, 6, true), 8, 16) == "8x16 BRWG", "read small, and turned: " + seen(noted(plain, 6, true), 8, 16));
	check(most_pixels(plain) == LARGE_JPEG && most_pixels(noted(plain, 6, true)) == LARGE_JPEG, "an ordinary JPEG may be large");
	check(most_pixels(slow) == LARGE_OTHER && most_pixels("\x89PNG....") == LARGE_OTHER, "a progressive one and a PNG less so");
	// 6000 x 5000 in the header: too many for a progressive one only
	auto wide = [] (std::string d, char sof) {
		size_t i = d.find(std::string("\xff") + sof);
		d[i + 5] = (char)(5000 >> 8); d[i + 6] = (char)(5000 & 255); d[i + 7] = (char)(6000 >> 8); d[i + 8] = (char)(6000 & 255);
		return d;
	};
	std::string why;
	check(!decode_memory(wide(slow, '\xc2'), 1920, 1080, &why) && why == "too large", "30 MP, progressive: refused (" + why + ")");
	why.clear();
	decode_memory(wide(plain, '\xc0'), 1920, 1080, &why);
	check(why != "too large", "30 MP, ordinary: read");
	if (!failed) printf("test-image: ok\n");
	return failed ? 1 : 0;
}
