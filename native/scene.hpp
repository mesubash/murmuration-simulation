#pragma once
// The scene around the flock: dusk sky, sun glow, layered hills and the camera views.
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

// Three ways to watch the flock, all zoomable with the mouse wheel:
//   Ground  - a person standing in a field 250 m away; the wheel works like binoculars.
//   Orbit   - circle the whole flock; drag to rotate, wheel to move in and out.
//   CloseUp - ride along inside the flock next to a few birds; drag and wheel as Orbit.
enum class View { Ground, Orbit, CloseUp };
inline constexpr const char* kViewNames[] = {"ground", "orbit", "close-up"};

struct CameraRig {
    View view = View::Ground;
    Camera3D camera{};
    Vector3 center{};    // smoothed flock centroid
    Vector3 closeLook{}; // point the close-up camera rides along with
    float groundFov = 55.0f;
    float yaw = 3.4f, pitch = 0.25f; // orbit / close-up direction (radians)
    float orbitDistance = 320.0f, closeDistance = 18.0f;
    bool initialized = false;

    void update(const Flock& f, float dt) {
        Vector3 c{0, 0, 0};
        for (int i = 0; i < f.size(); ++i) c = Vector3Add(c, {f.px[i], f.py[i], f.pz[i]});
        c = Vector3Scale(c, 1.0f / static_cast<float>(std::max(1, f.size())));
        if (!initialized) {
            center = closeLook = c;
            camera.up = {0.0f, 1.0f, 0.0f};
            camera.projection = CAMERA_PERSPECTIVE;
            initialized = true;
        }
        center = Vector3Lerp(center, c, std::min(1.0f, dt * 0.8f)); // lazy head turn

        // Close-up target: drift toward the nearest bird and move with it, so the camera
        // stays among birds instead of in the (often empty) middle of the flock.
        int nearest = 0;
        float best = 1e30f;
        for (int i = 0; i < f.size(); ++i) {
            const float d = Vector3DistanceSqr(closeLook, {f.px[i], f.py[i], f.pz[i]});
            if (d < best) best = d, nearest = i;
        }
        const Vector3 bird{f.px[nearest], f.py[nearest], f.pz[nearest]};
        closeLook = Vector3Lerp(closeLook, bird, std::min(1.0f, dt * 3.0f));
        closeLook = Vector3Add(closeLook, Vector3Scale({f.vx[nearest], f.vy[nearest], f.vz[nearest]}, dt));

        // Mouse: wheel zooms, left-drag rotates (orbit and close-up).
        const float wheel = GetMouseWheelMove();
        if (IsMouseButtonDown(MOUSE_BUTTON_LEFT)) {
            const Vector2 d = GetMouseDelta();
            yaw -= d.x * 0.005f;
            pitch = std::clamp(pitch + d.y * 0.005f, -1.4f, 1.4f);
        }
        switch (view) {
        case View::Ground:
            groundFov = std::clamp(groundFov * std::pow(0.9f, wheel), 5.0f, 80.0f);
            camera.position = {0.0f, 1.7f, -250.0f};
            camera.target = center;
            camera.fovy = groundFov;
            break;
        case View::Orbit:
            orbitDistance = std::clamp(orbitDistance * std::pow(0.9f, wheel), 30.0f, 1500.0f);
            place(center, orbitDistance);
            break;
        case View::CloseUp:
            closeDistance = std::clamp(closeDistance * std::pow(0.9f, wheel), 3.0f, 120.0f);
            place(closeLook, closeDistance);
            break;
        }
    }

private:
    // Put the camera on a sphere around `target`, never below the ground.
    void place(Vector3 target, float distance) {
        const Vector3 dir{std::cos(pitch) * std::sin(yaw), std::sin(pitch), std::cos(pitch) * std::cos(yaw)};
        camera.target = target;
        camera.position = Vector3Add(target, Vector3Scale(dir, distance));
        camera.position.y = std::max(camera.position.y, 1.0f);
        camera.fovy = 55.0f;
    }
};

} // namespace scene
