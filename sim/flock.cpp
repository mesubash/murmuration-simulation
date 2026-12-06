#include "flock.hpp"

#include <algorithm>
#include <cmath>
#include <random>

#include "parallel.hpp"

namespace {

// Grid cell size for the k-nearest search: roughly the k-th neighbor distance in a dense
// flock. Any value is correct; this one just keeps the search to 1-2 rings.
constexpr float kCellSize = 2.0f;

// How often (in steps) birds are re-sorted in memory by grid cell.
constexpr int kReorderEvery = 30;

// Scale (x, y, z) so its length lies in [lo, hi]. Zero vectors are left alone.
void clampLength(float& x, float& y, float& z, float lo, float hi) {
    const float len = std::sqrt(x * x + y * y + z * z);
    if (len < 1e-6f) return;
    const float target = std::clamp(len, lo, hi);
    if (target != len) {
        const float s = target / len;
        x *= s;
        y *= s;
        z *= s;
    }
}

} // namespace

Flock::Flock(int count, std::uint32_t seed, const Params& p) : params(p), wind_(seed ^ 0x9E3779B9u) {
    for (auto* v : {&px, &py, &pz, &vx, &vy, &vz, &ax, &ay, &az, &crowding}) v->assign(count, 0.0f);

    // Seeded RNG: the same seed always produces the same flock.
    std::mt19937 rng(seed);
    std::uniform_real_distribution<float> uni(-1.0f, 1.0f);

    // Spawn in a cube around the roost centre.
    const float spawn = params.bounds * 0.3f;
    for (int i = 0; i < count; ++i) {
        px[i] = uni(rng) * spawn;
        py[i] = params.roostHeight + uni(rng) * spawn;
        pz[i] = uni(rng) * spawn;
        vx[i] = uni(rng);
        vy[i] = uni(rng) * 0.2f; // mostly horizontal
        vz[i] = uni(rng);
        clampLength(vx[i], vy[i], vz[i], params.minSpeed, params.maxSpeed);
    }

    // Predator starts off to the side, high up.
    predator.x = params.bounds;
    predator.y = params.roostHeight + params.bounds * 0.5f;
    predator.vx = -params.predatorSpeed;
}

void Flock::step(float dt) {
    const int n = size();

    // Every so often, reorder the birds in memory so that birds close in space are also
    // close in the arrays. Neighbor lookups then hit the CPU cache instead of RAM.
    if (steps_ % kReorderEvery == 0) {
        grid_.build(px.data(), py.data(), pz.data(), n, kCellSize);
        reorderByCell();
    }
    ++steps_;

    // Bucket birds by cell so each bird finds its k nearest neighbors by searching nearby
    // cells only, instead of the whole flock.
    grid_.build(px.data(), py.data(), pz.data(), n, kCellSize);

    // Flock centroid (the predator hunts toward it).
    double sx = 0, sy = 0, sz = 0; // double: summing 50k floats loses precision
    for (int i = 0; i < n; ++i) {
        sx += px[i];
        sy += py[i];
        sz += pz[i];
    }
    if (n > 0) {
        centerX_ = static_cast<float>(sx / n);
        centerY_ = static_cast<float>(sy / n);
        centerZ_ = static_cast<float>(sz / n);
    }

    // ---- Phase 1: accelerations from the CURRENT state (no bird moves yet), in parallel ----
    // Computing everything before moving anyone keeps the result independent of array order.
    // It also makes threading safe without locks: accelerate(i) only reads shared state and
    // writes slot i, so chunks of birds can run on different cores.
    parallelFor(n, [this](int begin, int end) {
        for (int i = begin; i < end; ++i) accelerate(i);
    });

    // ---- Phase 2: integrate (semi-implicit Euler: velocity first, then position) ----
    const Params& p = params;
    for (int i = 0; i < n; ++i) {
        vx[i] += ax[i] * dt;
        vy[i] += ay[i] * dt;
        vz[i] += az[i] * dt;
        clampLength(vx[i], vy[i], vz[i], p.minSpeed, p.maxSpeed);
        px[i] += vx[i] * dt;
        py[i] += vy[i] * dt;
        pz[i] += vz[i] * dt;
    }

    movePredator(dt);
    time += dt;
}

// Permute the bird arrays into grid-cell order. Bird indices change, but nothing depends
// on a bird keeping its index (the predator chases the centroid, the viewer redraws all).
void Flock::reorderByCell() {
    const std::vector<int>& order = grid_.sortedIndices();
    const int n = size();
    for (std::vector<float>* v : {&px, &py, &pz, &vx, &vy, &vz}) {
        scratch_.resize(n);
        for (int k = 0; k < n; ++k) scratch_[k] = (*v)[order[k]]; // gather in cell order
        v->swap(scratch_); // O(1): swaps buffers, old data becomes the next scratch
    }
}

void Flock::accelerate(int i) {
    const Params& p = params;
    float fx = 0, fy = 0, fz = 0;

    // ---- Flocking rules over the k nearest neighbors (topological) ----
    const int k = std::clamp(static_cast<int>(p.neighbors), 1, kMaxNeighbors);
    int nbr[kMaxNeighbors];
    float d2s[kMaxNeighbors];
    const int found = grid_.kNearest(i, px.data(), py.data(), pz.data(), k, nbr, d2s);

    if (found > 0) {
        const float sep2 = p.sepRadius * p.sepRadius;
        float cx = 0, cy = 0, cz = 0, alx = 0, aly = 0, alz = 0, sx = 0, sy = 0, sz = 0;
        for (int m = 0; m < found; ++m) {
            const int j = nbr[m];
            cx += px[j];
            cy += py[j];
            cz += pz[j];
            alx += vx[j];
            aly += vy[j];
            alz += vz[j];
            // Push away along -d with magnitude 1/|d| (d / |d|^2); the guard avoids a
            // division by zero when two birds overlap exactly.
            if (d2s[m] < sep2 && d2s[m] > 1e-8f) {
                sx -= (px[j] - px[i]) / d2s[m];
                sy -= (py[j] - py[i]) / d2s[m];
                sz -= (pz[j] - pz[i]) / d2s[m];
            }
        }
        const float inv = 1.0f / static_cast<float>(found);
        // cohesion:  toward the neighbors' centre       (avgPos - myPos)
        // alignment: toward the neighbors' mean heading (avgVel - myVel)
        fx += p.cohesion * (cx * inv - px[i]) + p.alignment * (alx * inv - vx[i]) + p.separation * sx;
        fy += p.cohesion * (cy * inv - py[i]) + p.alignment * (aly * inv - vy[i]) + p.separation * sy;
        fz += p.cohesion * (cz * inv - pz[i]) + p.alignment * (alz * inv - vz[i]) + p.separation * sz;
        crowding[i] = std::sqrt(d2s[found - 1]); // the viewer shades dense regions darker
    } else {
        crowding[i] = 1e3f; // isolated bird
    }

    // ---- Roost: weak pull home, strong pull once beyond `bounds` ----
    const float rx = -px[i], ry = p.roostHeight - py[i], rz = -pz[i];
    fx += p.roostPull * rx;
    fy += p.roostPull * ry;
    fz += p.roostPull * rz;
    const float rd = std::sqrt(rx * rx + ry * ry + rz * rz);
    if (rd > p.bounds) {
        const float s = p.boundsStiffness * (rd - p.bounds) / rd;
        fx += rx * s;
        fy += ry * s;
        fz += rz * s;
    }

    // ---- Ground avoidance ----
    if (py[i] < p.groundMargin) fy += p.groundAvoid * (p.groundMargin - py[i]);

    // ---- Predator: flee, stronger the closer it is ----
    if (p.predatorOn > 0.5f) {
        const float qx = px[i] - predator.x, qy = py[i] - predator.y, qz = pz[i] - predator.z;
        const float q2 = qx * qx + qy * qy + qz * qz;
        if (q2 < p.fleeRadius * p.fleeRadius && q2 > 1e-8f) {
            const float q = std::sqrt(q2);
            const float s = p.flee * (1.0f - q / p.fleeRadius) / q; // unit direction * strength
            fx += qx * s;
            fy += qy * s;
            fz += qz * s;
        }
    }

    // ---- Wind ----
    if (p.wind > 0.0f) {
        float wx, wy, wz;
        wind_.sample(px[i], py[i], pz[i], time * p.windSpeed, p.windScale, wx, wy, wz);
        fx += p.wind * wx;
        fy += p.wind * wy * 0.3f; // mostly horizontal gusts
        fz += p.wind * wz;
    }

    clampLength(fx, fy, fz, 0.0f, p.maxForce);
    ax[i] = fx;
    ay[i] = fy;
    az[i] = fz;
}

void Flock::movePredator(float dt) {
    const Params& p = params;
    Predator& q = predator;

    // Attack the flock centre for 4 s, then retreat for 6 s to a point on a circle around
    // the roost. The retreat point moves by ~137.5 deg (golden angle) each cycle, so attacks
    // come from ever-changing directions.
    constexpr float kCycle = 10.0f, kAttack = 4.0f, kGoldenAngle = 2.39996f;
    float tx, ty, tz;
    if (std::fmod(time, kCycle) < kAttack) {
        tx = centerX_;
        ty = centerY_;
        tz = centerZ_;
    } else {
        const float a = kGoldenAngle * std::floor(time / kCycle);
        tx = std::cos(a) * p.bounds;
        ty = p.roostHeight + 0.5f * p.bounds;
        tz = std::sin(a) * p.bounds;
    }

    // Steering = desired velocity - current velocity (Reynolds' "seek").
    float dx = tx - q.x, dy = ty - q.y, dz = tz - q.z;
    clampLength(dx, dy, dz, p.predatorSpeed, p.predatorSpeed);
    float sx = dx - q.vx, sy = dy - q.vy, sz = dz - q.vz;
    clampLength(sx, sy, sz, 0.0f, p.maxForce);

    q.vx += sx * dt;
    q.vy += sy * dt;
    q.vz += sz * dt;
    clampLength(q.vx, q.vy, q.vz, 0.5f * p.predatorSpeed, p.predatorSpeed);
    q.x += q.vx * dt;
    q.y += q.vy * dt;
    q.z += q.vz * dt;
}
