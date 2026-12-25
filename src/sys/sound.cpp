#include "sys/sound.h"

#include "core/log.h"

#include <SDL.h>

#include <algorithm>
#include <chrono>
#include <condition_variable>
#include <mutex>
#include <thread>

namespace sound {
namespace {
const Uint32 GAP_MS = 60;            // held arrows: no more than one tick in this long
const int QUIET_S = 600;             // the device is given back after this long without a tick
const Uint32 LATE_MS = 300;          // a tick the device took longer than this to open for is not played: the move is long past

std::mutex lock;
std::condition_variable wake;
bool started = false, asked = false, wanted = false, let_go = false;
float asked_gain = 1;
Uint32 asked_at = 0;

// the ticks being played: the device's thread reads them, with the device locked
struct Voice { size_t at; float gain; };
Voice voices[4];
int voice_count = 0;
std::vector<int16_t> samples;

void SDLCALL feed (void *, Uint8 *stream, int len) {
	auto *out = reinterpret_cast<Sint16 *>(stream);
	size_t n = len / sizeof(Sint16);
	// not a pure silence: the lowest bit, which no one hears, so that the TV does not take the sound for over
	for (size_t i = 0; i < n; i++) out[i] = i & 32 ? 1 : 0;
	int left = 0;
	for (int v = 0; v < voice_count; v++) {
		Voice voice = voices[v];
		size_t m = std::min(n, samples.size() - voice.at);
		for (size_t i = 0; i < m; i++) out[i] = (Sint16)std::max(-32768.f, std::min(32767.f, out[i] + samples[voice.at + i] * voice.gain));
		voice.at += m;
		if (voice.at < samples.size()) voices[left++] = voice;
	}
	voice_count = left;
}

SDL_AudioDeviceID open_device () {
	Uint32 t = SDL_GetTicks();
	static bool ready = false, told = false;
	if (!ready) ready = SDL_InitSubSystem(SDL_INIT_AUDIO) == 0;
	SDL_AudioDeviceID dev = 0;
	if (ready) {
		SDL_AudioSpec want, have;
		SDL_zero(want);
		want.freq = RATE;
		want.format = AUDIO_S16SYS;
		want.channels = 1;
		want.samples = 512;
		want.callback = feed;
		dev = SDL_OpenAudioDevice(nullptr, 0, &want, &have, 0);
	}
	if (dev) { voice_count = 0; SDL_PauseAudioDevice(dev, 0); }
	if (!dev || !told) {
		if (dev) logf("sound: %s, opened in %u ms", SDL_GetCurrentAudioDriver(), SDL_GetTicks() - t);
		else if (!told) logf("sound: could not open the device: %s", SDL_GetError());
		told = true;
	}
	return dev;
}

void run () {
	SDL_AudioDeviceID dev = 0;
	samples = make_tick();
	std::unique_lock<std::mutex> l(lock);
	while (true) {
		auto ready = [] { return asked || wanted || let_go; };
		bool quiet = false;
		if (dev) quiet = !wake.wait_for(l, std::chrono::seconds(QUIET_S), ready);
		else wake.wait(l, ready);
		bool play = asked && !let_go, open = wanted && !let_go, close = let_go || quiet;
		float gain = asked_gain;
		Uint32 at = asked_at;
		asked = wanted = let_go = false;
		l.unlock();
		if (close && dev) { SDL_CloseAudioDevice(dev); dev = 0; }
		if ((play || open) && !dev) dev = open_device();
		if (play) {
			if (dev && SDL_GetTicks() - at < LATE_MS) {
				SDL_LockAudioDevice(dev);
				if (voice_count < 4) voices[voice_count++] = {0, gain};
				SDL_UnlockAudioDevice(dev);
			}
		}
		l.lock();
	}
}
void start () { if (!started) { started = true; std::thread(run).detach(); } }      // with the lock held
}  // namespace

void prepare () {
	std::lock_guard<std::mutex> l(lock);
	start();
	wanted = true;
	let_go = false;
	wake.notify_one();
}

void tick () {
	static Uint32 last_move = 0, last_tick = 0;
	Uint32 now = SDL_GetTicks(), since = now - last_move;
	last_move = now;
	if (last_tick && now - last_tick < GAP_MS) return;
	last_tick = now;
	std::lock_guard<std::mutex> l(lock);
	start();
	asked = true;
	let_go = false;
	asked_gain = loudness(since);
	asked_at = now;
	wake.notify_one();
}

void release () {
	std::lock_guard<std::mutex> l(lock);
	if (!started) return;
	let_go = true;
	wake.notify_one();
}

}  // namespace sound
