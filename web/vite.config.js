import { defineConfig } from 'vite';

export default defineConfig({
  // .wasc files are staged into public/ by tools/stage-carts.mjs and copied
  // verbatim. They must NOT be inlined or hashed: the version-stamped path
  // IS the cache key, and a 3.8 MB base64 blob in the bundle would be absurd.
  build: {
    assetsInlineLimit: 0,
    // A 4 MB cart is not a bundling problem, so do not warn about one.
    chunkSizeWarningLimit: 2000,
  },
  server: {
    // wasmcart carts are large binaries; let the dev server serve them as
    // opaque bytes rather than trying to transform them.
    fs: { strict: false },
  },
});
