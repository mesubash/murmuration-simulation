#include "flock.hpp"

#include <algorithm>
#include <cmath>
#include <random>

namespace {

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

Flock::Flock(int count, std::uint32_t seed, const Params& p) : params(p) {
    for (auto* v : {&px, &py, &pz, &vx, &vy, &vz, &ax, &ay, &az}) v->assign(count, 0.0f);

    // Seeded RNG: the same seed always produces the same flock.
    std::mt19937 rng(seed);
    std::uniform_real_distribution<float> uni(-1.0f, 1.0f);

    // Random positions in a cube half the size of the boundary, random headings.
    const float spawn = params.bounds * 0.5f;
    for (int i = 0; i < count; ++i) {
        px[i] = uni(rng) * spawn;
        py[i] = uni(rng) * spawn;
        pz[i] = uni(rng) * spawn;
        vx[i] = uni(rng);
        vy[i] = uni(rng);
        vz[i] = uni(rng);
        clampLength(vx[i], vy[i], vz[i], params.minSpeed, params.maxSpeed);
    }
}

void Flock::step(float dt) {
    const int n = size();
    const Params& p = params;
    const float r2 = p.radius * p.radius;
    const float sep2 = p.sepRadius * p.sepRadius;

    // Bucket birds into cells as wide as the neighbor radius, so each bird only has to
    // check the 3x3x3 block of cells around it instead of the whole flock.
    grid_.build(px.data(), py.data(), pz.data(), n, p.radius);

    // ---- Phase 1: accelerations from the CURRENT state (no bird moves yet) ----
    // Computing everything before moving anyone keeps the result independent of array order.
    for (int i = 0; i < n; ++i) {
        float cx = 0, cy = 0, cz = 0;    // sum of neighbor positions  (cohesion)
        float alx = 0, aly = 0, alz = 0; // sum of neighbor velocities (alignment)
        float sx = 0, sy = 0, sz = 0;    // separation push
        int neighbors = 0;

        grid_.forEachNear(px[i], py[i], pz[i], [&](int j) {
            if (j == i) return;
            const float dx = px[j] - px[i];
            const float dy = py[j] - py[i];
            const float dz = pz[j] - pz[i];
            const float d2 = dx * dx + dy * dy + dz * dz; // squared distance: no sqrt needed
            if (d2 > r2) return;

            ++neighbors;
            cx += px[j];
            cy += py[j];
            cz += pz[j];
            alx += vx[j];
            aly += vy[j];
            alz += vz[j];
            // Push away along -d with magnitude 1/|d|: (d / |d|) * (1 / |d|) = d / |d|^2.
            // The d2 > 1e-8 guard avoids dividing by zero when two birds overlap exactly.
            if (d2 < sep2 && d2 > 1e-8f) {
                sx -= dx / d2;
                sy -= dy / d2;
                sz -= dz / d2;
            }
        });

        float fx = 0, fy = 0, fz = 0;
        if (neighbors > 0) {
            const float inv = 1.0f / static_cast<float>(neighbors);
            // cohesion:  toward the neighbors' centre       (avgPos - myPos)
            // alignment: toward the neighbors' mean heading (avgVel - myVel)
            fx += p.cohesion * (cx * inv - px[i]) + p.alignment * (alx * inv - vx[i]) +
                  p.separation * sx;
            fy += p.cohesion * (cy * inv - py[i]) + p.alignment * (aly * inv - vy[i]) +
                  p.separation * sy;
            fz += p.cohesion * (cz * inv - pz[i]) + p.alignment * (alz * inv - vz[i]) +
                  p.separation * sz;
        }

        // Soft boundary: a spring that only acts outside the sphere, so the flock bends
        // back smoothly instead of bouncing off a hard wall.
        const float d = std::sqrt(px[i] * px[i] + py[i] * py[i] + pz[i] * pz[i]);
        if (d > p.bounds) {
            const float k = p.boundsStiffness * (d - p.bounds) / d;
            fx -= px[i] * k;
            fy -= py[i] * k;
            fz -= pz[i] * k;
        }

        clampLength(fx, fy, fz, 0.0f, p.maxForce);
        ax[i] = fx;
        ay[i] = fy;
        az[i] = fz;
    }

    // ---- Phase 2: integrate (semi-implicit Euler: velocity first, then position) ----
    for (int i = 0; i < n; ++i) {
        vx[i] += ax[i] * dt;
        vy[i] += ay[i] * dt;
        vz[i] += az[i] * dt;
        clampLength(vx[i], vy[i], vz[i], p.minSpeed, p.maxSpeed);
        px[i] += vx[i] * dt;
        py[i] += vy[i] * dt;
        pz[i] += vz[i] * dt;
    }
}
