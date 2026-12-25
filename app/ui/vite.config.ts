// Two builds from one tree, the way BetterSPICE builds desktop and web from one ui/:
//   default: desktop (Tauri), out dist/
//   device:  the web app for the unit's SD card, out dist-device/, then scripts/pack-device.mjs gives 8.3 names
import { defineConfig } from 'vite';
import preact from '@preact/preset-vite';
import { fileURLToPath } from 'node:url';
import { readFileSync } from 'node:fs';

const VERSION = JSON.parse(readFileSync(new URL('./package.json', import.meta.url), 'utf8')).version;
const alias = { '@': fileURLToPath(new URL('./src', import.meta.url)) };

export default defineConfig(({ mode }) => {
  const device = mode === 'device';
  return {
    define: { __PA_VERSION__: JSON.stringify(VERSION), __PA_DEVICE__: JSON.stringify(device) },
    plugins: [preact()],
    resolve: { alias },
    base: device ? './' : '/',
    // PA_UNIT=<address>: this server passes /ws on to a real unit, which takes a page from itself only. Open ?unit=localhost:<port>.
    server: { port: 5320, strictPort: true, fs: { allow: ['..'] },
      proxy: process.env.PA_UNIT ? { '/ws': { target: `ws://${process.env.PA_UNIT}`, ws: true, changeOrigin: true, rewriteWsOrigin: true } } : undefined },
    clearScreen: false,
    worker: { format: 'es', rollupOptions: { output: { codeSplitting: false, assetFileNames: device ? '[name][extname]' : 'assets/[name]-[hash][extname]' } } },
    build: device
      ? {
          // One script, one style sheet, no hashes: the unit's card reader takes 8.3 names only.
          target: 'es2022', outDir: 'dist-device', assetsInlineLimit: 0, cssCodeSplit: false, modulePreload: false,
          rollupOptions: { output: { codeSplitting: false, entryFileNames: 'app.js', assetFileNames: '[name][extname]' } },
        }
      : { target: 'es2022', outDir: 'dist', chunkSizeWarningLimit: 1000 },
  };
});
