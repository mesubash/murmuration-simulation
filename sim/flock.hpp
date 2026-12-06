#pragma once

#include <cstdint>
#include <vector>

// Every tunable number lives here. Default member initializers are the starting values.
struct Params {
    // Rule weights: how strongly each rule steers.
    float separation = 1.5f;
    float alignment = 1.0f;
    float cohesion = 1.0f;

    // Distances (world units ~ metres).
    float radius = 5.0f;    // birds closer than this are neighbors
    float sepRadius = 1.5f; // neighbors closer than this push each other away

    // Limits.
    float minSpeed = 3.0f;  // birds can't hover, so they must turn instead of stopping
    float maxSpeed = 8.0f;
    float maxForce = 20.0f; // max steering acceleration

    // World.
    float bounds = 30.0f;         // radius of the soft boundary sphere around the origin
    float boundsStiffness = 2.0f; // spring strength pulling escapees back
};

// The whole flock, stored as Struct-of-Arrays: bird i is (px[i], py[i], pz[i]) etc.
// SoA keeps each attribute contiguous in memory: cache-friendly, easy to vectorize,
// and later handed to JavaScript as one buffer without copying.
struct Flock {
    Flock(int count, std::uint32_t seed, const Params& params = {});

    // Advance the simulation by dt seconds (call with a fixed dt).
    void step(float dt);

    int size() const { return static_cast<int>(px.size()); }

    Params params;
    std::vector<float> px, py, pz; // positions
    std::vector<float> vx, vy, vz; // velocities
    std::vector<float> ax, ay, az; // accelerations computed in the last step
};
