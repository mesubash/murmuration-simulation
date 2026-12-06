// Birds as low-poly 3D starlings, all drawn in one instanced draw call. Same mesh and
// shaders as the native viewer (native/starlings.hpp): the vertex shader flaps the wings
// and keeps far birds a few pixels wide; the fragment shader lightens sparse edges and
// adds a warm rim from the low sun.
import * as THREE from 'three';

// 15 triangles. Local frame: +Z = forward (beak), +Y = up, +X = left. Each vertex is
// [x, y, z, wing], wing = how far out along the wing it is (0 body .. 1 tip).
type V = [number, number, number, number];

function starlingGeometry(): THREE.BufferGeometry {
  const tris: V[] = [];
  const tri = (a: V, b: V, c: V) => tris.push(a, b, c);

  // Body: a stretched double pyramid from beak to tail base.
  const top: V = [0, 0.012, 0.03, 0], bottom: V = [0, -0.012, 0.03, 0];
  const left: V = [0.028, 0, 0.03, 0], right: V = [-0.028, 0, 0.03, 0];
  for (const tip of [[0, 0, 0.12, 0], [0, 0, -0.06, 0]] as V[]) {
    tri(tip, left, top);
    tri(tip, top, right);
    tri(tip, right, bottom);
    tri(tip, bottom, left);
  }
  // Wings: pointed, swept back, two segments each (arm + hand) so the tip lags the beat.
  for (const s of [1, -1]) {
    const rootF: V = [0.02 * s, 0, 0.05, 0], rootB: V = [0.02 * s, 0, -0.02, 0];
    const elbowF: V = [0.1 * s, 0, 0.035, 0.5], elbowB: V = [0.09 * s, 0, -0.035, 0.5];
    const tip: V = [0.19 * s, 0, -0.04, 1];
    tri(rootF, elbowF, elbowB);
    tri(rootF, elbowB, rootB);
    tri(elbowF, tip, elbowB);
  }
  // Short, slightly spread tail.
  tri([0, 0, -0.05, 0], [0.035, 0, -0.12, 0], [-0.035, 0, -0.12, 0]);

  const SCALE = 3; // real starlings are ~38 cm across; drawn 3x so a big flock reads well
  const geometry = new THREE.BufferGeometry();
  geometry.setAttribute('position', new THREE.Float32BufferAttribute(tris.flatMap((v) => [v[0] * SCALE, v[1] * SCALE, v[2] * SCALE]), 3));
  geometry.setAttribute('uv', new THREE.Float32BufferAttribute(tris.flatMap((v) => [v[3], 0]), 2));
  return geometry;
}

// three.js prepends the standard declarations (position, uv, instanceMatrix,
// modelMatrix, viewMatrix, projectionMatrix, cameraPosition).
const vertexShader = /* glsl */ `
attribute float crowd;
attribute float phase;
uniform float time;
uniform float lodDistance; // beyond this distance birds are scaled up to stay ~3 px wide
varying float vCrowd;
varying vec3 vWorld;
void main() {
  vCrowd = crowd;
  vec3 p = position;
  float w = uv.x;                                // 0 body .. 1 wing tip
  float ph = phase * 6.2831853;
  // Bursts of flapping alternate with short glides, each bird on its own rhythm.
  float flapping = smoothstep(-0.3, 0.3, sin(time * 0.8 + ph));
  float beat = sin(time * 6.2831853 * 9.0 + ph * 7.0 - w * 0.9);
  float angle = w * mix(0.15, 0.85 * beat, flapping); // glide: wings held in a shallow V
  float r = abs(p.x);
  p.x = sign(p.x) * r * cos(angle);              // rotate the wing about the body axis
  p.y += r * sin(angle);

  // Distance-based minimum size: far birds would shrink below a pixel and vanish.
  float dist = distance(cameraPosition, (modelMatrix * instanceMatrix[3]).xyz);
  p *= max(1.0, dist / lodDistance);

  vec4 world = modelMatrix * instanceMatrix * vec4(p, 1.0);
  vWorld = world.xyz;
  gl_Position = projectionMatrix * viewMatrix * world;
}`;

const fragmentShader = /* glsl */ `
uniform vec4 color;
uniform vec3 sunDir;
varying float vCrowd;
varying vec3 vWorld;
void main() {
  vec3 n = normalize(cross(dFdx(vWorld), dFdy(vWorld))); // flat face normal
  float rim = pow(abs(dot(n, sunDir)), 3.0);
  float sparse = clamp((vCrowd - 1.5) / 4.0, 0.0, 1.0);  // 0 dense .. 1 sparse edge
  vec3 col = color.rgb * (1.0 + 1.2 * sparse) + rim * vec3(0.16, 0.08, 0.04);
  // Fade birds that brush past the camera instead of letting them fill the screen.
  float near = smoothstep(1.5, 4.0, distance(vWorld, cameraPosition));
  gl_FragColor = vec4(col, color.a * (1.0 - 0.35 * sparse) * near);
}`;

// Bird data read from the simulation each frame.
export interface FlockView {
  count: number;
  px: Float32Array; py: Float32Array; pz: Float32Array;
  vx: Float32Array; vy: Float32Array; vz: Float32Array;
  ax: Float32Array; ay: Float32Array; az: Float32Array;
  crowding: Float32Array;
  phase: Float32Array;
  predator: Float32Array | null; // x, y, z, vx, vy, vz, or null when the predator is off
  time: number;
}

export class Starlings {
  readonly mesh: THREE.InstancedMesh;
  private readonly material: THREE.ShaderMaterial;
  private readonly crowd: THREE.InstancedBufferAttribute;
  private readonly phase: THREE.InstancedBufferAttribute;

  // `capacity` birds plus one extra instance for the falcon.
  constructor(capacity: number) {
    const geometry = starlingGeometry();
    this.crowd = new THREE.InstancedBufferAttribute(new Float32Array(capacity + 1), 1);
    this.phase = new THREE.InstancedBufferAttribute(new Float32Array(capacity + 1), 1);
    this.crowd.setUsage(THREE.DynamicDrawUsage);
    this.phase.setUsage(THREE.DynamicDrawUsage);
    geometry.setAttribute('crowd', this.crowd);
    geometry.setAttribute('phase', this.phase);

    this.material = new THREE.ShaderMaterial({
      vertexShader,
      fragmentShader,
      side: THREE.DoubleSide, // wings are single triangles
      transparent: true,
      uniforms: {
        time: { value: 0 },
        lodDistance: { value: 1 },
        color: { value: new THREE.Vector4(12 / 255, 10 / 255, 16 / 255, 240 / 255) },
        sunDir: { value: new THREE.Vector3(0.3, 0.12, 1).normalize() }, // low sun ahead
      },
    });
    this.mesh = new THREE.InstancedMesh(geometry, this.material, capacity + 1);
    this.mesh.instanceMatrix.setUsage(THREE.DynamicDrawUsage);
    this.mesh.frustumCulled = false; // the flock moves every frame; skip the stale bounds
  }

  update(f: FlockView, camera: THREE.PerspectiveCamera, viewportHeight: number) {
    const m = this.mesh.instanceMatrix.array as Float32Array;
    const crowd = this.crowd.array as Float32Array;
    const phase = this.phase.array as Float32Array;
    for (let i = 0; i < f.count; i++) {
      // forward = normalized velocity; left = worldUp x forward; up = forward x left.
      const len = Math.hypot(f.vx[i], f.vy[i], f.vz[i]) || 1;
      const fx = f.vx[i] / len, fy = f.vy[i] / len, fz = f.vz[i] / len;
      let lx = fz, lz = -fx;
      const ll = Math.hypot(lx, lz);
      if (ll < 1e-4) { lx = 1; lz = 0; } else { lx /= ll; lz /= ll; } // flying straight up/down
      const ux = fy * lz, uy = fz * lx - fx * lz, uz = -fy * lx;
      // Bank into the turn: turning left (acceleration toward +left) lowers the left wing.
      const roll = Math.min(Math.max((f.ax[i] * lx + f.az[i] * lz) * 0.06, -1.2), 1.2);
      const c = Math.cos(roll), s = Math.sin(roll);

      // Column-major 4x4: columns are the local X (left), Y (up), Z (forward) axes, then
      // the position.
      const o = i * 16;
      m[o] = lx * c - ux * s;  m[o + 1] = -uy * s;         m[o + 2] = lz * c - uz * s;  m[o + 3] = 0;
      m[o + 4] = ux * c + lx * s; m[o + 5] = uy * c;       m[o + 6] = uz * c + lz * s;  m[o + 7] = 0;
      m[o + 8] = fx;           m[o + 9] = fy;              m[o + 10] = fz;              m[o + 11] = 0;
      m[o + 12] = f.px[i];     m[o + 13] = f.py[i];        m[o + 14] = f.pz[i];         m[o + 15] = 1;
      crowd[i] = f.crowding[i];
      phase[i] = f.phase[i];
    }

    // The falcon: the same mesh, 2.5x larger, as the last instance.
    let count = f.count;
    if (f.predator) {
      const [x, y, z, vx, vy, vz] = f.predator;
      const matrix = new THREE.Matrix4().lookAt(new THREE.Vector3(vx, vy, vz), new THREE.Vector3(), new THREE.Vector3(0, 1, 0));
      matrix.scale(new THREE.Vector3(2.5, 2.5, 2.5)).setPosition(x, y, z);
      matrix.toArray(m, count * 16);
      crowd[count] = 0;
      phase[count] = 0.5;
      count++;
    }
    this.mesh.count = count;
    this.mesh.instanceMatrix.needsUpdate = true;
    this.crowd.needsUpdate = true;
    this.phase.needsUpdate = true;

    // Wingspan (~1.14 m as drawn) covers MIN_PIXELS at this distance.
    const SPAN = 1.14, MIN_PIXELS = 3;
    this.material.uniforms.lodDistance.value =
      (SPAN * viewportHeight) / (2 * Math.tan(THREE.MathUtils.degToRad(camera.fov) / 2) * MIN_PIXELS);
    this.material.uniforms.time.value = f.time;
  }
}
