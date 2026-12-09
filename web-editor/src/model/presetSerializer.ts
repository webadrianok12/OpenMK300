import {
  applySceneToSlots,
  captureBaseParams,
  createDefaultScenes,
  MAX_SLOTS,
  normalizeLanes,
  NUM_SCENES,
  type SceneSnapshot,
  type SlotState,
  validateChain,
} from './chainState.ts';
import { BLOCK_DEFINITIONS, type BlockType, defaultParamsForBlock } from './dspSchema.ts';

export const PRESET_SCHEMA_VERSION = 1;

export interface PresetDocument {
  schemaVersion: number;
  name: string;
  exportedAt: string;
  activeScene: number;
  slots: SlotState[];
  scenes: SceneSnapshot[];
}

export interface ImportedPreset {
  name: string;
  activeScene: number;
  slots: SlotState[];
  baseParamsBySlotId: Record<string, Record<string, number>>;
  scenes: SceneSnapshot[];
}

function isValidBlockType(val: unknown): val is BlockType {
  return typeof val === 'string' && Object.prototype.hasOwnProperty.call(BLOCK_DEFINITIONS, val);
}

export function exportPresetJson(
  name: string,
  activeScene: number,
  slots: SlotState[],
  scenes: SceneSnapshot[],
): string {
  const doc: PresetDocument = {
    schemaVersion: PRESET_SCHEMA_VERSION,
    name: name.trim() || 'MK-300 Preset',
    exportedAt: new Date().toISOString(),
    activeScene: Math.max(0, Math.min(NUM_SCENES - 1, activeScene)),
    slots: slots.map((s) => ({
      id: s.id,
      type: s.type,
      lane: s.lane,
      bypassed: s.bypassed,
      params: { ...s.params },
    })),
    scenes: scenes.map((sc, idx) => ({
      index: idx,
      name: sc.name,
      bypassedBySlotId: { ...sc.bypassedBySlotId },
      paramOverrides: Object.fromEntries(
        Object.entries(sc.paramOverrides).map(([k, v]) => [k, { ...v }]),
      ),
    })),
  };
  return JSON.stringify(doc, null, 2);
}

export function importPresetJson(jsonText: string): ImportedPreset {
  let parsed: unknown;
  try {
    parsed = JSON.parse(jsonText);
  } catch {
    throw new Error('Preset JSON is malformed.');
  }

  if (!parsed || typeof parsed !== 'object') {
    throw new Error('Preset JSON must be an object.');
  }

  const obj = parsed as Record<string, unknown>;
  if (obj.schemaVersion !== undefined && obj.schemaVersion !== PRESET_SCHEMA_VERSION) {
    throw new Error(`Unsupported preset schemaVersion: ${String(obj.schemaVersion)}`);
  }

  if (!Array.isArray(obj.slots) || obj.slots.length !== MAX_SLOTS) {
    throw new Error(`Preset must contain exactly ${MAX_SLOTS} slots.`);
  }

  const rawSlots: SlotState[] = obj.slots.map((raw, idx) => {
    if (!raw || typeof raw !== 'object') {
      throw new Error(`Slot ${idx + 1} is invalid.`);
    }
    const item = raw as Record<string, unknown>;
    if (!isValidBlockType(item.type)) {
      throw new Error(`Slot ${idx + 1} has unknown block type "${String(item.type)}".`);
    }
    const defaults = defaultParamsForBlock(item.type);
    const mergedParams: Record<string, number> = { ...defaults };
    if (item.params && typeof item.params === 'object') {
      for (const [k, v] of Object.entries(item.params as Record<string, unknown>)) {
        if (typeof v === 'number' && Number.isFinite(v) && k in defaults) {
          mergedParams[k] = v;
        }
      }
    }
    const lane = item.lane === 'A' || item.lane === 'B' ? item.lane : 'main';
    return {
      id: typeof item.id === 'string' && item.id ? item.id : `s${String(idx + 1).padStart(2, '0')}`,
      type: item.type,
      lane,
      bypassed: Boolean(item.bypassed),
      params: mergedParams,
    };
  });

  const normalizedSlots = normalizeLanes(rawSlots);
  const validation = validateChain(normalizedSlots);
  if (!validation.valid) {
    throw new Error(`Invalid chain topology: ${validation.errors.join(' ')}`);
  }

  const baseParamsBySlotId = captureBaseParams(normalizedSlots);
  const fallbackScenes = createDefaultScenes(normalizedSlots);

  const rawScenes = Array.isArray(obj.scenes) ? obj.scenes : [];
  const scenes: SceneSnapshot[] = fallbackScenes.map((defScene, idx) => {
    const candidate = rawScenes[idx];
    if (!candidate || typeof candidate !== 'object') {
      return defScene;
    }
    const sc = candidate as Record<string, unknown>;
    const bypassedBySlotId: Record<string, boolean> = { ...defScene.bypassedBySlotId };
    if (sc.bypassedBySlotId && typeof sc.bypassedBySlotId === 'object') {
      for (const [k, v] of Object.entries(sc.bypassedBySlotId as Record<string, unknown>)) {
        bypassedBySlotId[k] = Boolean(v);
      }
    }
    const paramOverrides: Record<string, Record<string, number>> = {};
    if (sc.paramOverrides && typeof sc.paramOverrides === 'object') {
      for (const [slotId, pMap] of Object.entries(sc.paramOverrides as Record<string, unknown>)) {
        if (pMap && typeof pMap === 'object') {
          const clean: Record<string, number> = {};
          for (const [pk, pv] of Object.entries(pMap as Record<string, unknown>)) {
            if (typeof pv === 'number' && Number.isFinite(pv)) {
              clean[pk] = pv;
            }
          }
          paramOverrides[slotId] = clean;
        }
      }
    }
    return {
      index: idx,
      name: typeof sc.name === 'string' && sc.name.trim() ? sc.name.trim().slice(0, 24) : defScene.name,
      bypassedBySlotId,
      paramOverrides,
    };
  });

  const activeSceneRaw = typeof obj.activeScene === 'number' ? Math.trunc(obj.activeScene) : 0;
  const activeScene = Math.max(0, Math.min(NUM_SCENES - 1, activeSceneRaw));
  const appliedSlots = applySceneToSlots(normalizedSlots, scenes[activeScene], baseParamsBySlotId);

  return {
    name: typeof obj.name === 'string' && obj.name.trim() ? obj.name.trim().slice(0, 32) : 'Imported Rig',
    activeScene,
    slots: appliedSlots,
    baseParamsBySlotId,
    scenes,
  };
}
