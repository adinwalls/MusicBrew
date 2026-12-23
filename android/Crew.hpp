// A few threads that make the tracks of a song side by side: a tablet has many processor cores, none of them fast.
#pragma once
#include "AudioThread.hpp"
#include "../src/engine/Engine.hpp"
#include <algorithm>
#include <atomic>
#include <thread>
#include <vector>
#include <semaphore.h>
#include <time.h>
#if defined(__ANDROID__)
#include <sys/resource.h>
#include <unistd.h>
#endif

// Ahead of everything but Android's own sound threads.
inline void hurry()
{
#if defined(__ANDROID__)
    setpriority(PRIO_PROCESS, (id_t) gettid(), -19);
#endif
}

struct Signal
{
    sem_t s;
    Signal() { sem_init(&s, 0, 0); }
    ~Signal() { sem_destroy(&s); }
    Signal(const Signal&) = delete;
    Signal& operator=(const Signal&) = delete;
    void give() noexcept { sem_post(&s); }
    void take() noexcept { while (sem_wait(&s) != 0) {} }
    void takeWithin(long ms) noexcept
    {
        timespec t {}; clock_gettime(CLOCK_REALTIME, &t);
        t.tv_nsec += ms * 1000000; t.tv_sec += t.tv_nsec / 1000000000; t.tv_nsec %= 1000000000;
        sem_timedwait(&s, &t);
    }
};

class Crew : public musicbrew::Helpers
{
public:
    explicit Crew(int size)
    {
        for (int i = 0; i < size; ++i) threads.emplace_back([this] {
            hurry();
            const musicbrew::AudioThread calm;
            while (true) { go.take(); if (leave) return; work(); done.give(); }
        });
    }
    ~Crew() override { leave = true; for (size_t i = 0; i < threads.size(); ++i) go.give(); for (auto& t : threads) t.join(); }

    // Every helper that was called has reported back when this returns, so none can still be in the last block.
    void share(int count, void (*f)(void*, int), void* w) noexcept override
    {
        job = f; who = w; total = count; next.store(0);
        const int called = std::min((int) threads.size(), count - 1);
        for (int i = 0; i < called; ++i) go.give();
        work();
        for (int i = 0; i < called; ++i) done.take();
    }

private:
    void work() noexcept { for (int i; (i = next.fetch_add(1)) < total;) job(who, i); }
    std::vector<std::thread> threads;
    Signal go, done;
    std::atomic<bool> leave { false };
    std::atomic<int> next { 0 };
    int total = 0;
    void (*job)(void*, int) = nullptr;
    void* who = nullptr;
};
