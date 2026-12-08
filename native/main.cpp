#include <algorithm>
#include <cmath>
#include <cstdio>
#include <cstdlib>

#include "flock.hpp"
#include "presets.hpp"
#include "raylib.h"
#include "rlgl.h"
#include "scene.hpp"
#include "starlings.hpp"

namespace {

constexpr float kDt = 1.0f / 60.0f;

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
    const int count = argc > 1 ? std::atoi(argv[1]) : 20000;

    SetConfigFlags(FLAG_MSAA_4X_HINT | FLAG_WINDOW_RESIZABLE);
    InitWindow(1280, 720, "Murmuration");
    SetTargetFPS(60);

    Flock flock(count, 42, defaultParams(count));
    starlings::Renderer birds;
    birds.load();

    scene::CameraRig rig;

    float accumulator = 0.0f;
    bool paused = false, panel = true;
    int selected = 0;
    int preset = 0;

    while (!WindowShouldClose()) {
        // ---- Input ----
        if (IsKeyPressed(KEY_SPACE)) paused = !paused;
        if (IsKeyPressed(KEY_ONE)) rig.view = scene::View::Ground;
        if (IsKeyPressed(KEY_TWO)) rig.view = scene::View::Orbit;
        if (IsKeyPressed(KEY_THREE)) rig.view = scene::View::CloseUp;
        if (IsKeyPressed(KEY_C)) rig.view = static_cast<scene::View>((static_cast<int>(rig.view) + 1) % 3);
        if (IsKeyPressed(KEY_TAB)) panel = !panel;
        if (IsKeyPressed(KEY_P)) printParams(flock.params);
        // [ and ] step through the presets.
        const int presetStep = static_cast<int>(IsKeyPressed(KEY_RIGHT_BRACKET)) - static_cast<int>(IsKeyPressed(KEY_LEFT_BRACKET));
        if (presetStep != 0) {
            preset = (preset + presetStep + kPresetCount) % kPresetCount;
            flock.params = presetParams(preset, count);
        }
        if (IsKeyPressed(KEY_R)) {
            const auto seed = static_cast<std::uint32_t>(GetRandomValue(0, 1'000'000));
            flock = Flock(count, seed, flock.params);
            rig.initialized = false; // re-centre on the new flock
        }
        if (panel) updatePanel(flock.params, selected);
        rig.update(flock, GetFrameTime());
        const Camera3D& camera = rig.camera;

        // ---- Simulation: fixed timestep ----
        if (!paused) {
            accumulator = std::min(accumulator + GetFrameTime(), 0.25f);
            while (accumulator >= kDt) {
                flock.step(kDt);
                accumulator -= kDt;
            }
        }

        // ---- Render ----
        const int w = GetScreenWidth(), h = GetScreenHeight();
        BeginDrawing();
        scene::drawBackdrop(w, h);
        BeginMode3D(camera);
        rlDisableBackfaceCulling(); // wings are single-sided triangles
        birds.draw(flock, camera, static_cast<float>(h));
        birds.drawPredator(flock);
        rlEnableBackfaceCulling();
        EndMode3D();
        scene::drawHills(w, h);

        DrawFPS(14, 12);
        DrawText(TextFormat("%d birds   view: %s   1/2/3 or C views  wheel zoom  drag rotate   "
                            "SPACE pause  R reset  TAB panel  P print",
                            flock.size(), scene::kViewNames[static_cast<int>(rig.view)]),
                 14, 38, 16, RAYWHITE);
        DrawText(TextFormat("preset: %s   ([ ] to change)", kPresets[preset].name), 14, h - 28, 16, RAYWHITE);
        if (panel) drawPanel(flock.params, selected);
        EndDrawing();
    }

    CloseWindow();
    return 0;
}
