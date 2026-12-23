// Loads one stage's map GMO from the viewer's own disc (cached decoded data per stage id, in memory only).
import { ISO, isoHas, isoGet } from './isofs.js';
import { parseGMO } from './gmo.js';
import { loadLayout, StageObjects } from './stageobjects.js';
import { onDisc } from './state.js';
import { STAGE_MAP, buildStageData, decodeTextures } from './stagemodel.js';

const cache = new Map();
export { stageModelAvailable } from './stageavail.js';
/** -> { data: {groups, bounds, tris}, texs, layout, objects (null when the disc copy lacks the stage's archive) } ; onProgress gets 0..1 (read, decode, build). */
export function loadStageData(stageId, onProgress = () => {}) {
  const name = STAGE_MAP[stageId]; if (!name) return Promise.reject(new Error('no model for stage ' + stageId));
  if (!cache.has(stageId)) cache.set(stageId, (async () => {
    onProgress(0.02); const raw = await isoGet(`map/${name}.gmo`); onProgress(0.08);
    const c = parseGMO(raw); onProgress(0.12);
    const lay = await loadLayout(name);
    const data = await buildStageData(c, { layout: lay && lay.layout, onProgress: (p) => onProgress(0.12 + p * 0.7) });
    const texs = decodeTextures(c), objects = lay ? await StageObjects.load(c, lay) : null; if (objects) await objects.bake(data, texs); onProgress(0.97);
    return { data, texs, name, layout: lay && lay.layout, objects };
  })().catch((e) => { cache.delete(stageId); throw e; }));
  return cache.get(stageId);
}
export const dropStageCache = () => cache.clear();
onDisc(dropStageCache);   // (a disc picked over a saved copy may hold files the copy lacked)
