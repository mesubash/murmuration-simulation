// Plain-assert tests. Each test prints "ok" on success; any failed assert aborts the run.
#undef NDEBUG // keep assert() active in Release builds (Release defines NDEBUG)
#include <algorithm>
#include <cassert>
#include <cmath>
#include <cstdio>
#include <random>
#include <vector>

#include "flock.hpp"
#include "grid.hpp"

namespace {

constexpr float kDt = 1.0f / 60.0f;

void run(Flock& flock, int steps) {
    for (int s = 0; s < steps; ++s) flock.step(kDt);
}

float length(float x, float y, float z) { return std::sqrt(x * x + y * y + z * z); }

struct Cloud {
    std::vector<float> x, y, z;
};

Cloud randomCloud(int n, float halfSize, unsigned seed) {
    std::mt19937 rng(seed);
    std::uniform_real_distribution<float> uni(-halfSize, halfSize);
    Cloud c;
    for (int i = 0; i < n; ++i) {
        c.x.push_back(uni(rng));
        c.y.push_back(uni(rng));
        c.z.push_back(uni(rng));
    }
    return c;
}

float dist2(const Cloud& c, int i, int j) {
    const float dx = c.x[j] - c.x[i], dy = c.y[j] - c.y[i], dz = c.z[j] - c.z[i];
    return dx * dx + dy * dy + dz * dz;
}

void testDeterminism() {
    Flock a(500, 7), b(500, 7);
    run(a, 300);
    run(b, 300);
    assert(a.px == b.px && a.py == b.py && a.pz == b.pz);
    assert(a.vx == b.vx && a.vy == b.vy && a.vz == b.vz);
    std::puts("ok  determinism");
}

void testDifferentSeedsDiffer() {
    Flock a(100, 1), b(100, 2);
    assert(a.px != b.px);
    std::puts("ok  different seeds differ");
}

void testInvariants() {
    Flock f(500, 3);
    run(f, 600);
    const Params& p = f.params;
    for (int i = 0; i < f.size(); ++i) {
        const float speed = length(f.vx[i], f.vy[i], f.vz[i]);
        const float dist = length(f.px[i], f.py[i], f.pz[i]);
        assert(std::isfinite(speed) && std::isfinite(dist));
        assert(speed >= p.minSpeed - 1e-3f && speed <= p.maxSpeed + 1e-3f);
        assert(dist < 2.0f * p.bounds);
    }
    std::puts("ok  invariants (finite, speed limits, bounded)");
}

void testGridMatchesBruteForce() {
    const int n = 2000;
    const float r = 3.0f;
    const Cloud c = randomCloud(n, 20.0f, 11);
    Grid grid;
    grid.build(c.x.data(), c.y.data(), c.z.data(), n, r);

    for (int i = 0; i < n; ++i) {
        std::vector<int> fromGrid, brute;
        grid.forEachNear(c.x[i], c.y[i], c.z[i], [&](int j) {
            if (j != i && dist2(c, i, j) <= r * r) fromGrid.push_back(j);
        });
        for (int j = 0; j < n; ++j)
            if (j != i && dist2(c, i, j) <= r * r) brute.push_back(j);
        std::sort(fromGrid.begin(), fromGrid.end()); // grid visits cells, not index order
        assert(fromGrid == brute);
    }
    std::puts("ok  grid neighbors == brute force");
}

} // namespace

int main() {
    testDeterminism();
    testDifferentSeedsDiffer();
    testInvariants();
    testGridMatchesBruteForce();
    std::puts("all tests passed");
    return 0;
}
