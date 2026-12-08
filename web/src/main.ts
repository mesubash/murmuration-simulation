import * as THREE from 'three';
import Stats from 'three/addons/libs/stats.module.js';
import GUI from 'lil-gui';
import createSim, { type SimModule } from './wasm/sim.js';
import { Starlings, type FlockView } from './starlings';
import { CameraRig, VIEWS } from './views';
import { createHills } from './hills';
import './style.css';

const DT = 1 / 60; // fixed simulation step, same as native
const MAX_BIRDS = 50_000;
// Bird count from the URL (?n=30000), default 20k.
const startCount = Math.min(Number(new URLSearchParams(location.search).get('n')) || 20_000, MAX_BIRDS);

// A zero-copy Float32Array view of `count` floats at byte offset `ptr` in WASM memory.
// Re-create views every frame: pointers change when the sim reorders its arrays, and
// the heap buffer is replaced if memory grows.
function view(sim: SimModule, ptr: number, count: number): Float32Array {
  return sim.HEAPF32.subarray(ptr >> 2, (ptr >> 2) + count);
}

function paramIndex(sim: SimModule, name: string): number {
  for (let i = 0; i < sim._sim_param_count(); i++) {
    if (sim.UTF8ToString(sim._sim_param_name(i)) === name) return i;
  }
  throw new Error(`unknown param ${name}`);
}

function readFlock(sim: SimModule, predatorOn: number): FlockView {
  const n = sim._sim_count();
  return {
    count: n,
    px: view(sim, sim._sim_px(), n), py: view(sim, sim._sim_py(), n), pz: view(sim, sim._sim_pz(), n),
    vx: view(sim, sim._sim_vx(), n), vy: view(sim, sim._sim_vy(), n), vz: view(sim, sim._sim_vz(), n),
    ax: view(sim, sim._sim_ax(), n), ay: view(sim, sim._sim_ay(), n), az: view(sim, sim._sim_az(), n),
    crowding: view(sim, sim._sim_crowding(), n),
    phase: view(sim, sim._sim_phase(), n),
    predator: sim._sim_param_get(predatorOn) > 0.5 ? view(sim, sim._sim_predator(), 6) : null,
    time: sim._sim_time(),
  };
}

async function main() {
  const sim = await createSim();
  sim._sim_init(startCount, 42);
  const predatorOn = paramIndex(sim, 'predatorOn');

  // ---- Renderer: transparent canvas over the CSS sky, hills on top ----
  const renderer = new THREE.WebGLRenderer({ antialias: true, alpha: true });
  renderer.setPixelRatio(Math.min(window.devicePixelRatio, 2));
  renderer.setSize(window.innerWidth, window.innerHeight);
  document.body.append(renderer.domElement, createHills());
  const hint = document.createElement('div');
  hint.id = 'hint';
  hint.textContent = '1 / 2 / 3 or C: views · wheel: zoom · drag: rotate · space: pause';
  document.body.append(hint);

  const scene = new THREE.Scene();
  const birds = new Starlings(MAX_BIRDS);
  scene.add(birds.mesh);
  const rig = new CameraRig(renderer.domElement);

  // ---- UI: view and controls, then sliders generated from the C++ parameter table ----
  const presetNames = Array.from({ length: sim._sim_preset_count() }, (_, i) => sim.UTF8ToString(sim._sim_preset_name(i)));
  const state = {
    preset: presetNames[0],
    view: rig.view,
    birds: startCount,
    paused: false,
    reset: () => {
      sim._sim_reset(state.birds, (Math.random() * 2 ** 32) >>> 0);
      rig.reset();
    },
  };
  const gui = new GUI({ title: 'Murmuration' });
  gui.add(state, 'preset', presetNames).onChange((name: string) => {
    sim._sim_preset_apply(presetNames.indexOf(name));
    // The C++ side changed the values; refresh the sliders to match.
    for (let i = 0; i < sim._sim_param_count(); i++) values[sim.UTF8ToString(sim._sim_param_name(i))] = sim._sim_param_get(i);
    params.controllers.forEach((c) => c.updateDisplay());
  });
  const viewCtrl = gui.add(state, 'view', [...VIEWS]).onChange((v: typeof rig.view) => (rig.view = v));
  gui.add(state, 'birds', 1000, MAX_BIRDS, 1000).onFinishChange(state.reset);
  const pausedCtrl = gui.add(state, 'paused');
  gui.add(state, 'reset');
  const params = gui.addFolder('Parameters').close();
  const values: Record<string, number> = {};
  for (let i = 0; i < sim._sim_param_count(); i++) {
    const name = sim.UTF8ToString(sim._sim_param_name(i));
    values[name] = sim._sim_param_get(i);
    params.add(values, name, sim._sim_param_min(i), sim._sim_param_max(i)).onChange((v: number) => sim._sim_param_set(i, v));
  }

  window.addEventListener('keydown', (e) => {
    const next = { Digit1: 0, Digit2: 1, Digit3: 2 }[e.code as 'Digit1'] ??
      (e.code === 'KeyC' ? (VIEWS.indexOf(rig.view) + 1) % VIEWS.length : undefined);
    if (next !== undefined) viewCtrl.setValue(VIEWS[next]);
    if (e.code === 'Space') pausedCtrl.setValue(!state.paused);
  });

  const stats = new Stats();
  document.body.append(stats.dom);

  const resize = () => {
    rig.camera.aspect = window.innerWidth / window.innerHeight;
    renderer.setSize(window.innerWidth, window.innerHeight);
  };
  window.addEventListener('resize', resize);
  resize();

  // ---- Main loop: fixed timestep simulation, render every frame ----
  let accumulator = 0;
  let last = performance.now();
  renderer.setAnimationLoop((now: number) => {
    const frame = Math.min((now - last) / 1000, 0.25);
    last = now;
    if (!state.paused) {
      accumulator += frame;
      while (accumulator >= DT) {
        sim._sim_step(DT);
        accumulator -= DT;
      }
    }
    const flock = readFlock(sim, predatorOn);
    rig.update(flock, frame);
    birds.update(flock, rig.camera, window.innerHeight);
    renderer.render(scene, rig.camera);
    stats.update();
  });
}

main().catch((err) => {
  document.body.textContent = `Failed to start: ${err}`;
  console.error(err);
});
