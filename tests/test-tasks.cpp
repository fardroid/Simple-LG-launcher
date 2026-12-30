// The order of the background jobs (src/core/tasks.cpp): what the screen waits for does not wait for the slow ones.
#include "core/tasks.h"

#include <SDL.h>

#include <atomic>
#include <chrono>
#include <cstdio>
#include <cstring>
#include <thread>

extern "C" int SDL_PushEvent (SDL_Event *) { return 1; }
extern "C" void *SDL_memset (void *p, int c, size_t n) { return memset(p, c, n); }

static std::atomic<bool> release{false};
static int failed;
static void hold () { while (!release) std::this_thread::sleep_for(std::chrono::milliseconds(1)); }
static bool reaches (std::atomic<int> &n, int want) {
	for (int i = 0; i < 2000 && n < want; i++) std::this_thread::sleep_for(std::chrono::milliseconds(1));
	return n >= want;
}
static void check (bool ok, const char *what) { if (!ok) { failed++; printf("FAILED: %s\n", what); } }

int main () {
	std::atomic<int> held{0}, slow{0}, quick{0}, soon{0}, through{0};
	tasks_start(2, 0);
	// the start: both workers on slow jobs, more of them waiting, and the wallpaper being read
	for (int i = 0; i < 2; i++) run_background([&] { held++; hold(); });
	check(reaches(held, 2), "the slow jobs run");
	run_background([&] { slow++; });
	run_soon([&] { held++; hold(); });
	check(reaches(held, 3), "the wallpaper runs beside the slow jobs");
	for (int i = 0; i < 30; i++) run_quick([&] { quick++; });
	check(reaches(quick, 30), "the icons wait for neither the slow jobs nor the wallpaper");
	// an icon only root may read goes on among the slow jobs
	run_quick([&] { quick++; run_background([&] { through++; }); });
	check(reaches(quick, 31), "a quick job may ask for a slow one");
	check(slow == 0 && through == 0, "the slow ones still wait");
	run_soon([&] { soon++; });
	release = true;
	check(reaches(soon, 1) && reaches(slow, 1) && reaches(through, 1), "everything is done in the end");
	tasks_stop();
	printf("tasks: %s\n", failed ? "failed" : "ok");
	return failed ? 1 : 0;
}
