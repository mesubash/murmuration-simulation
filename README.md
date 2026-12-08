# Murmuration Simulation

A starling murmuration simulator in C++20. Tens of thousands of birds each follow a few
local rules, and the swirling, folding sheets of a real murmuration emerge on their own.
Runs natively (raylib) and in the browser (WebAssembly + Three.js).

**[▶ Live demo: starling-murmuration.vercel.app](https://starling-murmuration.vercel.app)**
(desktop Chrome, Edge, Firefox or Safari; `?n=30000` sets the bird count)

![Close-up inside the flock](assets/murmuration.gif)

![20,000 starlings at dusk](assets/screenshot.png)

## Features

- **Topological flocking:** each bird reacts to its 7 nearest visible neighbors, as
  measured in real starlings (Ballerini et al. 2008), with a blind cone behind it.
- **Realistic flight:** cruise speed, altitude hold and a pull toward the roost make the
  flock sweep in wide, thin sheets instead of a ball.
- **Falcon attacks** that send waves through the flock, plus divergence-free wind.
- **50,000 birds in real time:** spatial grid, multithreading, cache-friendly memory order.
- **3D starlings** drawn with GPU instancing, flapping and gliding, banking into turns.
- **Three camera views:** ground observer, orbit, and close-up inside the flock.
- **Presets** (calm evening, falcon attack, dense flock, wide loops, windy) and live sliders.
- **Same simulation in the browser**, compiled to WebAssembly with threads.

## Build & run (native)

Needs CMake 3.20+, a C++20 compiler and raylib (`brew install raylib`; downloaded
automatically if missing).

```
cmake -S . -B build -G Ninja
cmake --build build
ctest --test-dir build        # tests
./build/murmuration 20000     # viewer with 20k birds
./build/bench                 # ms per step at 1k-50k birds
```

| Key | Action |
|---|---|
| 1 / 2 / 3, C | ground / orbit / close-up view |
| mouse wheel, drag | zoom, rotate |
| [ ] | previous / next preset |
| TAB, arrows | parameter panel |
| SPACE, R, P | pause, new flock, print parameters |

Record a video (needs ffmpeg):

```
./build/capture out.mp4 birds=20000 seconds=10 preset="falcon attack" view=orbit
```

## Build & run (web)

Needs Emscripten (`brew install emscripten`) and Node 20+.

```
cd web
npm install
npm run wasm     # compile the C++ simulation to web/src/wasm
npm run dev      # http://localhost:5173  (?n=30000 sets the bird count)
```

The simulation runs on WebAssembly threads, which need a cross-origin isolated page. The
dev server sends the required headers (`Cross-Origin-Opener-Policy: same-origin`,
`Cross-Origin-Embedder-Policy: require-corp`); any host must send them too.

## How it works

```
sim/       simulation core: flock.cpp (rules + integration), grid.cpp (neighbor search),
           wind.hpp, presets.hpp, api.cpp (C API for WebAssembly)
native/    raylib viewer, 3D starling renderer, capture tool
web/       Vite + TypeScript + Three.js front end
tests/     plain-assert tests and the benchmark
```

Each step: build a uniform grid (counting sort), find every bird's 7 nearest visible
neighbors, compute steering forces in parallel (separation, alignment, cohesion, speed
control, altitude, roost, predator, wind), then integrate with semi-implicit Euler at a
fixed 60 Hz. Seeded randomness makes runs reproducible, bit for bit, with any thread count.

## Performance

Apple M4, ms per simulation step:

| Birds | Native (threads) | WebAssembly (threads) |
|---|---|---|
| 10,000 | 2.1 | 2.4 |
| 20,000 | 3.9 | 4.4 |
| 50,000 | 10.1 | 11.1 |

## References

- Reynolds, C. (1987). *Flocks, herds and schools: a distributed behavioral model.*
- Ballerini, M. et al. (2008). *Interaction ruling animal collective behavior depends on
  topological rather than metric distance.* PNAS.
- Bridson, R. et al. (2007). *Curl-noise for procedural fluid flow.*

## Support

If you enjoyed this, you can [buy me a momo](https://buymemomo.com/mesubash) 🥟

## License

[MIT](LICENSE)
