#pragma once

#include <algorithm>
#include <thread>
#include <vector>

// Run fn(begin, end) over [0, count), split into one contiguous chunk per hardware thread.
// fn must only write to data owned by its own index range.
//
// ponytail: spawns fresh threads on every call (~10-50 us). Fine at 60 calls/s; switch to a
// persistent thread pool if the benchmark ever shows this overhead.
template <class Fn>
void parallelFor(int count, Fn&& fn) {
#if defined(__EMSCRIPTEN__) && !defined(__EMSCRIPTEN_PTHREADS__)
    fn(0, count); // WebAssembly built without threads: run serially
#else
    const int threads = std::clamp(static_cast<int>(std::thread::hardware_concurrency()), 1, 64);
    constexpr int kMinPerThread = 1024; // below this, thread start-up costs more than it saves
    const int chunks = std::min(threads, std::max(1, count / kMinPerThread));
    if (chunks == 1) {
        fn(0, count);
        return;
    }
    const int chunk = (count + chunks - 1) / chunks;
    std::vector<std::thread> workers;
    workers.reserve(chunks - 1);
    for (int t = 1; t < chunks; ++t) {
        const int begin = t * chunk, end = std::min(count, begin + chunk);
        if (begin < end) workers.emplace_back([&fn, begin, end] { fn(begin, end); });
    }
    fn(0, std::min(chunk, count)); // the calling thread does the first chunk itself
    for (std::thread& w : workers) w.join();
#endif
}
