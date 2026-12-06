#pragma once

#include <cmath>
#include <cstdint>
#include <vector>

#include "grid.hpp"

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
    float minSpeed = 3.0f; // birds can't hover
    float maxSpeed = 8.0f;
    float maxForce = 20.0f; // max steering acceleration

    // World.
    float bounds = 30.0f;         // radius of the soft boundary sphere around the origin
    float boundsStiffness = 2.0f; // spring strength pulling escapees back
};

// Defaults scaled so bird density stays constant as the count grows.
inline Params defaultParams(int count) {
    Params p;
    p.bounds = 30.0f * std::cbrt(static_cast<float>(count) / 1000.0f);
    return p;
}

// The whole flock, stored as Struct-of-Arrays: bird i is (px[i], py[i], pz[i]) etc.
struct Flock {
    Flock(int count, std::uint32_t seed, const Params& params = {});

    // Advance the simulation by dt seconds (call with a fixed dt).
    void step(float dt);

    int size() const { return static_cast<int>(px.size()); }

    Params params;
    std::vector<float> px, py, pz; // positions
    std::vector<float> vx, vy, vz; // velocities
    std::vector<float> ax, ay, az; // accelerations computed in the last step

private:
    Grid grid_;
};
