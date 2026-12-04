// Decodes ATRAC3plus (the game's music) off the main thread: bytes in, planar Float32 channels out (transferred).
import { decodeWavePcm } from './vendor/carta5/codec/index.js';
self.onmessage = (e) => {
  try { const ch = decodeWavePcm(new Uint8Array(e.data.bytes)); self.postMessage({ id: e.data.id, channels: ch }, ch.map((c) => c.buffer)); }
  catch (err) { self.postMessage({ id: e.data.id, error: String(err && err.message || err) }); }
};
