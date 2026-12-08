// Types for the Emscripten-generated sim.js (built from sim/api.cpp).
// Pointer-returning functions return a byte offset into WASM memory (a number).
export interface SimModule {
  HEAPF32: Float32Array;
  UTF8ToString(ptr: number): string;

  _sim_init(count: number, seed: number): void;
  _sim_reset(count: number, seed: number): void;
  _sim_step(dt: number): void;
  _sim_count(): number;
  _sim_time(): number;

  _sim_px(): number;
  _sim_py(): number;
  _sim_pz(): number;
  _sim_vx(): number;
  _sim_vy(): number;
  _sim_vz(): number;
  _sim_ax(): number;
  _sim_ay(): number;
  _sim_az(): number;
  _sim_crowding(): number;
  _sim_phase(): number;
  _sim_predator(): number; // 6 floats: x, y, z, vx, vy, vz

  _sim_param_count(): number;
  _sim_param_name(i: number): number;
  _sim_param_min(i: number): number;
  _sim_param_max(i: number): number;
  _sim_param_get(i: number): number;
  _sim_param_set(i: number, value: number): void;

  _sim_preset_count(): number;
  _sim_preset_name(i: number): number;
  _sim_preset_apply(i: number): void;
}

export default function createSim(): Promise<SimModule>;
