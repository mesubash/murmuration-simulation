// Step-time benchmark. Run in Release:  ./build/bench [steps]
#include <chrono>
#include <cstdio>
#include <cstdlib>

#include "flock.hpp"

int main(int argc, char** argv) {
    const int steps = argc > 1 ? std::atoi(argv[1]) : 200;
    constexpr float kDt = 1.0f / 60.0f;

    std::printf("%8s %12s %12s\n", "birds", "ms/step", "max steps/s");
    for (const int n : {1000, 5000, 10000, 20000, 50000}) {
        Flock flock(n, 1, defaultParams(n));
        for (int s = 0; s < 60; ++s) flock.step(kDt); // warm-up: let the flock form

        const auto t0 = std::chrono::steady_clock::now();
        for (int s = 0; s < steps; ++s) flock.step(kDt);
        const auto t1 = std::chrono::steady_clock::now();

        const double ms = std::chrono::duration<double, std::milli>(t1 - t0).count() / steps;
        std::printf("%8d %12.3f %12.0f\n", n, ms, 1000.0 / ms);
    }
    return 0;
}
