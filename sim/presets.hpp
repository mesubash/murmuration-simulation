#pragma once

#include "flock.hpp"

// Named looks. Each preset starts from defaultParams(count) and changes a few values.
// Make new ones by tuning live in the viewer, pressing P, and pasting the lines you changed.
struct Preset {
    const char* name;
    void (*apply)(Params& p); // captureless lambdas convert to plain function pointers
};

inline constexpr Preset kPresets[] = {
    {"default", [](Params&) {}},
    {"calm evening",
     [](Params& p) {
         p.predatorOn = 0.0f;
         p.wind = 0.8f;
         p.windSpeed = 0.1f;
     }},
    {"falcon attack",
     [](Params& p) {
         p.predatorSpeed = 26.0f;
         p.fleeRadius = 30.0f;
         p.flee = 90.0f;
     }},
    {"dense flock",
     [](Params& p) {
         p.cohesion = 2.5f;
         p.sepRadius = 1.3f;
         p.predatorOn = 0.0f;
     }},
    {"wide loops",
     [](Params& p) {
         p.roostPull = 0.004f; // loop radius = cruiseSpeed / sqrt(roostPull) ~ 190 m
         p.cruiseSpeed = 12.0f;
     }},
    {"windy",
     [](Params& p) {
         p.wind = 3.5f;
         p.windScale = 90.0f;
         p.windSpeed = 0.5f;
     }},
};
inline constexpr int kPresetCount = static_cast<int>(sizeof(kPresets) / sizeof(kPresets[0]));

// Defaults for `count` birds with preset `index` applied on top.
inline Params presetParams(int index, int count) {
    Params p = defaultParams(count);
    if (index >= 0 && index < kPresetCount) kPresets[index].apply(p);
    return p;
}
