// The voice of a banter line: `voice/<lang>/battle/<abbr>_battle_NN.at3` (RIFF ATRAC3, 66 kbps) read from the viewer's own disc (iso/isofs.js, the same source as the other game audio) and decoded in the
// browser with carta3 (ISC, pure JS, vendor/carta3). Nothing is stored or uploaded; the PCM lives in memory for the session. Without a disc: null (subtitles and names only).
import { ISO, isoGet } from '../iso/isofs.js';

const cache = new Map();   // line stem -> Promise<{ rate, channels: Float32Array[], seconds } | null>
let decoder = null, testSource = null;        // tests replace the decoder (setLineDecoder): ATRAC3 cannot be synthesised without an encoder
export const setLineDecoder = (f) => { decoder = f; cache.clear(); };
export const setLineSource = (f) => { testSource = f; cache.clear(); };   // tests: (stem) => bytes, instead of the disc
if (typeof window !== 'undefined') window.__banterVoice = { setLineDecoder, setLineSource };
export const clearLineCache = () => cache.clear();
export const discHasLines = () => !!testSource || !!(ISO.index && (ISO.file || ISO.store));
const LANGS = ['en', 'jp'];

async function decode(bytes) {
  if (decoder) return decoder(bytes);
  const { decodeWavePcm } = await import('../audio/vendor/carta3/codec/index.js');
  const channels = decodeWavePcm(new Uint8Array(bytes));
  return { rate: 44100, channels };
}
/** decoded line or null (no disc, the file is not on it, undecodable) */
export function loadLine(stem) {
  if (!/^[a-z0-9]{1,6}_battle_\d{1,4}$/.test(stem) || !discHasLines()) return Promise.resolve(null);
  let p = cache.get(stem); if (p) return p;
  p = (async () => {
    for (const lang of LANGS) {
      let bytes = null; try { bytes = testSource ? await testSource(stem) : await isoGet(`voice/${lang}/battle/${stem}.at3`); } catch (e) { bytes = null; }
      if (!bytes || bytes.length < 64) continue;
      try { const d = await decode(bytes); if (d && d.channels && d.channels[0] && d.channels[0].length) return { rate: d.rate || 44100, channels: d.channels, seconds: d.channels[0].length / (d.rate || 44100) }; } catch (e) { /* try the next language */ }
    }
    return null;
  })();
  cache.set(stem, p);
  if (cache.size > 40) cache.delete(cache.keys().next().value);
  return p;
}
