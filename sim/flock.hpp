#pragma once

#include <cmath>
#include <cstdint>
#include <vector>

#include "grid.hpp"
#include "wind.hpp"

// Every tunable number lives here. Default member initializers are the starting values.
// Units: metres and seconds. Real starlings fly ~10 m/s and keep ~1-2 m from neighbors.
struct Params {
    // Flocking: each bird reacts to its k nearest *visible* neighbors (topological).
    float separation = 3.0f;
    float alignment = 2.5f;
    float cohesion = 1.2f;
    float neighbors = 7.0f;   // k (stored as float so every param can be a slider)
    float sepRadius = 2.0f;   // neighbors closer than this push each other away
    float blindAngle = 90.0f; // degrees: cone behind a bird that it cannot see

    // Flight.
    float cruiseSpeed = 10.0f;  // birds relax back to this speed
    float speedControl = 1.0f;  // how fast they do it
    float minSpeed = 5.0f;      // birds can't hover
    float maxSpeed = 18.0f;
    float maxForce = 25.0f;     // max steering acceleration

    // Roost and altitude: the flock sweeps in wide loops over the roost at a fixed height.
    float roostHeight = 60.0f;    // preferred flight altitude above the ground (y = 0)
    float roostPull = 0.01f;      // horizontal spring toward the roost (loop radius ~ v/sqrt(k))
    float altitudePull = 0.3f;    // vertical spring toward roostHeight
    float altitudeDamping = 0.4f; // damps vertical motion: this is what flattens the flock
    float bounds = 250.0f;        // beyond this distance from the roost a strong spring kicks in
    float boundsStiffness = 1.0f;
    float groundMargin = 15.0f;   // birds below this height are pushed up
    float groundAvoid = 3.0f;

    // Predator.
    float predatorOn = 1.0f; // 0 = off, 1 = on
    float predatorSpeed = 22.0f;
    float fleeRadius = 20.0f;
    float flee = 60.0f;

    // Wind.
    float wind = 1.5f;        // strength
    float windScale = 120.0f; // wavelength of the swirls (metres)
    float windSpeed = 0.2f;   // how fast the wind pattern changes
};

// Name and valid range for every tunable, so the native and web UIs can be generated
// from one list instead of hard-coding each slider.
struct ParamInfo {
    const char* name;
    float Params::*field; // pointer-to-member: which field of Params this entry edits
    float min, max;
};

inline constexpr ParamInfo kParamInfo[] = {
    {"separation", &Params::separation, 0.0f, 10.0f},
    {"alignment", &Params::alignment, 0.0f, 10.0f},
    {"cohesion", &Params::cohesion, 0.0f, 5.0f},
    {"neighbors", &Params::neighbors, 1.0f, 16.0f},
    {"sepRadius", &Params::sepRadius, 0.2f, 6.0f},
    {"blindAngle", &Params::blindAngle, 0.0f, 180.0f},
    {"cruiseSpeed", &Params::cruiseSpeed, 2.0f, 25.0f},
    {"speedControl", &Params::speedControl, 0.0f, 5.0f},
    {"minSpeed", &Params::minSpeed, 0.0f, 15.0f},
    {"maxSpeed", &Params::maxSpeed, 5.0f, 40.0f},
    {"maxForce", &Params::maxForce, 1.0f, 100.0f},
    {"roostHeight", &Params::roostHeight, 20.0f, 300.0f},
    {"roostPull", &Params::roostPull, 0.0f, 0.1f},
    {"altitudePull", &Params::altitudePull, 0.0f, 2.0f},
    {"altitudeDamping", &Params::altitudeDamping, 0.0f, 5.0f},
    {"bounds", &Params::bounds, 20.0f, 1000.0f},
    {"boundsStiffness", &Params::boundsStiffness, 0.0f, 10.0f},
    {"groundMargin", &Params::groundMargin, 0.0f, 50.0f},
    {"groundAvoid", &Params::groundAvoid, 0.0f, 20.0f},
    {"predatorOn", &Params::predatorOn, 0.0f, 1.0f},
    {"predatorSpeed", &Params::predatorSpeed, 5.0f, 50.0f},
    {"fleeRadius", &Params::fleeRadius, 1.0f, 60.0f},
    {"flee", &Params::flee, 0.0f, 200.0f},
    {"wind", &Params::wind, 0.0f, 15.0f},
    {"windScale", &Params::windScale, 5.0f, 500.0f},
    {"windSpeed", &Params::windSpeed, 0.0f, 3.0f},
};
inline constexpr int kParamCount = static_cast<int>(sizeof(kParamInfo) / sizeof(kParamInfo[0]));

// Defaults for `count` birds. The flock is a sheet, so its size grows with sqrt(count);
// the loop radius set by roostPull doesn't need to change.
inline Params defaultParams(int /*count*/) { return Params{}; }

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
    std::vector<float> phase;      // per-bird random 0..1 for renderers (wingbeat offset);
                                   // moves with the bird when the arrays are reordered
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
