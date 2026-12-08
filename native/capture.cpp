// Offscreen video capture: renders the flock exactly like the viewer, without a visible
// window, and pipes the frames to ffmpeg. Frame rate stays perfect however slow it renders.
//
//   capture out.mp4 [birds=20000] [start=30] [seconds=10] [preset=default] [view=ground]
//                   [width=1280] [height=720]
//
// `start` simulates that many seconds before recording, so the flock has formed.
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <string>

#include "presets.hpp"
#include "raylib.h"
#include "rlgl.h"
#include "scene.hpp"
#include "starlings.hpp"

int main(int argc, char** argv) {
    if (argc < 2) {
        std::fprintf(stderr, "usage: capture out.mp4 [birds=N] [start=S] [seconds=S] [preset=NAME] "
                             "[view=ground|orbit|close-up] [width=W] [height=H]\n");
        return 1;
    }
    int birds = 20000, width = 1280, height = 720;
    float start = 30.0f, seconds = 10.0f;
    std::string preset = "default", view = "ground";
    for (int a = 2; a < argc; ++a) {
        const char* eq = std::strchr(argv[a], '=');
        if (!eq) continue;
        const std::string key(argv[a], static_cast<size_t>(eq - argv[a])), value(eq + 1);
        if (key == "birds") birds = std::atoi(value.c_str());
        else if (key == "start") start = std::strtof(value.c_str(), nullptr);
        else if (key == "seconds") seconds = std::strtof(value.c_str(), nullptr);
        else if (key == "preset") preset = value;
        else if (key == "view") view = value;
        else if (key == "width") width = std::atoi(value.c_str());
        else if (key == "height") height = std::atoi(value.c_str());
        else std::fprintf(stderr, "ignoring unknown option %s\n", key.c_str());
    }

    int presetIndex = -1;
    for (int i = 0; i < kPresetCount; ++i)
        if (preset == kPresets[i].name) presetIndex = i;
    if (presetIndex < 0) {
        std::fprintf(stderr, "unknown preset '%s'; available:", preset.c_str());
        for (const Preset& p : kPresets) std::fprintf(stderr, " '%s'", p.name);
        std::fputc('\n', stderr);
        return 1;
    }

    SetTraceLogLevel(LOG_WARNING);
    SetConfigFlags(FLAG_WINDOW_HIDDEN);
    InitWindow(320, 180, "capture");
    // Render at 2x and let ffmpeg downscale: cheap, high-quality anti-aliasing.
    RenderTexture2D target = LoadRenderTexture(width * 2, height * 2);
    starlings::Renderer renderer;
    renderer.load();

    scene::CameraRig rig;
    for (int v = 0; v < 3; ++v)
        if (view == scene::kViewNames[v]) rig.view = static_cast<scene::View>(v);

    const std::string command = "ffmpeg -y -loglevel error -f rawvideo -pix_fmt rgba -s " +
                                std::to_string(width * 2) + "x" + std::to_string(height * 2) +
                                " -r 30 -i - -vf vflip,scale=" + std::to_string(width) + ":" +
                                std::to_string(height) + ":flags=lanczos -c:v libx264 -pix_fmt yuv420p -crf 18 \"" +
                                argv[1] + "\"";
    FILE* ffmpeg = popen(command.c_str(), "w");
    if (!ffmpeg) {
        std::fprintf(stderr, "could not start ffmpeg (is it installed?)\n");
        return 1;
    }

    Flock flock(birds, 42, presetParams(presetIndex, birds));
    constexpr float kDt = 1.0f / 60.0f; // two simulation steps per 30 fps video frame
    while (flock.time < start) {
        flock.step(kDt);
        rig.update(flock, kDt);
    }
    const int frames = static_cast<int>(seconds * 30.0f);
    for (int frame = 0; frame < frames; ++frame) {
        for (int s = 0; s < 2; ++s) {
            flock.step(kDt);
            rig.update(flock, kDt);
        }
        BeginTextureMode(target);
        scene::drawBackdrop(width * 2, height * 2);
        BeginMode3D(rig.camera);
        rlDisableBackfaceCulling();
        renderer.draw(flock, rig.camera, static_cast<float>(height * 2));
        renderer.drawPredator(flock);
        rlEnableBackfaceCulling();
        EndMode3D();
        scene::drawHills(width * 2, height * 2);
        EndTextureMode();

        Image image = LoadImageFromTexture(target.texture);
        std::fwrite(image.data, 4, static_cast<size_t>(image.width) * image.height, ffmpeg);
        UnloadImage(image);
        std::fprintf(stderr, "\rframe %d/%d", frame + 1, frames);
    }
    std::fputc('\n', stderr);
    CloseWindow();
    return pclose(ffmpeg) == 0 ? 0 : 1;
}
