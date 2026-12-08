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
#include "presets.hpp"
#include "wind.hpp"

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
    assert(a.predator.x == b.predator.x && a.predator.y == b.predator.y);
    std::puts("ok  determinism");
}

// Large enough that parallelFor really uses several threads, and long enough to cross
// several memory reorders. Threads must not change a single bit of the result.
void testDeterminismWithThreads() {
    Flock a(6000, 9, defaultParams(6000)), b(6000, 9, defaultParams(6000));
    run(a, 120);
    run(b, 120);
    assert(a.px == b.px && a.vy == b.vy && a.crowding == b.crowding && a.phase == b.phase);
    std::puts("ok  determinism with threads + reordering");
}

void testDifferentSeedsDiffer() {
    Flock a(100, 1), b(100, 2);
    assert(a.px != b.px);
    std::puts("ok  different seeds differ");
}

void testInvariants() {
    Flock f(1000, 3);
    run(f, 1200); // 20 simulated seconds: includes predator attacks and wind
    const Params& p = f.params;
    for (int i = 0; i < f.size(); ++i) {
        const float speed = length(f.vx[i], f.vy[i], f.vz[i]);
        const float fromRoost = length(f.px[i], f.py[i] - p.roostHeight, f.pz[i]);
        assert(std::isfinite(speed) && std::isfinite(fromRoost));
        assert(speed >= p.minSpeed - 1e-3f && speed <= p.maxSpeed + 1e-3f);
        assert(fromRoost < 2.0f * p.bounds);
        assert(f.py[i] > 0.0f); // nobody hits the ground
    }
    std::puts("ok  invariants (finite, speed limits, bounded, above ground)");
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
        std::sort(fromGrid.begin(), fromGrid.end());
        assert(fromGrid == brute);
    }
    std::puts("ok  grid neighbors == brute force");
}

void testKNearestMatchesBruteForce() {
    const int n = 3000, k = 7;
    const Cloud c = randomCloud(n, 20.0f, 21);
    Grid grid;
    grid.build(c.x.data(), c.y.data(), c.z.data(), n, 2.0f);

    for (int i = 0; i < n; ++i) {
        int idx[k];
        float d2[k];
        // Large maxRing: the result must be exact, not an approximation.
        const int found = grid.kNearest(i, c.x.data(), c.y.data(), c.z.data(), k, idx, d2, 100);
        assert(found == k);

        std::vector<float> brute;
        for (int j = 0; j < n; ++j)
            if (j != i) brute.push_back(dist2(c, i, j));
        std::partial_sort(brute.begin(), brute.begin() + k, brute.end());
        for (int m = 0; m < k; ++m) assert(d2[m] == brute[m]);
    }
    std::puts("ok  k-nearest == brute force");
}

void testWindIsDivergenceFree() {
    const Wind wind(99);
    std::mt19937 rng(5);
    std::uniform_real_distribution<float> uni(-100.0f, 100.0f);
    const float h = 0.01f, scale = 60.0f, t = 3.0f;
    double magnitude = 0;
    for (int s = 0; s < 200; ++s) {
        const float x = uni(rng), y = uni(rng), z = uni(rng);
        float ax, ay, az, bx, by, bz, wx, wy, wz;
        // Central differences: div = dWx/dx + dWy/dy + dWz/dz
        wind.sample(x + h, y, z, t, scale, ax, wy, wz);
        wind.sample(x - h, y, z, t, scale, bx, wy, wz);
        float div = (ax - bx) / (2 * h);
        wind.sample(x, y + h, z, t, scale, wx, ay, wz);
        wind.sample(x, y - h, z, t, scale, wx, by, wz);
        div += (ay - by) / (2 * h);
        wind.sample(x, y, z + h, t, scale, wx, wy, az);
        wind.sample(x, y, z - h, t, scale, wx, wy, bz);
        div += (az - bz) / (2 * h);
        assert(std::fabs(div) < 1e-3f);

        wind.sample(x, y, z, t, scale, wx, wy, wz);
        magnitude += length(wx, wy, wz);
    }
    assert(magnitude / 200 > 0.1); // and it isn't trivially zero
    std::puts("ok  wind is divergence-free");
}

void testDefaultsWithinParamRanges() {
    const Params p;
    for (const ParamInfo& info : kParamInfo) {
        const float v = p.*info.field;
        assert(v >= info.min && v <= info.max);
    }
    std::puts("ok  default params within UI ranges");
}

// Every preset stays in the slider ranges and flies a sane flock for 20 seconds.
void testPresets() {
    for (int i = 0; i < kPresetCount; ++i) {
        const Params p = presetParams(i, 1000);
        for (const ParamInfo& info : kParamInfo) {
            const float v = p.*info.field;
            assert(v >= info.min && v <= info.max);
        }
        Flock f(1000, 5, p);
        run(f, 1200);
        for (int b = 0; b < f.size(); ++b) {
            assert(std::isfinite(f.px[b]) && std::isfinite(f.vx[b]));
            assert(f.py[b] > 0.0f);
            assert(length(f.px[b], f.py[b] - p.roostHeight, f.pz[b]) < 2.0f * p.bounds);
        }
    }
    std::puts("ok  presets within UI ranges and stable");
}

} // namespace

int main() {
    testDeterminism();
    testDeterminismWithThreads();
    testDifferentSeedsDiffer();
    testInvariants();
    testGridMatchesBruteForce();
    testKNearestMatchesBruteForce();
    testWindIsDivergenceFree();
    testDefaultsWithinParamRanges();
    testPresets();
    std::puts("all tests passed");
    return 0;
}
