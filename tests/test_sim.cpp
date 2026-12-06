// Plain-assert tests. Each test prints "ok" on success; any failed assert aborts the run.
#undef NDEBUG // keep assert() active in Release builds (Release defines NDEBUG)
#include <cassert>
#include <cmath>
#include <cstdio>

#include "flock.hpp"

namespace {

constexpr float kDt = 1.0f / 60.0f;

void run(Flock& flock, int steps) {
    for (int s = 0; s < steps; ++s) flock.step(kDt);
}

float length(float x, float y, float z) { return std::sqrt(x * x + y * y + z * z); }

// Same seed + same steps must give bit-identical state.
void testDeterminism() {
    Flock a(500, 7), b(500, 7);
    run(a, 300);
    run(b, 300);
    // std::vector == compares every element exactly.
    assert(a.px == b.px && a.py == b.py && a.pz == b.pz);
    assert(a.vx == b.vx && a.vy == b.vy && a.vz == b.vz);
    std::puts("ok  determinism");
}

void testDifferentSeedsDiffer() {
    Flock a(100, 1), b(100, 2);
    assert(a.px != b.px);
    std::puts("ok  different seeds differ");
}

// Properties that must hold after any amount of simulation.
void testInvariants() {
    Flock f(500, 3);
    run(f, 600); // 10 simulated seconds
    const Params& p = f.params;
    for (int i = 0; i < f.size(); ++i) {
        const float speed = length(f.vx[i], f.vy[i], f.vz[i]);
        const float dist = length(f.px[i], f.py[i], f.pz[i]);
        assert(std::isfinite(speed) && std::isfinite(dist));
        assert(speed >= p.minSpeed - 1e-3f && speed <= p.maxSpeed + 1e-3f);
        assert(dist < 2.0f * p.bounds); // the soft boundary holds the flock
    }
    std::puts("ok  invariants (finite, speed limits, bounded)");
}

} // namespace

int main() {
    testDeterminism();
    testDifferentSeedsDiffer();
    testInvariants();
    std::puts("all tests passed");
    return 0;
}
