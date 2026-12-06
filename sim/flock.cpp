#include "flock.hpp"

#include <algorithm>
#include <cmath>
#include <random>

#include "parallel.hpp"

namespace {

// Grid cell size for the k-nearest search: roughly the k-th neighbor distance in a dense
// flock. Any value is correct; this one just keeps the search to 1-2 rings.
constexpr float kCellSize = 3.0f;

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

// Radius of the loops a bird at cruise speed flies around the roost: a horizontal spring
// k*r supplies the centripetal acceleration v^2/r, so r = v / sqrt(k).
float loopRadius(const Params& p) { return p.cruiseSpeed / std::sqrt(std::max(p.roostPull, 1e-4f)); }

} // namespace

Flock::Flock(int count, std::uint32_t seed, const Params& p) : params(p), wind_(seed ^ 0x9E3779B9u) {
    for (auto* v : {&px, &py, &pz, &vx, &vy, &vz, &ax, &ay, &az, &crowding}) v->assign(count, 0.0f);

    // Seeded RNG: the same seed always produces the same flock.
    std::mt19937 rng(seed);
    std::uniform_real_distribution<float> uni(-1.0f, 1.0f);

    // Spawn as one compact, flat flock off to the side of the roost, all heading roughly the
    // same way: the roost pull then turns the whole flock into wide sweeping loops.
    const float radius = 12.0f * std::sqrt(static_cast<float>(count) / 1000.0f);
    const float startX = 0.5f * loopRadius(params);
    for (int i = 0; i < count; ++i) {
        const float r = radius * std::sqrt(0.5f * (uni(rng) + 1.0f)); // uniform over the disc
        const float a = 3.14159265f * uni(rng);
        px[i] = startX + r * std::cos(a);
        py[i] = params.roostHeight + 2.0f * uni(rng);
        pz[i] = r * std::sin(a);
        vx[i] = 0.5f * uni(rng);
        vy[i] = 0.1f * uni(rng);
        vz[i] = params.cruiseSpeed + 0.5f * uni(rng);
        clampLength(vx[i], vy[i], vz[i], params.minSpeed, params.maxSpeed);
    }
    phase.resize(count);
    for (float& ph : phase) ph = 0.5f * (uni(rng) + 1.0f); // drawn last: spawn is unchanged

    // Predator starts off to the side, high up.
    predator.x = loopRadius(params) * 1.5f;
    predator.y = params.roostHeight + 40.0f;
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
    for (std::vector<float>* v : {&px, &py, &pz, &vx, &vy, &vz, &phase}) {
        scratch_.resize(n);
        for (int k = 0; k < n; ++k) scratch_[k] = (*v)[order[k]]; // gather in cell order
        v->swap(scratch_); // O(1): swaps buffers, old data becomes the next scratch
    }
}

void Flock::accelerate(int i) {
    const Params& p = params;
    float fx = 0, fy = 0, fz = 0;

    // Heading of this bird (unit vector), used for the blind angle and speed control.
    const float speed = std::sqrt(vx[i] * vx[i] + vy[i] * vy[i] + vz[i] * vz[i]);
    const float inv = speed > 1e-6f ? 1.0f / speed : 0.0f;
    const float hx = vx[i] * inv, hy = vy[i] * inv, hz = vz[i] * inv;

    // ---- Flocking over the k nearest VISIBLE neighbors (topological) ----
    // Starlings can't see straight behind them. Ask the grid for extra candidates, then
    // keep the first k that are outside the rear blind cone.
    const int k = std::clamp(static_cast<int>(p.neighbors), 1, kMaxNeighbors);
    const int want = std::min(kMaxNeighbors, 2 * k);
    int cand[kMaxNeighbors];
    float candD2[kMaxNeighbors];
    const int found = grid_.kNearest(i, px.data(), py.data(), pz.data(), want, cand, candD2);
    // Visible if the angle between "direction to neighbor" and "backwards" exceeds half the
    // blind angle:  dot(d, heading) > -cos(blind / 2) * |d|
    const float cosHalfBlind = std::cos(0.5f * p.blindAngle * 0.01745329f);

    float cx = 0, cy = 0, cz = 0, alx = 0, aly = 0, alz = 0, sx = 0, sy = 0, sz = 0;
    int used = 0;
    float lastD2 = 0.0f;
    const float sep2 = p.sepRadius * p.sepRadius;
    for (int m = 0; m < found && used < k; ++m) {
        const int j = cand[m];
        const float dx = px[j] - px[i], dy = py[j] - py[i], dz = pz[j] - pz[i];
        const float d = std::sqrt(candD2[m]);
        if (dx * hx + dy * hy + dz * hz < -cosHalfBlind * d) continue; // in the blind cone
        ++used;
        lastD2 = candD2[m];
        cx += dx; // relative positions: no large-coordinate precision loss
        cy += dy;
        cz += dz;
        alx += vx[j];
        aly += vy[j];
        alz += vz[j];
        // Push away along -d with magnitude 1/|d| (d / |d|^2); the guard avoids a
        // division by zero when two birds overlap exactly.
        if (candD2[m] < sep2 && candD2[m] > 1e-8f) {
            sx -= dx / candD2[m];
            sy -= dy / candD2[m];
            sz -= dz / candD2[m];
        }
    }
    if (used > 0) {
        const float invUsed = 1.0f / static_cast<float>(used);
        // cohesion:  toward the neighbors' centre       (mean relative position)
        // alignment: toward the neighbors' mean heading (avgVel - myVel)
        fx += p.cohesion * cx * invUsed + p.alignment * (alx * invUsed - vx[i]) + p.separation * sx;
        fy += p.cohesion * cy * invUsed + p.alignment * (aly * invUsed - vy[i]) + p.separation * sy;
        fz += p.cohesion * cz * invUsed + p.alignment * (alz * invUsed - vz[i]) + p.separation * sz;
        crowding[i] = std::sqrt(lastD2); // the viewer shades dense regions darker
    } else {
        crowding[i] = 1e3f; // isolated bird
    }

    // ---- Cruise speed: birds speed up or slow down along their heading ----
    const float dv = p.speedControl * (p.cruiseSpeed - speed);
    fx += dv * hx;
    fy += dv * hy;
    fz += dv * hz;

    // ---- Roost: horizontal pull toward the roost axis makes the flock sweep in loops ----
    fx -= p.roostPull * px[i];
    fz -= p.roostPull * pz[i];

    // ---- Altitude: spring toward roostHeight plus damping of vertical speed. Strong
    // vertical damping is what flattens the flock into wide, thin sheets. ----
    fy += p.altitudePull * (p.roostHeight - py[i]) - p.altitudeDamping * vy[i];

    // ---- Safety net: strong spring once far from the roost ----
    const float rx = -px[i], ry = p.roostHeight - py[i], rz = -pz[i];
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
        const float r = 1.5f * loopRadius(p);
        tx = std::cos(a) * r;
        ty = p.roostHeight + 40.0f;
        tz = std::sin(a) * r;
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
