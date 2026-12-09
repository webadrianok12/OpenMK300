import {
  BLOCK_DEFINITIONS,
  type BlockType,
  defaultParamsForBlock,
} from './dspSchema.ts';

export const MAX_SLOTS = 16;
export const NUM_SCENES = 4;

export interface SlotState {
  id: string;
  type: BlockType;
  lane: 'main' | 'A' | 'B';
  bypassed: boolean;
  params: Record<string, number>;
}

export interface SceneSnapshot {
  index: number;
  name: string;
  bypassedBySlotId: Record<string, boolean>;
  paramOverrides: Record<string, Record<string, number>>;
}

export interface ChainValidationResult {
  valid: boolean;
  errors: string[];
  hasSplit: boolean;
  splitIndex: number;
  mergeIndex: number;
}

export function createSlot(
  id: string,
  type: BlockType,
  lane: 'main' | 'A' | 'B' = 'main',
  bypassed = false,
): SlotState {
  return {
    id,
    type,
    lane,
    bypassed,
    params: defaultParamsForBlock(type),
  };
}

export function createDefaultChain(): SlotState[] {
  const slots: SlotState[] = [
    createSlot('s01', 'gate', 'main', false),
    createSlot('s02', 'comp', 'main', false),
    createSlot('s03', 'oc5', 'main', true),
    createSlot('s04', 'split', 'main', false),
    createSlot('s05', 'pitch', 'A', true),
    createSlot('s06', 'synth', 'B', true),
    createSlot('s07', 'merge', 'main', false),
    createSlot('s08', 'amp_nam', 'main', false),
    createSlot('s09', 'cab_ir', 'main', false),
    createSlot('s10', 'tuner', 'main', true),
  ];

  while (slots.length < MAX_SLOTS) {
    const idx = slots.length + 1;
    slots.push(createSlot(`s${String(idx).padStart(2, '0')}`, 'empty', 'main', false));
  }
  return slots;
}

export function createDefaultScenes(slots: SlotState[]): SceneSnapshot[] {
  const names = ['Clean', 'Sub Groove', 'Synth Lead', 'Heavy Drive'];
  return names.map((name, index) => {
    const bypassedBySlotId: Record<string, boolean> = {};
    for (const s of slots) {
      bypassedBySlotId[s.id] = s.bypassed;
    }
    if (index === 1) {
      bypassedBySlotId['s03'] = false; // OC-5 on
    } else if (index === 2) {
      bypassedBySlotId['s06'] = false; // BassSynth on
    } else if (index === 3) {
      bypassedBySlotId['s05'] = false; // Pitch on
    }
    return {
      index,
      name,
      bypassedBySlotId,
      paramOverrides: {},
    };
  });
}

export function validateChain(slots: SlotState[]): ChainValidationResult {
  const errors: string[] = [];
  if (slots.length !== MAX_SLOTS) {
    errors.push(`Chain must have exactly ${MAX_SLOTS} slots (got ${slots.length}).`);
  }

  const splitIndices: number[] = [];
  const mergeIndices: number[] = [];
  slots.forEach((s, i) => {
    if (s.type === 'split') splitIndices.push(i);
    if (s.type === 'merge') mergeIndices.push(i);
  });

  if (splitIndices.length > 1) {
    errors.push('Only one Split A/B node is supported.');
  }
  if (mergeIndices.length > 1) {
    errors.push('Only one Merge A/B node is supported.');
  }
  if (splitIndices.length !== mergeIndices.length) {
    errors.push('Split A/B and Merge A/B must be paired.');
  }
  if (
    splitIndices.length === 1 &&
    mergeIndices.length === 1 &&
    splitIndices[0] >= mergeIndices[0]
  ) {
    errors.push('Split A/B must appear before Merge A/B.');
  }

  const splitIndex = splitIndices.length === 1 ? splitIndices[0] : -1;
  const mergeIndex = mergeIndices.length === 1 ? mergeIndices[0] : -1;

  return {
    valid: errors.length === 0,
    errors,
    hasSplit: splitIndex !== -1 && mergeIndex !== -1,
    splitIndex,
    mergeIndex,
  };
}

export function reorderSlots(
  slots: SlotState[],
  fromIndex: number,
  toIndex: number,
): SlotState[] {
  if (
    fromIndex < 0 ||
    fromIndex >= slots.length ||
    toIndex < 0 ||
    toIndex >= slots.length ||
    fromIndex === toIndex
  ) {
    return slots;
  }
  const next = [...slots];
  const [moved] = next.splice(fromIndex, 1);
  next.splice(toIndex, 0, moved);
  return normalizeLanes(next);
}

export function normalizeLanes(slots: SlotState[]): SlotState[] {
  const splitIdx = slots.findIndex((s) => s.type === 'split');
  const mergeIdx = slots.findIndex((s) => s.type === 'merge');
  const hasPair = splitIdx !== -1 && mergeIdx !== -1 && splitIdx < mergeIdx;

  return slots.map((slot, i) => {
    if (!hasPair || i <= splitIdx || i >= mergeIdx) {
      return slot.lane === 'main' ? slot : { ...slot, lane: 'main' };
    }
    const lane = slot.lane === 'B' ? 'B' : 'A';
    return slot.lane === lane ? slot : { ...slot, lane };
  });
}

export function toggleParallelSplit(slots: SlotState[]): SlotState[] {
  const val = validateChain(slots);
  if (val.hasSplit) {
    // Remove split & merge, replace with empty slots at the end
    const filtered = slots.filter((s) => s.type !== 'split' && s.type !== 'merge');
    let counter = 1;
    while (filtered.length < MAX_SLOTS) {
      filtered.push(createSlot(`s_free_${Date.now()}_${counter++}`, 'empty', 'main', false));
    }
    return normalizeLanes(filtered);
  }

  // Insert Split at index 3 and Merge at index 6 if empty slots exist
  const nonRouting = slots.filter((s) => s.type !== 'split' && s.type !== 'merge');
  const emptyCount = nonRouting.filter((s) => s.type === 'empty').length;
  if (emptyCount < 2) {
    return slots;
  }

  // Remove two trailing empty slots
  const trimmed = [...nonRouting];
  for (let k = 0; k < 2; k++) {
    const lastEmpty = trimmed.map((s) => s.type).lastIndexOf('empty');
    if (lastEmpty !== -1) trimmed.splice(lastEmpty, 1);
  }

  const insertAt = Math.min(3, trimmed.length);
  trimmed.splice(insertAt, 0, createSlot(`split_${Date.now()}`, 'split', 'main', false));
  const mergeAt = Math.min(insertAt + 3, trimmed.length);
  trimmed.splice(mergeAt, 0, createSlot(`merge_${Date.now()}`, 'merge', 'main', false));

  return normalizeLanes(trimmed.slice(0, MAX_SLOTS));
}

export function getParamIndex(type: BlockType, key: string): number {
  const def = BLOCK_DEFINITIONS[type];
  return def.params.findIndex((p) => p.key === key);
}

/**
 * Applies a scene's bypass states and parameter overrides to the 16-slot chain
 * without altering chain topology (slot order, types, or A/B lanes).
 */
export function applySceneToSlots(
  slots: SlotState[],
  scene: SceneSnapshot,
  baseParamsBySlotId: Record<string, Record<string, number>>,
): SlotState[] {
  return slots.map((slot) => {
    const baseParams = baseParamsBySlotId[slot.id] ?? slot.params;
    const overrides = scene.paramOverrides[slot.id] ?? {};
    return {
      ...slot,
      bypassed: scene.bypassedBySlotId[slot.id] ?? slot.bypassed,
      params: { ...baseParams, ...overrides },
    };
  });
}

export function captureBaseParams(
  slots: SlotState[],
): Record<string, Record<string, number>> {
  const out: Record<string, Record<string, number>> = {};
  for (const slot of slots) {
    out[slot.id] = { ...slot.params };
  }
  return out;
}

export function renameScene(
  scenes: SceneSnapshot[],
  sceneIndex: number,
  name: string,
): SceneSnapshot[] {
  const trimmed = name.trim().slice(0, 24);
  if (!trimmed) return scenes;
  return scenes.map((sc, idx) => (idx === sceneIndex ? { ...sc, name: trimmed } : sc));
}

export function resetScene(
  scenes: SceneSnapshot[],
  sceneIndex: number,
  slots: SlotState[],
): SceneSnapshot[] {
  const defaultNames = ['Clean', 'Sub Groove', 'Synth Lead', 'Heavy Drive'];
  return scenes.map((sc, idx) => {
    if (idx !== sceneIndex) return sc;
    const bypassedBySlotId: Record<string, boolean> = {};
    for (const s of slots) {
      bypassedBySlotId[s.id] = s.type !== 'empty' && s.type !== 'split' && s.type !== 'merge' ? false : s.bypassed;
    }
    return {
      index: idx,
      name: defaultNames[idx] ?? `Scene ${idx + 1}`,
      bypassedBySlotId,
      paramOverrides: {},
    };
  });
}
