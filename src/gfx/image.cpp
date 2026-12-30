#include "gfx/image.h"

#include "sys/fs.h"

#include <png.h>
#include <turbojpeg.h>

#include <algorithm>
#include <cmath>
#include <cstring>

static bool is_png (const std::string &d) { return d.size() > 8 && memcmp(d.data(), "\x89PNG", 4) == 0; }
static bool is_jpeg (const std::string &d) { return d.size() > 3 && (unsigned char)d[0] == 0xFF && (unsigned char)d[1] == 0xD8; }

namespace {
unsigned be16 (const std::string &d, size_t i) { return ((unsigned char)d[i] << 8) | (unsigned char)d[i + 1]; }

/** Goes through a JPEG's segments up to its pixels: each(marker, where its content starts, its length); false from it ends. */
template <class F> void segments (const std::string &d, F each) {
	size_t i = 2;
	while (i + 4 <= d.size()) {
		if ((unsigned char)d[i] != 0xFF) return;
		int marker = (unsigned char)d[i + 1];
		if (marker == 0xFF) { i++; continue; }               // padding
		if (marker == 0xD9 || marker == 0xDA) return;
		if (marker == 0x01 || (marker >= 0xD0 && marker <= 0xD8)) { i += 2; continue; }
		size_t length = be16(d, i + 2);
		if (length < 2 || i + 2 + length > d.size()) return;
		if (!each(marker, i + 4, length - 2)) return;
		i += 2 + length;
	}
}
}  // namespace

long most_pixels (const std::string &data) {
	if (!is_jpeg(data)) return LARGE_OTHER;
	bool plain = false;
	segments(data, [&] (int marker, size_t, size_t) {
		if (marker < 0xC0 || marker > 0xCF || marker == 0xC4 || marker == 0xC8 || marker == 0xCC) return true;
		plain = marker <= 0xC1;                              // SOF0 and SOF1: not progressive
		return false;
	});
	return plain ? LARGE_JPEG : LARGE_OTHER;
}

int jpeg_turn (const std::string &d) {
	int turn = 1;
	if (!is_jpeg(d)) return turn;
	segments(d, [&] (int marker, size_t at, size_t length) {
		if (marker != 0xE1 || length < 14 || d.compare(at, 6, std::string("Exif\0\0", 6)) != 0) return true;
		const size_t t = at + 6, end = at + length;
		const bool little = d.compare(t, 2, "II") == 0;
		auto two = [&] (size_t i) { return little ? (unsigned)(unsigned char)d[i] | ((unsigned)(unsigned char)d[i + 1] << 8) : be16(d, i); };
		auto four = [&] (size_t i) { return little ? two(i) | (two(i + 2) << 16) : (two(i) << 16) | two(i + 2); };
		size_t list = four(t + 4);
		if (list > length || t + list + 2 > end) return false;
		list += t;
		unsigned count = two(list);
		for (size_t i = list + 2; count-- && i + 12 <= end; i += 12)
			if (two(i) == 0x0112) {
				unsigned v = two(i + 8);
				if (v >= 1 && v <= 8) turn = (int)v;
				break;
			}
		return false;
	});
	return turn;
}

std::shared_ptr<Pixels> turned (std::shared_ptr<Pixels> p, int turn) {
	if (!p || turn < 2 || turn > 8) return p;
	const int w = p->w, h = p->h;
	const bool across = turn >= 5;                           // width and height change places
	auto out = std::make_shared<Pixels>();
	out->w = across ? h : w;
	out->h = across ? w : h;
	out->rgba.resize(p->rgba.size());
	for (int y = 0; y < out->h; y++)
		for (int x = 0; x < out->w; x++) {
			int sx = across ? y : x, sy = across ? x : y;
			if (turn == 2 || turn == 3 || turn == 7 || turn == 8) sx = w - 1 - sx;
			if (turn == 3 || turn == 4 || turn == 6 || turn == 7) sy = h - 1 - sy;
			memcpy(&out->rgba[((size_t)y * out->w + x) * 4], &p->rgba[((size_t)sy * w + sx) * 4], 4);
		}
	return out;
}

void image_size (const std::string &d, int &w, int &h) {
	w = h = 0;
	if (is_png(d) && d.size() >= 24) {
		auto be = [&] (size_t i) { return ((unsigned char)d[i] << 24) | ((unsigned char)d[i + 1] << 16) | ((unsigned char)d[i + 2] << 8) | (unsigned char)d[i + 3]; };
		w = (int)be(16);
		h = (int)be(20);
	} else if (is_jpeg(d)) {
		tjhandle tj = tjInitDecompress();
		int sub, cs;
		if (tjDecompressHeader3(tj, (const unsigned char *)d.data(), (unsigned long)d.size(), &w, &h, &sub, &cs) != 0) w = h = 0;
		tjDestroy(tj);
	}
}

static std::shared_ptr<Pixels> decode_jpeg (const std::string &d, int max_w, int max_h, std::string *why) {
	tjhandle tj = tjInitDecompress();
	int w, h, sub, cs;
	if (tjDecompressHeader3(tj, (const unsigned char *)d.data(), (unsigned long)d.size(), &w, &h, &sub, &cs) != 0) {
		if (why) *why = tjGetErrorStr2(tj);
		tjDestroy(tj);
		return nullptr;
	}
	const int turn = jpeg_turn(d);
	if (turn >= 5) std::swap(max_w, max_h);                  // it is turned afterwards
	int count = 0;
	tjscalingfactor *factors = tjGetScalingFactors(&count);
	int sw = w, sh = h;
	if (max_w > 0 && max_h > 0) {
		// the smallest scale that still covers max_w x max_h
		for (int i = 0; i < count; i++) {
			int cw = TJSCALED(w, factors[i]), ch = TJSCALED(h, factors[i]);
			if (factors[i].num > factors[i].denom) continue;
			if (cw >= max_w && ch >= max_h && cw * ch < sw * sh) { sw = cw; sh = ch; }
		}
	}
	auto p = std::make_shared<Pixels>();
	p->w = sw;
	p->h = sh;
	p->rgba.resize((size_t)sw * sh * 4);
	if (tjDecompress2(tj, (const unsigned char *)d.data(), (unsigned long)d.size(), p->rgba.data(), sw, 0, sh, TJPF_RGBA, TJFLAG_FASTDCT) != 0) {
		// a warning (a damaged end, say) still leaves a usable picture
		if (tjGetErrorCode(tj) == TJERR_FATAL) {
			if (why) *why = tjGetErrorStr2(tj);
			tjDestroy(tj);
			return nullptr;
		}
	}
	tjDestroy(tj);
	return turned(p, turn);
}

static std::shared_ptr<Pixels> decode_png (const std::string &d, std::string *why) {
	png_image img;
	memset(&img, 0, sizeof img);
	img.version = PNG_IMAGE_VERSION;
	if (!png_image_begin_read_from_memory(&img, d.data(), d.size())) {
		if (why) *why = img.message;
		return nullptr;
	}
	img.format = PNG_FORMAT_RGBA;
	auto p = std::make_shared<Pixels>();
	p->w = (int)img.width;
	p->h = (int)img.height;
	p->rgba.resize(PNG_IMAGE_SIZE(img));
	if (!png_image_finish_read(&img, nullptr, p->rgba.data(), 0, nullptr)) {
		if (why) *why = img.message;
		png_image_free(&img);
		return nullptr;
	}
	return p;
}

std::shared_ptr<Pixels> decode_memory (const std::string &data, int max_w, int max_h, std::string *why) {
	int w, h;
	image_size(data, w, h);
	if ((long long)w * h > most_pixels(data)) { if (why) *why = "too large"; return nullptr; }
	if (is_jpeg(data)) return decode_jpeg(data, max_w, max_h, why);
	if (is_png(data)) return decode_png(data, why);
	if (why) *why = "not a jpeg or png";
	return nullptr;
}

std::shared_ptr<Pixels> decode_file (const std::string &path, int max_w, int max_h, std::string *why) {
	std::string data;
	if (!read_file(path, data, LARGE_FILE)) {
		if (why) *why = "cannot read";
		return nullptr;
	}
	return decode_memory(data, max_w, max_h, why);
}

std::shared_ptr<Pixels> resize (const Pixels &src, int w, int h) {
	auto out = std::make_shared<Pixels>();
	out->w = w;
	out->h = h;
	out->rgba.resize((size_t)w * h * 4);
	if (src.w <= 0 || src.h <= 0 || w <= 0 || h <= 0) return out;
	const float sx = (float)src.w / w, sy = (float)src.h / h;
	if (sx >= 1 && sy >= 1) {
		// shrinking: the average of the source pixels each target pixel covers
		for (int y = 0; y < h; y++) {
			int y0 = (int)(y * sy), y1 = std::max(y0 + 1, (int)((y + 1) * sy));
			for (int x = 0; x < w; x++) {
				int x0 = (int)(x * sx), x1 = std::max(x0 + 1, (int)((x + 1) * sx));
				unsigned sum[4] = {0, 0, 0, 0}, n = 0;
				for (int yy = y0; yy < y1 && yy < src.h; yy++) {
					const unsigned char *row = &src.rgba[((size_t)yy * src.w + x0) * 4];
					for (int xx = x0; xx < x1 && xx < src.w; xx++, row += 4) {
						sum[0] += row[0]; sum[1] += row[1]; sum[2] += row[2]; sum[3] += row[3];
						n++;
					}
				}
				unsigned char *o = &out->rgba[((size_t)y * w + x) * 4];
				for (int k = 0; k < 4; k++) o[k] = (unsigned char)(n ? sum[k] / n : 0);
			}
		}
		return out;
	}
	for (int y = 0; y < h; y++) {
		float fy = std::max(0.f, (y + 0.5f) * sy - 0.5f);
		int y0 = std::min((int)fy, src.h - 1), y1 = std::min(y0 + 1, src.h - 1);
		float ty = fy - y0;
		for (int x = 0; x < w; x++) {
			float fx = std::max(0.f, (x + 0.5f) * sx - 0.5f);
			int x0 = std::min((int)fx, src.w - 1), x1 = std::min(x0 + 1, src.w - 1);
			float tx = fx - x0;
			const unsigned char *a = &src.rgba[((size_t)y0 * src.w + x0) * 4], *b = &src.rgba[((size_t)y0 * src.w + x1) * 4];
			const unsigned char *c = &src.rgba[((size_t)y1 * src.w + x0) * 4], *d = &src.rgba[((size_t)y1 * src.w + x1) * 4];
			unsigned char *o = &out->rgba[((size_t)y * w + x) * 4];
			for (int k = 0; k < 4; k++) {
				float top = a[k] + (b[k] - a[k]) * tx, bottom = c[k] + (d[k] - c[k]) * tx;
				o[k] = (unsigned char)std::lround(top + (bottom - top) * ty);
			}
		}
	}
	return out;
}

std::shared_ptr<Pixels> cover (const Pixels &src, int w, int h) {
	if (src.w <= 0 || src.h <= 0) return resize(src, w, h);
	double scale = std::max((double)w / src.w, (double)h / src.h);
	int cw = std::min(src.w, (int)std::lround(w / scale)), ch = std::min(src.h, (int)std::lround(h / scale));
	int cx = (src.w - cw) / 2, cy = (src.h - ch) / 2;
	Pixels crop;
	crop.w = cw;
	crop.h = ch;
	crop.rgba.resize((size_t)cw * ch * 4);
	for (int y = 0; y < ch; y++) memcpy(&crop.rgba[(size_t)y * cw * 4], &src.rgba[((size_t)(y + cy) * src.w + cx) * 4], (size_t)cw * 4);
	return resize(crop, w, h);
}

// One box pass along rows (step 4) or columns (step w*4), in place through a line buffer. The radius may be fractional: the
// whole pixels within r, and the two just beyond it weighed by the fraction (a frost of 30-100 % moves in even steps, where a
// whole-pixel radius gave a few jumps).
static void box_pass (Pixels &p, float radius, bool horizontal) {
	if (radius <= 0) return;
	const int r = (int)std::floor(radius);
	const float frac = radius - r;
	const int len = horizontal ? p.w : p.h, lines = horizontal ? p.h : p.w;
	const size_t step = horizontal ? 4 : (size_t)p.w * 4, line_step = horizontal ? (size_t)p.w * 4 : 4;
	std::vector<unsigned char> buf((size_t)len * 4);
	const float span = 2 * r + 1 + 2 * frac;
	for (int l = 0; l < lines; l++) {
		unsigned char *base = &p.rgba[l * line_step];
		for (int i = 0; i < len; i++) memcpy(&buf[(size_t)i * 4], base + i * step, 4);
		int sum[4] = {0, 0, 0, 0};
		auto at = [&] (int i, int k) { return (int)buf[(size_t)std::min(len - 1, std::max(0, i)) * 4 + k]; };
		for (int k = 0; k < 4; k++) for (int i = -r; i <= r; i++) sum[k] += at(i, k);
		for (int i = 0; i < len; i++) {
			unsigned char *o = base + i * step;
			for (int k = 0; k < 4; k++) {
				float v = sum[k] + frac * (at(i - r - 1, k) + at(i + r + 1, k));
				o[k] = (unsigned char)std::min(255.f, v / span + 0.5f);
				sum[k] += at(i + r + 1, k) - at(i - r, k);
			}
		}
	}
}

// The half width of a box (whole pixels plus a share of the next) whose three passes spread a picture by `sigma`: a box of half
// width r = n + f spreads by the variance (2 (1² + … + n²) + 2 f (n + 1)²) / (2n + 1 + 2f), and three passes by three times
// that. Worked out by halving, as that has no closed form. (0.9 × sigma, used before, is near only for large blurs: 0.14 spread
// by 0.8 and, with a floor of 0.5 under it, 0.14 and 0.56 alike by 1.2, so the low Frost steps looked the same; seen on the TV.)
static float box_for (float sigma) {
	auto spread = [] (float r) {
		int n = (int)std::floor(r);
		float f = r - n, sum = 0;
		for (int i = 1; i <= n; i++) sum += 2.f * i * i;
		return 3 * (sum + 2 * f * (n + 1) * (n + 1)) / (2 * n + 1 + 2 * f);
	};
	float lo = 0, hi = sigma + 1, want = sigma * sigma;
	for (int i = 0; i < 30; i++) {
		float mid = (lo + hi) / 2;
		(spread(mid) < want ? lo : hi) = mid;
	}
	return (lo + hi) / 2;
}

void blur (Pixels &p, float radius) {
	// three box passes approach a gaussian of the same spread (the CSS blur radius is its standard deviation)
	float r = box_for(radius);
	if (r <= 0) return;
	for (int i = 0; i < 3; i++) {
		box_pass(p, r, true);
		box_pass(p, r, false);
	}
}

std::string encode_jpeg (const Pixels &p, int quality) {
	if (p.w <= 0 || p.h <= 0) return "";
	tjhandle tj = tjInitCompress();
	if (!tj) return "";
	unsigned char *buf = nullptr;
	unsigned long size = 0;
	std::string out;
	if (tjCompress2(tj, p.rgba.data(), p.w, 0, p.h, TJPF_RGBA, &buf, &size, TJSAMP_420, quality, TJFLAG_FASTDCT) == 0) out.assign((const char *)buf, size);
	if (buf) tjFree(buf);
	tjDestroy(tj);
	return out;
}
