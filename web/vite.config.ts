import { defineConfig } from 'vite';

// WebAssembly threads need SharedArrayBuffer, which browsers only enable on
// cross-origin isolated pages. These two headers turn that on.
const isolation = {
  'Cross-Origin-Opener-Policy': 'same-origin',
  'Cross-Origin-Embedder-Policy': 'require-corp',
};

export default defineConfig({
  server: { headers: isolation },
  preview: { headers: isolation },
  build: { chunkSizeWarningLimit: 1000 }, // three.js alone is ~600 kB
});
