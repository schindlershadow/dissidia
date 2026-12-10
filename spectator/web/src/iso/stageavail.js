// Is a stage's map on the viewer's disc? (kept apart from stageload.js: that one pulls in the model decoder and three.js)
import { ISO, isoHas } from './isofs.js';
import { STAGE_MAP } from '../stages.js';
export const stageModelAvailable = (stageId) => !!(ISO.index && STAGE_MAP[stageId] && isoHas(`map/${STAGE_MAP[stageId]}.gmo`));
