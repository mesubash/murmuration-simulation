#include <algorithm>
#include <cmath>
#include <cstdio>
#include <cstdlib>

#include "flock.hpp"
#include "raylib.h"
#include "raymath.h"
#include "rlgl.h"

namespace {

constexpr float kDt = 1.0f / 60.0f;

// Dusk palette, picked from the reference photo.
constexpr Color kSkyTop{38, 44, 84, 255};
constexpr Color kSkyBottom{236, 146, 110, 255};
constexpr Color kGround{16, 14, 20, 255};
constexpr Color kBirdDense{10, 8, 14, 255};
constexpr Color kBirdSparse{80, 66, 88, 255};

Color mix(Color a, Color b, float t) {
    auto lerp = [t](unsigned char x, unsigned char y) {
        return static_cast<unsigned char>(static_cast<float>(x) + (static_cast<float>(y) - static_cast<float>(x)) * t);
    };
    return {lerp(a.r, b.r), lerp(a.g, b.g), lerp(a.b, b.b), 255};
}

// Draw every bird as a small triangle pointing along its velocity, banked into turns
// and shaded darker where the flock is dense.
void drawBirds(const Flock& f) {
    constexpr float kLength = 0.6f, kSpan = 0.5f, kBank = 0.06f;
    rlDisableBackfaceCulling(); // a flat triangle must be visible from both sides
    for (int i = 0; i < f.size(); ++i) {
        const Vector3 pos{f.px[i], f.py[i], f.pz[i]};
        const Vector3 fwd = Vector3Normalize({f.vx[i], f.vy[i], f.vz[i]});
        Vector3 right = Vector3CrossProduct(fwd, {0.0f, 1.0f, 0.0f});
        if (Vector3LengthSqr(right) < 1e-6f) right = {1.0f, 0.0f, 0.0f}; // flying straight up
        right = Vector3Normalize(right);
        const Vector3 up = Vector3CrossProduct(right, fwd);

        // Bank: roll the wings by the sideways part of the acceleration (turning right
        // lowers the right wing).
        const float lateral = Vector3DotProduct({f.ax[i], f.ay[i], f.az[i]}, right);
        const float roll = std::clamp(-lateral * kBank, -1.2f, 1.2f);
        const Vector3 wing =
            Vector3Add(Vector3Scale(right, std::cos(roll)), Vector3Scale(up, std::sin(roll)));

        const Vector3 nose = Vector3Add(pos, Vector3Scale(fwd, kLength));
        const Vector3 tail = Vector3Subtract(pos, Vector3Scale(fwd, kLength * 0.5f));
        const Vector3 tipL = Vector3Subtract(tail, Vector3Scale(wing, kSpan));
        const Vector3 tipR = Vector3Add(tail, Vector3Scale(wing, kSpan));

        const float t = std::clamp((f.crowding[i] - 1.0f) / 3.0f, 0.0f, 1.0f);
        DrawTriangle3D(nose, tipL, tipR, mix(kBirdDense, kBirdSparse, t));
    }
    rlEnableBackfaceCulling();
}

// On-screen parameter list: UP/DOWN selects, LEFT/RIGHT changes the value.
void updatePanel(Params& p, int& selected) {
    if (IsKeyPressed(KEY_DOWN)) selected = (selected + 1) % kParamCount;
    if (IsKeyPressed(KEY_UP)) selected = (selected + kParamCount - 1) % kParamCount;
    const float dir = static_cast<float>(IsKeyDown(KEY_RIGHT)) - static_cast<float>(IsKeyDown(KEY_LEFT));
    if (dir != 0.0f) {
        const ParamInfo& info = kParamInfo[selected];
        float& value = p.*info.field;
        // Full range in ~4 seconds of holding the key.
        value = std::clamp(value + dir * (info.max - info.min) * 0.25f * GetFrameTime(), info.min, info.max);
    }
}

void drawPanel(const Params& p, int selected) {
    constexpr int kX = 14, kY = 70, kLine = 18;
    DrawRectangle(kX - 6, kY - 6, 250, kParamCount * kLine + 12, Fade(BLACK, 0.45f));
    for (int i = 0; i < kParamCount; ++i) {
        const ParamInfo& info = kParamInfo[i];
        const Color color = i == selected ? YELLOW : RAYWHITE;
        DrawText(info.name, kX, kY + i * kLine, 16, color);
        DrawText(TextFormat("%8.2f", p.*info.field), kX + 160, kY + i * kLine, 16, color);
    }
}

// Print current params as C++ so a good-looking setup can be pasted into a preset.
void printParams(const Params& p) {
    std::puts("// --- current params ---");
    for (const ParamInfo& info : kParamInfo) std::printf("p.%s = %.3ff;\n", info.name, p.*info.field);
    std::fflush(stdout);
}

} // namespace

int main(int argc, char** argv) {
    const int count = argc > 1 ? std::atoi(argv[1]) : 2000;

    SetConfigFlags(FLAG_MSAA_4X_HINT | FLAG_WINDOW_RESIZABLE);
    InitWindow(1280, 720, "Murmuration");
    SetTargetFPS(60);

    Flock flock(count, 42, defaultParams(count));

    Camera3D camera{};
    camera.position = {0.0f, 10.0f, 2.2f * flock.params.bounds + 40.0f};
    camera.target = {0.0f, flock.params.roostHeight, 0.0f};
    camera.up = {0.0f, 1.0f, 0.0f};
    camera.fovy = 50.0f;
    camera.projection = CAMERA_PERSPECTIVE;

    float accumulator = 0.0f;
    bool paused = false, orbit = true, panel = true;
    int selected = 0;

    while (!WindowShouldClose()) {
        // ---- Input ----
        if (IsKeyPressed(KEY_SPACE)) paused = !paused;
        if (IsKeyPressed(KEY_C)) orbit = !orbit;
        if (IsKeyPressed(KEY_TAB)) panel = !panel;
        if (IsKeyPressed(KEY_P)) printParams(flock.params);
        if (IsKeyPressed(KEY_R)) {
            const auto seed = static_cast<std::uint32_t>(GetRandomValue(0, 1'000'000));
            flock = Flock(count, seed, flock.params);
        }
        if (panel) updatePanel(flock.params, selected);
        if (orbit) UpdateCamera(&camera, CAMERA_ORBITAL);
        camera.target = {0.0f, flock.params.roostHeight, 0.0f};

        // ---- Simulation: fixed timestep ----
        if (!paused) {
            accumulator = std::min(accumulator + GetFrameTime(), 0.25f);
            while (accumulator >= kDt) {
                flock.step(kDt);
                accumulator -= kDt;
            }
        }

        // ---- Render ----
        BeginDrawing();
        DrawRectangleGradientV(0, 0, GetScreenWidth(), GetScreenHeight(), kSkyTop, kSkyBottom);
        BeginMode3D(camera);
        DrawPlane({0.0f, 0.0f, 0.0f}, {4000.0f, 4000.0f}, kGround);
        drawBirds(flock);
        if (flock.params.predatorOn > 0.5f) {
            const Predator& q = flock.predator;
            DrawSphere({q.x, q.y, q.z}, 0.9f, {60, 10, 10, 255});
        }
        EndMode3D();

        DrawFPS(14, 12);
        DrawText(TextFormat("%d birds   SPACE pause  R reset  C camera  TAB panel  P print  F12 screenshot",
                            flock.size()),
                 14, 38, 16, RAYWHITE);
        if (panel) drawPanel(flock.params, selected);
        EndDrawing();
    }

    CloseWindow();
    return 0;
}
