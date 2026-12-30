#include "core/tasks.h"

#include <SDL.h>

#include <condition_variable>
#include <deque>
#include <mutex>
#include <thread>
#include <vector>

static std::mutex jobs_lock, posted_lock;
static std::condition_variable jobs_ready;
static std::deque<std::function<void()>> jobs, soon, quick, posted;     // taken in the order soon (run_soon), quick (run_quick), jobs
static std::vector<std::thread> workers;
static bool stopping;
static unsigned wake;

// A worker: run_soon's jobs first, then run_quick's, then the rest; `only`: one kept for a single queue, so that its jobs never
// wait for slow ones to end.
static void work (std::deque<std::function<void()>> *only) {
	for (;;) {
		std::function<void()> job;
		{
			std::unique_lock<std::mutex> l(jobs_lock);
			jobs_ready.wait(l, [only] { return stopping || (only ? !only->empty() : !soon.empty() || !quick.empty() || !jobs.empty()); });
			if (stopping) return;
			auto &q = only ? *only : !soon.empty() ? soon : !quick.empty() ? quick : jobs;
			job = std::move(q.front());
			q.pop_front();
		}
		job();
	}
}

void tasks_start (int count, unsigned wake_event) {
	wake = wake_event;
	for (int i = 0; i < count; i++) workers.emplace_back(work, nullptr);
	workers.emplace_back(work, &soon);
	workers.emplace_back(work, &quick);
}

void tasks_stop () {
	{
		std::lock_guard<std::mutex> l(jobs_lock);
		stopping = true;
	}
	jobs_ready.notify_all();
	for (auto &t : workers) t.join();
	workers.clear();
}

void run_background (std::function<void()> job) {
	{
		std::lock_guard<std::mutex> l(jobs_lock);
		jobs.push_back(std::move(job));
	}
	jobs_ready.notify_all();     // (one woken might be a worker kept for another queue, which leaves this job alone)
}

void run_soon (std::function<void()> job) {
	{
		std::lock_guard<std::mutex> l(jobs_lock);
		soon.push_back(std::move(job));
	}
	jobs_ready.notify_all();
}

void run_quick (std::function<void()> job) {
	{
		std::lock_guard<std::mutex> l(jobs_lock);
		quick.push_back(std::move(job));
	}
	jobs_ready.notify_all();
}

void post_main (std::function<void()> fn) {
	{
		std::lock_guard<std::mutex> l(posted_lock);
		posted.push_back(std::move(fn));
	}
	SDL_Event ev;
	SDL_zero(ev);
	ev.type = wake;
	SDL_PushEvent(&ev);
}

bool run_main_posted () {
	std::deque<std::function<void()>> now;
	{
		std::lock_guard<std::mutex> l(posted_lock);
		now.swap(posted);
	}
	for (auto &fn : now) fn();
	return !now.empty();
}
