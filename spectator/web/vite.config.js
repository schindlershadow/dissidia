import { defineConfig } from 'vite';
// Dev: /api and /ws are proxied to the mock server (npm run mock) or a real spectator server (SPECTATOR_SERVER=http://host:port).
const target = process.env.SPECTATOR_SERVER || 'http://127.0.0.1:8787';
export default defineConfig({
  base: './',
  server: { proxy: { '/api': target, '/ws': { target: target.replace(/^http/, 'ws'), ws: true } } },
  build: { target: 'es2020', chunkSizeWarningLimit: 700, rollupOptions: { output: { manualChunks: { three: ['three'] } } } },
});
