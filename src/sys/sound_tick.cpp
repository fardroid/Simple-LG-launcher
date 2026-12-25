#include "sys/sound.h"

#include <algorithm>
#include <cmath>
#include <cstdint>

namespace sound {
namespace {
// A small button, pressed and let go: each a click (a millisecond of noise through a band-pass) on the short low note of the
// button's body; the second is softer and higher. The numbers were picked by ear.
const double CLICK = 0.72, CLICK_HZ = 1250, CLICK_MS = 1;               // the band-pass has a Q of 1
const double BODY = 0.29, BODY_HZ = 255, BODY_DROP = 0.05, BODY_MS = 3;
const double UP = 0.28, UP_AT_MS = 45, UP_PITCH = 1.25;                  // the button let go
const double VOLUME = 0.1, ATTACK_MS = 1.5, CUT_HZ = 3750, FADE_MS = 5;
const double LENGTH_MS = UP_AT_MS + 6 * BODY_MS + ATTACK_MS + 5;

void hit (std::vector<double> &out, size_t start, double pitch, double level) {
	double hz = CLICK_HZ * pitch, w = 2 * M_PI * hz / RATE, alpha = std::sin(w) / 2, a0 = 1 + alpha;
	double b0 = alpha / a0, a1 = -2 * std::cos(w) / a0, a2 = (1 - alpha) / a0;
	double click = CLICK * 2.2 * std::sqrt(1500 / hz);                    // as loud at any pitch
	double x1 = 0, x2 = 0, y1 = 0, y2 = 0, phase = 0;
	uint32_t seed = 0x2545f491;                                          // the same noise every time
	for (size_t i = start; i < out.size(); i++) {
		double ms = (i - start) * 1000.0 / RATE;
		seed ^= seed << 13;
		seed ^= seed >> 17;
		seed ^= seed << 5;
		double x = (seed & 0xffff) / 32768.0 - 1, y = b0 * x - b0 * x2 - a1 * y1 - a2 * y2;
		x2 = x1; x1 = x; y2 = y1; y1 = y;
		phase += 2 * M_PI * BODY_HZ * pitch * (1 + BODY_DROP * std::exp(-ms / 8)) / RATE;
		double v = click * std::exp(-ms / CLICK_MS) * y + BODY * std::exp(-ms / BODY_MS) * std::sin(phase);
		if (ms < ATTACK_MS) v *= 0.5 - 0.5 * std::cos(M_PI * ms / ATTACK_MS);
		out[i] += level * v;
	}
}
}  // namespace

std::vector<int16_t> make_tick () {
	size_t n = (size_t)(RATE * LENGTH_MS / 1000), fade = (size_t)(RATE * FADE_MS / 1000);
	std::vector<double> mix(n);
	hit(mix, 0, 1, 1);
	hit(mix, (size_t)(RATE * UP_AT_MS / 1000), UP_PITCH, UP);
	std::vector<int16_t> out(n);
	double a = 0, b = 0, k = 1 - std::exp(-2 * M_PI * CUT_HZ / RATE);
	for (size_t i = 0; i < n; i++) {
		a += (mix[i] - a) * k;                                            // the highs taken off, twice
		b += (a - b) * k;
		double v = b * VOLUME;
		if (i > n - fade) v *= (double)(n - i) / fade;                    // to silence, so the end does not click
		out[i] = (int16_t)std::lround(std::max(-1.0, std::min(1.0, v)) * 32767);
	}
	return out;
}

float loudness (double since) {
	double t = std::max(0.0, std::min(1.0, (since - 90) / 260));
	return (float)(0.45 + 0.55 * t);
}

}  // namespace sound
