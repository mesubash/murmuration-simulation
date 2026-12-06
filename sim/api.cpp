// C API for the WebAssembly build. JavaScript calls these as Module._sim_init(...) etc.
// extern "C" turns off C++ name mangling so the exported names are exactly these.
#include <emscripten/emscripten.h>

#include <memory>

#include "flock.hpp"
#include "presets.hpp"

namespace {
std::unique_ptr<Flock> g_flock;

bool validParam(int i) { return i >= 0 && i < kParamCount; }
} // namespace

extern "C" {

EMSCRIPTEN_KEEPALIVE void sim_init(int count, unsigned seed) {
    g_flock = std::make_unique<Flock>(count, seed, defaultParams(count));
}

// New flock of `count` birds, keeping the current parameters.
EMSCRIPTEN_KEEPALIVE void sim_reset(int count, unsigned seed) {
    g_flock = std::make_unique<Flock>(count, seed, g_flock->params);
}

EMSCRIPTEN_KEEPALIVE void sim_step(float dt) { g_flock->step(dt); }
EMSCRIPTEN_KEEPALIVE int sim_count() { return g_flock->size(); }
EMSCRIPTEN_KEEPALIVE float sim_time() { return g_flock->time; }

// Pointers into WASM memory, read by JS as Float32Array views (no copying).
// They change when the flock reorders its arrays, so JS must re-read them every frame.
EMSCRIPTEN_KEEPALIVE const float* sim_px() { return g_flock->px.data(); }
EMSCRIPTEN_KEEPALIVE const float* sim_py() { return g_flock->py.data(); }
EMSCRIPTEN_KEEPALIVE const float* sim_pz() { return g_flock->pz.data(); }
EMSCRIPTEN_KEEPALIVE const float* sim_vx() { return g_flock->vx.data(); }
EMSCRIPTEN_KEEPALIVE const float* sim_vy() { return g_flock->vy.data(); }
EMSCRIPTEN_KEEPALIVE const float* sim_vz() { return g_flock->vz.data(); }
EMSCRIPTEN_KEEPALIVE const float* sim_ax() { return g_flock->ax.data(); }
EMSCRIPTEN_KEEPALIVE const float* sim_ay() { return g_flock->ay.data(); }
EMSCRIPTEN_KEEPALIVE const float* sim_az() { return g_flock->az.data(); }
EMSCRIPTEN_KEEPALIVE const float* sim_crowding() { return g_flock->crowding.data(); }
EMSCRIPTEN_KEEPALIVE const float* sim_phase() { return g_flock->phase.data(); }

// Predator state as six floats: position then velocity.
EMSCRIPTEN_KEEPALIVE const float* sim_predator() { return &g_flock->predator.x; }

// Parameter table, so the web UI builds its sliders from the same list as the native one.
EMSCRIPTEN_KEEPALIVE int sim_param_count() { return kParamCount; }
EMSCRIPTEN_KEEPALIVE const char* sim_param_name(int i) {
    return validParam(i) ? kParamInfo[i].name : "";
}
EMSCRIPTEN_KEEPALIVE float sim_param_min(int i) { return validParam(i) ? kParamInfo[i].min : 0.0f; }
EMSCRIPTEN_KEEPALIVE float sim_param_max(int i) { return validParam(i) ? kParamInfo[i].max : 0.0f; }
EMSCRIPTEN_KEEPALIVE float sim_param_get(int i) {
    return validParam(i) ? g_flock->params.*kParamInfo[i].field : 0.0f;
}
EMSCRIPTEN_KEEPALIVE void sim_param_set(int i, float value) {
    if (validParam(i)) g_flock->params.*kParamInfo[i].field = value;
}

// Presets: named sets of parameter values (sim/presets.hpp).
EMSCRIPTEN_KEEPALIVE int sim_preset_count() { return kPresetCount; }
EMSCRIPTEN_KEEPALIVE const char* sim_preset_name(int i) {
    return i >= 0 && i < kPresetCount ? kPresets[i].name : "";
}
EMSCRIPTEN_KEEPALIVE void sim_preset_apply(int i) {
    g_flock->params = presetParams(i, g_flock->size());
}

} // extern "C"
