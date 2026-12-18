import { defineConfig } from 'vite'
import { svelte } from '@sveltejs/vite-plugin-svelte'
import tailwindcss from '@tailwindcss/vite'
import { viteSingleFile } from 'vite-plugin-singlefile'
import { compression } from 'vite-plugin-compression2'
import path from 'path'

// 'npm run dev' serves the UI from your PC and talks to the real board. Point it at the board with
//   FLIPTRACK_HOST=192.168.1.50 npm run dev      (default: fliptrack.local; the board's own access point is 192.168.4.1)
const board = process.env.FLIPTRACK_HOST ?? 'fliptrack.local'

// https://vite.dev/config/
export default defineConfig({
  plugins: [
    svelte(),
    tailwindcss(),
    viteSingleFile(),                                                          // everything in one index.html...
    compression({ deleteOriginalAssets: true, skipIfLargerOrEqual: false }),   // ...gzipped, so the board serves one small file
  ],
  resolve: {
    alias: {
      $lib: path.resolve(__dirname, './src/lib'),
    },
  },
  build: {
    assetsDir: './',
    emptyOutDir: true,
    target: 'esnext',
    assetsInlineLimit: 4096000,
  },
  server: {
    proxy: {
      '/ws': { target: `ws://${board}`, ws: true },
    },
  },
})
