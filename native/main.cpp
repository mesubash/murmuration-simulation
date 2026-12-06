#include <algorithm>
#include <cstdlib>

#include "flock.hpp"
#include "raylib.h"

int main(int argc, char** argv) {
    const int count = argc > 1 ? std::atoi(argv[1]) : 1000;
    constexpr float kDt = 1.0f / 60.0f; // fixed simulation step, independent of frame rate

    SetConfigFlags(FLAG_MSAA_4X_HINT | FLAG_WINDOW_RESIZABLE);
    InitWindow(1280, 720, "Murmuration");
    SetTargetFPS(60);

    // Density-scaled defaults: more birds get proportionally more space.
    Flock flock(count, 42, defaultParams(count));

    Camera3D camera{};
    camera.position = {0.0f, 0.6f * flock.params.bounds, 2.6f * flock.params.bounds};
    camera.target = {0.0f, 0.0f, 0.0f};
    camera.up = {0.0f, 1.0f, 0.0f};
    camera.fovy = 45.0f;
    camera.projection = CAMERA_PERSPECTIVE;

    float accumulator = 0.0f;
    bool paused = false;

    while (!WindowShouldClose()) {
        // ---- Input ----
        if (IsKeyPressed(KEY_SPACE)) paused = !paused;
        if (IsKeyPressed(KEY_R)) {
            // New random flock, same (possibly tuned) parameters.
            const auto seed = static_cast<std::uint32_t>(GetRandomValue(0, 1'000'000));
            flock = Flock(count, seed, flock.params);
        }
        UpdateCamera(&camera, CAMERA_ORBITAL);

        // ---- Simulation: fixed timestep ----
        if (!paused) {
            // Cap the backlog so a long stall (e.g. dragging the window) doesn't trigger
            // hundreds of catch-up steps (the "spiral of death").
            accumulator = std::min(accumulator + GetFrameTime(), 0.25f);
            while (accumulator >= kDt) {
                flock.step(kDt);
                accumulator -= kDt;
            }
        }

        // ---- Render ----
        BeginDrawing();
        ClearBackground({18, 18, 28, 255});
        BeginMode3D(camera);
        DrawSphereWires({0, 0, 0}, flock.params.bounds, 12, 12, Fade(SKYBLUE, 0.15f));
        for (int i = 0; i < flock.size(); ++i) {
            // Each bird is a short streak pointing backwards along its velocity.
            const Vector3 head{flock.px[i], flock.py[i], flock.pz[i]};
            const Vector3 tail{head.x - flock.vx[i] * 0.15f, head.y - flock.vy[i] * 0.15f,
                               head.z - flock.vz[i] * 0.15f};
            DrawLine3D(head, tail, RAYWHITE);
        }
        EndMode3D();
        DrawFPS(10, 10);
        DrawText(TextFormat("%d birds   SPACE pause   R reset", flock.size()), 10, 34, 20,
                 LIGHTGRAY);
        EndDrawing();
    }

    CloseWindow();
    return 0;
}
