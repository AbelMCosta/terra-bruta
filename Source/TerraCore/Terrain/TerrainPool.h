// Minimal fork-join pool. Results never depend on the thread count: jobs write disjoint data.
#pragma once

#include <atomic>
#include <condition_variable>
#include <functional>
#include <mutex>
#include <thread>
#include <vector>

namespace terra
{
class TerrainPool
{
public:
    TerrainPool()
    {
        const unsigned hw = std::thread::hardware_concurrency();
        const unsigned n = hw > 3 ? (hw / 2 < 8 ? hw / 2 : 8) - 1 : 0; // the caller also works
        for (unsigned i = 0; i < n; ++i) threads.emplace_back([this] { Worker(); });
    }
    ~TerrainPool()
    {
        { std::lock_guard<std::mutex> l(mutex); quit = true; }
        wake.notify_all();
        for (std::thread& t : threads) t.join();
    }
    TerrainPool(const TerrainPool&) = delete;
    TerrainPool& operator=(const TerrainPool&) = delete;

    // Runs fn(0..count-1); returns when all are done. Not reentrant.
    void For(int count, int minParallel, const std::function<void(int)>& fn)
    {
        if (threads.empty() || count < minParallel)
        {
            for (int i = 0; i < count; ++i) fn(i);
            return;
        }
        {
            std::lock_guard<std::mutex> l(mutex);
            job = &fn;
            total = count;
            next.store(0);
            busy = static_cast<int>(threads.size());
            ++generation;
        }
        wake.notify_all();
        for (int i; (i = next.fetch_add(1)) < count;) fn(i);
        std::unique_lock<std::mutex> l(mutex);
        done.wait(l, [this] { return busy == 0; });
        job = nullptr;
    }

private:
    void Worker()
    {
        unsigned seen = 0;
        for (;;)
        {
            const std::function<void(int)>* fn;
            int n;
            {
                std::unique_lock<std::mutex> l(mutex);
                wake.wait(l, [&] { return quit || generation != seen; });
                if (quit) return;
                seen = generation;
                fn = job;
                n = total;
            }
            for (int i; (i = next.fetch_add(1)) < n;) (*fn)(i);
            { std::lock_guard<std::mutex> l(mutex); if (--busy == 0) done.notify_one(); }
        }
    }
    std::vector<std::thread> threads;
    std::mutex mutex;
    std::condition_variable wake, done;
    std::atomic<int> next{0};
    const std::function<void(int)>* job = nullptr;
    int total = 0, busy = 0;
    unsigned generation = 0;
    bool quit = false;
};
} // namespace terra