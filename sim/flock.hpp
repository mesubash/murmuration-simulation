#pragma once

#include <cmath>
#include <cstdint>
#include <vector>

#include "grid.hpp"
#include "wind.hpp"

// Every tunable number lives here. Default member initializers are the starting values.
struct Params {
    // Flocking rules.
    float separation = 2.0f;
    float alignment = 2.0f;
    float cohesion = 1.0f;
    float neighbors = 7.0f; // topological: each bird follows its k nearest (stored as float for UIs)
    float sepRadius = 1.5f; // neighbors closer than this push each other away

    // Limits.
    float minSpeed = 4.0f; // birds can't hover
    float maxSpeed = 10.0f;
    float maxForce = 30.0f; // max steering acceleration

    // Roost: the home area the flock circles above.
    float roostHeight = 60.0f; // height of the roost centre above the ground (y = 0)
    float roostPull = 0.12f;   // weak spring toward the roost centre
    float bounds = 50.0f;      // beyond this distance from the roost a strong spring kicks in
    float boundsStiffness = 2.0f;
    float groundMargin = 15.0f; // birds below this height are pushed up
    float groundAvoid = 3.0f;

    // Predator.
    float predatorOn = 1.0f; // 0 = off, 1 = on (a float so every param is a slider)
    float predatorSpeed = 16.0f;
    float fleeRadius = 12.0f;
    float flee = 40.0f;

    // Wind.
    float wind = 3.0f;       // strength
    float windScale = 60.0f; // wavelength of the swirls (world units)
    float windSpeed = 0.3f;  // how fast the wind pattern changes
};

// Name and valid range for every tunable, so the native and web UIs can be generated
// from one list instead of hard-coding each slider.
struct ParamInfo {
    const char* name;
    float Params::*field; // pointer-to-member: which field of Params this entry edits
    float min, max;
};

inline constexpr ParamInfo kParamInfo[] = {
    {"separation", &Params::separation, 0.0f, 6.0f},
    {"alignment", &Params::alignment, 0.0f, 5.0f},
    {"cohesion", &Params::cohesion, 0.0f, 5.0f},
    {"neighbors", &Params::neighbors, 1.0f, 16.0f},
    {"sepRadius", &Params::sepRadius, 0.2f, 5.0f},
    {"minSpeed", &Params::minSpeed, 0.0f, 10.0f},
    {"maxSpeed", &Params::maxSpeed, 2.0f, 25.0f},
    {"maxForce", &Params::maxForce, 1.0f, 100.0f},
    {"roostHeight", &Params::roostHeight, 20.0f, 300.0f},
    {"roostPull", &Params::roostPull, 0.0f, 0.5f},
    {"bounds", &Params::bounds, 10.0f, 400.0f},
    {"boundsStiffness", &Params::boundsStiffness, 0.0f, 10.0f},
    {"groundMargin", &Params::groundMargin, 0.0f, 50.0f},
    {"groundAvoid", &Params::groundAvoid, 0.0f, 20.0f},
    {"predatorOn", &Params::predatorOn, 0.0f, 1.0f},
    {"predatorSpeed", &Params::predatorSpeed, 5.0f, 40.0f},
    {"fleeRadius", &Params::fleeRadius, 1.0f, 40.0f},
    {"flee", &Params::flee, 0.0f, 150.0f},
    {"wind", &Params::wind, 0.0f, 15.0f},
    {"windScale", &Params::windScale, 5.0f, 300.0f},
    {"windSpeed", &Params::windSpeed, 0.0f, 3.0f},
};
inline constexpr int kParamCount = static_cast<int>(sizeof(kParamInfo) / sizeof(kParamInfo[0]));

// Defaults scaled so bird density stays constant as the count grows.
inline Params defaultParams(int count) {
    Params p;
    const float scale = std::cbrt(static_cast<float>(count) / 1000.0f);
    p.bounds *= scale;
    p.roostHeight *= scale;
    return p;
}

struct Predator {
    float x = 0, y = 0, z = 0;
    float vx = 0, vy = 0, vz = 0;
};

// The whole flock, stored as Struct-of-Arrays: bird i is (px[i], py[i], pz[i]) etc.
struct Flock {
    static constexpr int kMaxNeighbors = 16;

    Flock(int count, std::uint32_t seed, const Params& params = {});

    // Advance the simulation by dt seconds (call with a fixed dt).
    void step(float dt);

    int size() const { return static_cast<int>(px.size()); }

    Params params;
    std::vector<float> px, py, pz; // positions
    std::vector<float> vx, vy, vz; // velocities
    std::vector<float> ax, ay, az; // accelerations computed in the last step
    std::vector<float> crowding;   // distance to the k-th nearest neighbor (small = dense)
    Predator predator;
    float time = 0.0f; // simulated seconds

private:
    void accelerate(int i); // phase 1 for one bird
    void movePredator(float dt);
    void reorderByCell(); // permute bird arrays into grid-cell order (cache locality)

    Grid grid_;
    Wind wind_;
    float centerX_ = 0, centerY_ = 0, centerZ_ = 0; // flock centroid, the predator's target
    std::vector<float> scratch_; // reused buffer for reorderByCell()
    int steps_ = 0;              // steps taken, to schedule reorders
};
