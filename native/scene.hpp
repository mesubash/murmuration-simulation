#pragma once
// The scene around the flock: dusk sky, sun glow, layered hills and the observer camera.
// Shared by the viewer and the capture tool.
#include <algorithm>
#include <cmath>

#include "flock.hpp"
#include "raylib.h"
#include "raymath.h"

namespace scene {

// Dusk palette, picked from real murmuration photos: deep blue overhead, mauve, then a
// warm orange band at the horizon.
constexpr Color kSkyTop{34, 40, 78, 255};
constexpr Color kSkyMid{150, 110, 140, 255};
constexpr Color kSkyHorizon{240, 150, 105, 255};
constexpr Color kLand{12, 10, 14, 255};

// Sky gradient in two bands, plus a soft sun glow sitting just below the horizon.
inline void drawBackdrop(int w, int h) {
    const int mid = static_cast<int>(h * 0.55f);
    DrawRectangleGradientV(0, 0, w, mid, kSkyTop, kSkyMid);
    DrawRectangleGradientV(0, mid, w, h - mid, kSkyMid, kSkyHorizon);
    // Additive glow: a big faint warm disc centred under the skyline.
    BeginBlendMode(BLEND_ADDITIVE);
    DrawCircleGradient({w * 0.62f, h * 0.95f}, h * 0.75f, {70, 40, 20, 255}, {0, 0, 0, 0});
    DrawCircleGradient({w * 0.62f, h * 0.95f}, h * 0.25f, {90, 60, 30, 255}, {0, 0, 0, 0});
    EndBlendMode();
}

// One layer of rolling hills: a sum of sines gives a soft, natural skyline.
inline void drawHillLayer(int w, int h, float base, float amp, float freq, float phase, Color c) {
    for (int x = 0; x < w; x += 2) {
        const float fx = static_cast<float>(x);
        const float y = base - amp * (std::sin(fx * freq + phase) + 0.45f * std::sin(fx * freq * 3.1f + phase * 2.0f));
        DrawRectangle(x, static_cast<int>(y), 2, h - static_cast<int>(y), c);
    }
}

// Far hills in hazy mauve, near hills almost black: aerial perspective gives depth.
inline void drawHills(int w, int h) {
    const float s = h / 720.0f; // keep shapes the same at any resolution
    drawHillLayer(w, h, h * 0.885f, 22.0f * s, 0.0022f / s, 0.7f, {96, 62, 78, 255});
    drawHillLayer(w, h, h * 0.905f, 16.0f * s, 0.0031f / s, 2.1f, {48, 30, 42, 255});
    drawHillLayer(w, h, h * 0.935f, 12.0f * s, 0.0045f / s, 4.2f, kLand);
}

// Ground observer that turns their head to follow the flock (smoothed centroid).
struct Observer {
    Camera3D camera{};
    Vector3 look{};
    bool initialized = false;

    void follow(const Flock& f, float dt) {
        Vector3 c{0, 0, 0};
        for (int i = 0; i < f.size(); ++i) {
            c.x += f.px[i];
            c.y += f.py[i];
            c.z += f.pz[i];
        }
        c = Vector3Scale(c, 1.0f / static_cast<float>(std::max(1, f.size())));
        if (!initialized) {
            look = c;
            camera.position = {0.0f, 1.7f, -250.0f}; // standing in a field 250 m from the roost
            camera.up = {0.0f, 1.0f, 0.0f};
            camera.fovy = 55.0f;
            camera.projection = CAMERA_PERSPECTIVE;
            initialized = true;
        }
        look = Vector3Lerp(look, c, std::min(1.0f, dt * 0.8f)); // lazy head turn
        camera.target = look;
    }
};

} // namespace scene
