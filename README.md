# Murmuration Simulation

A procedural bird-flocking and collective-behavior simulator written in C++.

It explores starling murmurations through mathematics and artificial life: the
large-scale shapes emerge from simple local rules each bird follows, not from
scripted animation.

## Planned features

- 3D boids flocking: separation, alignment, cohesion
- Topological neighbors (~7 nearest birds), as observed in real starlings
- Predator avoidance, roost attraction, and curl-noise wind
- Spatial grid and multithreading for 10k–50k birds
- Native viewer (raylib)
- Browser version via WebAssembly and Three.js (later stage)

## Tech stack

| Part | Tech |
|---|---|
| Simulation engine | C++20 |
| Build | CMake |
| Native viewer | raylib |
| Web (later) | Emscripten / WebAssembly, Three.js, Vite + TypeScript |
| Hosting (optional) | Vercel |

## Status

**Early development, Stage 0 (working native boids).**
