// Three ways to watch the flock (same as the native viewer), all zoomable with the wheel:
//   ground   - a person standing in a field 250 m away; the wheel works like binoculars.
//   orbit    - circle the whole flock; drag to rotate, wheel to move in and out.
//   close-up - ride along inside the flock next to a few birds; drag and wheel as orbit.
import * as THREE from 'three';
import type { FlockView } from './starlings';

export const VIEWS = ['ground', 'orbit', 'close-up'] as const;
export type View = (typeof VIEWS)[number];

const clamp = (v: number, lo: number, hi: number) => Math.min(Math.max(v, lo), hi);

export class CameraRig {
  view: View = 'ground';
  readonly camera = new THREE.PerspectiveCamera(55, 1, 0.1, 6000);
  private readonly center = new THREE.Vector3();    // smoothed flock centroid
  private readonly closeLook = new THREE.Vector3(); // point the close-up camera rides with
  private groundFov = 55;
  private yaw = 3.4;
  private pitch = 0.25;
  private orbitDistance = 320;
  private closeDistance = 18;
  private wheel = 0; // wheel steps since the last update
  private initialized = false;

  constructor(element: HTMLElement) {
    element.addEventListener('wheel', (e) => {
      e.preventDefault();
      this.wheel += -Math.sign(e.deltaY); // up = zoom in, like the native viewer
    }, { passive: false });
    element.addEventListener('pointermove', (e) => {
      if (e.buttons !== 1) return; // left button / one finger drag
      this.yaw -= e.movementX * 0.005;
      this.pitch = clamp(this.pitch + e.movementY * 0.005, -1.4, 1.4);
    });
  }

  reset() {
    this.initialized = false; // re-centre on a new flock
  }

  update(f: FlockView, dt: number) {
    let cx = 0, cy = 0, cz = 0;
    for (let i = 0; i < f.count; i++) { cx += f.px[i]; cy += f.py[i]; cz += f.pz[i]; }
    const c = new THREE.Vector3(cx, cy, cz).divideScalar(Math.max(1, f.count));
    if (!this.initialized) {
      this.center.copy(c);
      this.closeLook.copy(c);
      this.initialized = true;
    }
    this.center.lerp(c, Math.min(1, dt * 0.8)); // lazy head turn

    // Close-up target: drift toward the nearest bird and move with it, so the camera
    // stays among birds instead of in the (often empty) middle of the flock.
    let nearest = 0, best = Infinity;
    const { x, y, z } = this.closeLook;
    for (let i = 0; i < f.count; i++) {
      const d = (f.px[i] - x) ** 2 + (f.py[i] - y) ** 2 + (f.pz[i] - z) ** 2;
      if (d < best) { best = d; nearest = i; }
    }
    this.closeLook.lerp(new THREE.Vector3(f.px[nearest], f.py[nearest], f.pz[nearest]), Math.min(1, dt * 3));
    this.closeLook.add(new THREE.Vector3(f.vx[nearest], f.vy[nearest], f.vz[nearest]).multiplyScalar(dt));

    const zoom = 0.9 ** this.wheel;
    this.wheel = 0;
    switch (this.view) {
      case 'ground':
        this.groundFov = clamp(this.groundFov * zoom, 5, 80);
        this.camera.fov = this.groundFov;
        this.camera.position.set(0, 1.7, -250);
        this.camera.lookAt(this.center);
        break;
      case 'orbit':
        this.orbitDistance = clamp(this.orbitDistance * zoom, 30, 1500);
        this.place(this.center, this.orbitDistance);
        break;
      case 'close-up':
        this.closeDistance = clamp(this.closeDistance * zoom, 3, 120);
        this.place(this.closeLook, this.closeDistance);
        break;
    }
    this.camera.updateProjectionMatrix();
  }

  // Put the camera on a sphere around `target`, never below the ground.
  private place(target: THREE.Vector3, distance: number) {
    const cp = Math.cos(this.pitch);
    this.camera.fov = 55;
    this.camera.position.set(cp * Math.sin(this.yaw), Math.sin(this.pitch), cp * Math.cos(this.yaw))
      .multiplyScalar(distance).add(target);
    this.camera.position.y = Math.max(this.camera.position.y, 1);
    this.camera.lookAt(target);
  }
}
