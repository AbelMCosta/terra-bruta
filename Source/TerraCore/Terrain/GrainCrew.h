// Threads for the grain solver. A solve has dozens of phases of a few microseconds each, too short for
// the fork-join pool: here workers spin between phases, and a phase never waits for a thread that has
// not taken part in it, so a busy machine only means fewer helpers.
#pragma once

#include <atomic>
#include <condition_variable>
#include <functional>
#include <mutex>
#include <thread>
#include <vector>

#if defined(_M_X64) || defined(__x86_64__)
#include <immintrin.h>
#define TERRA_PAUSE() _mm_pause()
#else
#define TERRA_PAUSE() std::this_thread::yield()
#endif

#ifdef _WIN32
// Two declarations instead of Windows.h, whose macros reach everywhere.
extern "C" __declspec(dllimport) void* __stdcall GetCurrentThread();
extern "C" __declspec(dllimport) int __stdcall SetThreadPriority(void*, int);
#endif

namespace terra
{
class GrainCrew
{
public:
    explicit GrainCrew(int count)
    {
        for (int i = 0; i < count; ++i) threads.emplace_back([this, i] { Urgent(); if (i == 0) Lead(); else Help(); });
    }
    ~GrainCrew()
    {
        Wait();
        { std::lock_guard<std::mutex> l(mutex); quit = true; }
        wake.notify_all();
        for (std::thread& t : threads) t.join();
    }
    GrainCrew(const GrainCrew&) = delete;
    GrainCrew& operator=(const GrainCrew&) = delete;

    // Runs work on the leading thread; inside it, Phase shares loops with the others.
    void Start(std::function<void()> work)
    {
        { std::lock_guard<std::mutex> l(mutex); job = std::move(work); ++jobs; running.store(true); }
        wake.notify_all();
    }
    void Wait()
    {
        if (!running.load()) return;
        std::unique_lock<std::mutex> l(mutex);
        done.wait(l, [this] { return !running.load(); });
    }
    template <class F> void Phase(int count, const F& fn)
    {
        if (count <= 0) return;
        if (threads.size() < 2 || count == 1) { for (int i = 0; i < count; ++i) fn(i); return; }
        // Nobody reads these while no task is open.
        body = &fn;
        call = [](const void* f, int i) { (*static_cast<const F*>(f))(i); };
        finished.store(0, std::memory_order_relaxed);
        const uint64_t phase = (ticket.load(std::memory_order_relaxed) >> 40) + 1;
        ticket.store((phase << 40) | (uint64_t(count) << 20), std::memory_order_release);
        while (Take()) {}
        while (finished.load(std::memory_order_acquire) < count) TERRA_PAUSE();
    }

private:
    static void Urgent()
    {
#if defined(_M_X64) || defined(__x86_64__)
        _mm_setcsr(_mm_getcsr() | 0x8040); // tiny speeds count as zero: denormal numbers are very slow
#endif
        // A helper that loses its core in the middle of a task holds up everyone: run before background work.
#ifdef _WIN32
        SetThreadPriority(GetCurrentThread(), 1);
#endif
    }
    bool Take()
    {
        uint64_t t = ticket.load(std::memory_order_acquire);
        const int n = static_cast<int>((t >> 20) & 0xfffff), i = static_cast<int>(t & 0xfffff);
        // Success means that this phase still has an open task, so its data cannot have changed.
        if (i >= n || !ticket.compare_exchange_strong(t, t + 1, std::memory_order_acq_rel)) return i < n;
        call(body, i);
        finished.fetch_add(1, std::memory_order_acq_rel);
        return true;
    }
    void Lead()
    {
        unsigned seen = 0;
        for (;;)
        {
            std::function<void()> work;
            {
                std::unique_lock<std::mutex> l(mutex);
                wake.wait(l, [&] { return quit || jobs != seen; });
                if (quit) return;
                seen = jobs;
                work.swap(job);
            }
            work();
            { std::lock_guard<std::mutex> l(mutex); running.store(false); }
            done.notify_all();
        }
    }
    void Help()
    {
        unsigned seen = 0;
        for (;;)
        {
            {
                std::unique_lock<std::mutex> l(mutex);
                wake.wait(l, [&] { return quit || (jobs != seen && running.load()); });
                if (quit) return;
                seen = jobs;
            }
            for (int idle = 0; running.load(std::memory_order_relaxed);)
            {
                if (Take()) { idle = 0; continue; }
                if (++idle < 4000) TERRA_PAUSE(); else std::this_thread::yield();
            }
        }
    }
    std::vector<std::thread> threads;
    std::mutex mutex;
    std::condition_variable wake, done;
    std::function<void()> job;
    unsigned jobs = 0;
    bool quit = false;
    std::atomic<bool> running{false};
    char apart0[64] = {}; // own cache lines
    std::atomic<uint64_t> ticket{0}; // phase number, tasks (20 bits), next task (20 bits)
    char apart1[64] = {};
    std::atomic<int> finished{0};
    char apart2[64] = {};
    const void* body = nullptr;
    void (*call)(const void*, int) = nullptr;
};
} // namespace terra
