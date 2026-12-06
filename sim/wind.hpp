#pragma once

#include <array>
#include <cmath>
#include <cstdint>
#include <random>

// Divergence-free "curl noise" wind.
//
// We build a vector potential psi = (psi_x, psi_y, psi_z), each component a sum of a few
// random travelling sine waves, and return wind = curl(psi). The divergence of a curl is
// always zero, so the wind swirls and never creates spots where air (and birds) pile up.
// Sine waves have exact derivatives, so no finite differences are needed.
class Wind {
public:
    explicit Wind(std::uint32_t seed) {
        std::mt19937 rng(seed);
        std::normal_distribution<float> gauss(0.0f, 1.0f);
        std::uniform_real_distribution<float> uni(0.0f, 1.0f);
        for (auto& component : waves_) {
            for (Wave& w : component) {
                // Random direction: normalized Gaussian vector is uniform on the sphere.
                float x = gauss(rng), y = gauss(rng), z = gauss(rng);
                const float len = std::sqrt(x * x + y * y + z * z) + 1e-6f;
                w = {x / len, y / len, z / len, 0.5f + uni(rng), kTwoPi * uni(rng)};
            }
        }
    }

    // Wind at point (x, y, z) and time t. `scale` is the wavelength in world units
    // (bigger = broader swirls). The result has magnitude around 1.
    void sample(float x, float y, float z, float t, float scale, float& wx, float& wy,
                float& wz) const {
        const float k = kTwoPi / scale;
        float g[3][3] = {}; // g[a] = gradient of psi_a
        for (int a = 0; a < 3; ++a) {
            for (const Wave& w : waves_[a]) {
                // d/dp sin(k * dir.p + phase(t)) = cos(...) * k * dir
                const float c = std::cos(k * (w.dx * x + w.dy * y + w.dz * z) + w.speed * t + w.phase);
                g[a][0] += c * w.dx;
                g[a][1] += c * w.dy;
                g[a][2] += c * w.dz;
            }
        }
        // curl(psi) = (dpsi_z/dy - dpsi_y/dz, dpsi_x/dz - dpsi_z/dx, dpsi_y/dx - dpsi_x/dy)
        // (the common factor k is dropped so magnitude doesn't depend on scale)
        constexpr float kNorm = 1.0f / kWaves;
        wx = (g[2][1] - g[1][2]) * kNorm;
        wy = (g[0][2] - g[2][0]) * kNorm;
        wz = (g[1][0] - g[0][1]) * kNorm;
    }

private:
    static constexpr int kWaves = 3; // waves per potential component
    static constexpr float kTwoPi = 6.28318530718f;

    struct Wave {
        float dx, dy, dz; // unit direction of travel
        float speed;      // how fast the wave's phase changes with time
        float phase;
    };
    std::array<std::array<Wave, kWaves>, 3> waves_{};
};
