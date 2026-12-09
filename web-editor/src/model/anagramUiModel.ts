import { defaultParamsForBlock, type BlockType } from './dspSchema.ts';
import {
  captureBaseParams,
  createDefaultScenes,
  normalizeLanes,
  type SceneSnapshot,
  type SlotState,
} from './chainState.ts';

export const ANAGRAM_PALETTE = {
  bg: '#0B0D10',
  surface: '#161A22',
  text: '#F4F6FA',
  muted: '#6E7787',
  active: '#00E5A8',
  bypass: '#2A313D',
  splitA: '#38BDF8',
  splitB: '#F59E0B',
  tunerOk: '#22C55E',
  tunerOff: '#EF4444',
} as const;

export type AnagramViewMode = 'chain' | 'tuner';
export type AnagramLane = 'MAIN' | 'A' | 'B';
export type AnagramWindowKind = 'pair' | 'single-wide' | 'amp-cab-stack' | 'single' | 'ab-split';

export interface AnagramFocusWindow {
  windowIndex: number;
  kind: AnagramWindowKind;
  blocks: AnagramVisibleBlock[];
  laneABlocks?: AnagramVisibleBlock[];
  laneBBlocks?: AnagramVisibleBlock[];
  splitCapacity?: 1 | 2 | 3 | 4;
}

export interface AnagramTunerTelemetry {
  active: boolean;
  midiNote: number;
  freqHz: number;
  cents: number;
  confidence: number;
}

export interface AnagramVisibleBlock {
  slotIndex: number;
  visibleIndex: number;
  slot: SlotState;
  type: BlockType;
  label: string;
  lane: AnagramLane;
  bypassed: boolean;
  selected: boolean;
}

export interface AnagramSignalFlow {
  preBlocks: AnagramVisibleBlock[];
  laneABlocks: AnagramVisibleBlock[];
  laneBBlocks: AnagramVisibleBlock[];
  postBlocks: AnagramVisibleBlock[];
}

export interface AnagramTunerView {
  active: boolean;
  inTune: boolean;
  noteName: string;
  freqHz: number;
  cents: number;
  centsLabel: string;
  confidence: number;
}

export interface AnagramUiSnapshot {
  view: AnagramViewMode;
  presetIndex: number;
  presetName: string;
  sceneNumber: number; // 1..4
  hasAbSplit: boolean;
  showVolumeIndicator: false;
  blocks: AnagramVisibleBlock[];
  flow: AnagramSignalFlow;
  windows: AnagramFocusWindow[];
  activeWindowIndex: number;
  activeWindow: AnagramFocusWindow | null;
  fs2Block: AnagramVisibleBlock | null;
  fs3Block: AnagramVisibleBlock | null;
  selectedVisibleIndex: number;
  tuner: AnagramTunerView;
}

export type AnagramExampleId = 'linear_bass' | 'ab_split_bass' | 'synth_rig';

export const ANAGRAM_TUNER_SAMPLES: Record<string, { label: string; telemetry: AnagramTunerTelemetry }> = {
  a1_in_tune: {
    label: 'A1 (55.0 Hz · +1c)',
    telemetry: { active: true, midiNote: 33, freqHz: 55.03, cents: 1.0, confidence: 0.94 },
  },
  e1_flat: {
    label: 'E1 (41.0 Hz · -8c)',
    telemetry: { active: true, midiNote: 28, freqHz: 41.01, cents: -8.0, confidence: 0.91 },
  },
  b0_sharp: {
    label: 'B0 (31.1 Hz · +14c)',
    telemetry: { active: true, midiNote: 23, freqHz: 31.12, cents: 14.0, confidence: 0.88 },
  },
  silent: {
    label: 'Silent (---)',
    telemetry: { active: false, midiNote: -1, freqHz: 0.0, cents: 0.0, confidence: 0.0 },
  },
};

export function anagramSlotLabel(type: BlockType): string {
  switch (type) {
    case 'gain_eq': return 'EQ';
    case 'gate':    return 'GATE';
    case 'comp':    return 'COMP';
    case 'oc5':     return 'OCT';
    case 'pitch':   return 'PITCH';
    case 'synth':   return 'SYNTH';
    case 'cab_ir':  return 'CAB';
    case 'amp_nam': return 'AMP';
    case 'tuner':
    case 'split':
    case 'merge':
    case 'empty':
    default:        return '';
  }
}

export function formatMidiNoteName(midiNote: number, active: boolean): string {
  const notes = ['C', 'C#', 'D', 'D#', 'E', 'F', 'F#', 'G', 'G#', 'A', 'A#', 'B'];
  if (!active || midiNote < 0 || midiNote > 127) {
    return '---';
  }
  const pc = midiNote % 12;
  const oct = Math.floor(midiNote / 12) - 1;
  return `${notes[pc]}${oct}`;
}

export function formatSignedCents(cents: number): string {
  const rounded = Math.round(cents);
  return rounded >= 0 ? `+${rounded}c` : `${rounded}c`;
}

export function toggleTunerView(current: AnagramViewMode): AnagramViewMode {
  return current === 'tuner' ? 'chain' : 'tuner';
}

export function resolveFootswitchAction(
  currentView: AnagramViewMode,
  pressKind: 'short' | 'hold',
): 'toggle-tuner' | 'navigate-window' | 'none' {
  if (pressKind === 'hold') {
    return 'toggle-tuner';
  }
  return currentView === 'chain' ? 'navigate-window' : 'none';
}

export function splitBlocksIntoTwoRows(blocks: AnagramVisibleBlock[]): {
  row1: AnagramVisibleBlock[];
  row2: AnagramVisibleBlock[];
} {
  if (blocks.length <= 2) {
    return { row1: blocks, row2: [] };
  }
  const splitAt = Math.ceil(blocks.length / 2);
  return {
    row1: blocks.slice(0, splitAt),
    row2: blocks.slice(splitAt),
  };
}

export function computeAdaptiveWindows(blocks: AnagramVisibleBlock[]): AnagramFocusWindow[] {
  const windows: AnagramFocusWindow[] = [];
  let i = 0;

  while (i < blocks.length) {
    const cur = blocks[i];
    const next = i + 1 < blocks.length ? blocks[i + 1] : null;
    const afterNext = i + 2 < blocks.length ? blocks[i + 2] : null;

    if (cur.type === 'synth') {
      windows.push({
        windowIndex: windows.length,
        kind: 'single-wide',
        blocks: [cur],
      });
      i += 1;
      continue;
    }

    if (cur.type === 'amp_nam' && next?.type === 'cab_ir') {
      windows.push({
        windowIndex: windows.length,
        kind: 'amp-cab-stack',
        blocks: [cur, next],
      });
      i += 2;
      continue;
    }

    const nextStartsStack = next?.type === 'amp_nam' && afterNext?.type === 'cab_ir';
    if (next && next.type !== 'synth' && !nextStartsStack) {
      windows.push({
        windowIndex: windows.length,
        kind: 'pair',
        blocks: [cur, next],
      });
      i += 2;
      continue;
    }

    windows.push({
      windowIndex: windows.length,
      kind: 'single',
      blocks: [cur],
    });
    i += 1;
  }

  return windows;
}

export function computeSplitWindows(
  laneABlocks: AnagramVisibleBlock[],
  laneBBlocks: AnagramVisibleBlock[],
  startIndex = 0,
): AnagramFocusWindow[] {
  const maxLen = Math.max(laneABlocks.length, laneBBlocks.length, 1);
  const hasWideBlock =
    laneABlocks.some((b) => b.type === 'synth') ||
    laneBBlocks.some((b) => b.type === 'synth');

  const cap: 1 | 2 | 3 | 4 = hasWideBlock
    ? 1
    : maxLen >= 4
      ? 4
      : maxLen === 3
        ? 3
        : maxLen === 2
          ? 2
          : 1;

  const windows: AnagramFocusWindow[] = [];
  for (let offset = 0; offset < maxLen; offset += cap) {
    const sliceA = laneABlocks.slice(offset, offset + cap);
    const sliceB = laneBBlocks.slice(offset, offset + cap);
    windows.push({
      windowIndex: startIndex + windows.length,
      kind: 'ab-split',
      blocks: [...sliceA, ...sliceB],
      laneABlocks: sliceA,
      laneBBlocks: sliceB,
      splitCapacity: cap,
    });
  }
  return windows;
}

export function computeAdaptiveWindowsForFlow(
  flow: AnagramSignalFlow,
  hasAbSplit: boolean,
): AnagramFocusWindow[] {
  if (!hasAbSplit) {
    return computeAdaptiveWindows(flow.preBlocks);
  }

  const windows: AnagramFocusWindow[] = [];
  const pushLinear = (list: AnagramVisibleBlock[]) => {
    computeAdaptiveWindows(list).forEach((w) => {
      windows.push({ ...w, windowIndex: windows.length });
    });
  };

  pushLinear(flow.preBlocks);
  computeSplitWindows(flow.laneABlocks, flow.laneBBlocks, windows.length).forEach((w) => {
    windows.push({ ...w, windowIndex: windows.length });
  });
  pushLinear(flow.postBlocks);
  return windows;
}

export function buildAnagramSnapshot(params: {
  view: AnagramViewMode;
  presetIndex: number;
  presetName: string;
  activeScene: number;
  slots: SlotState[];
  selectedVisibleIndex: number;
  activeWindowIndex?: number;
  tuner: AnagramTunerTelemetry;
}): AnagramUiSnapshot {
  const blocks: AnagramVisibleBlock[] = [];
  const preBlocks: AnagramVisibleBlock[] = [];
  const laneABlocks: AnagramVisibleBlock[] = [];
  const laneBBlocks: AnagramVisibleBlock[] = [];
  const postBlocks: AnagramVisibleBlock[] = [];

  let splitIdx = params.slots.findIndex((s) => s.type === 'split');
  let mergeIdx = params.slots.findIndex((s) => s.type === 'merge');
  let hasAbSplit = splitIdx >= 0 && mergeIdx > splitIdx;

  params.slots.forEach((slot, idx) => {
    if (
      slot.type === 'empty' ||
      slot.type === 'split' ||
      slot.type === 'merge' ||
      slot.type === 'tuner'
    ) {
      return;
    }

    const lane: AnagramLane =
      slot.lane === 'A' ? 'A' : slot.lane === 'B' ? 'B' : 'MAIN';
    if (lane !== 'MAIN') {
      hasAbSplit = true;
    }

    const blk: AnagramVisibleBlock = {
      slotIndex: idx,
      visibleIndex: blocks.length,
      slot,
      type: slot.type,
      label: anagramSlotLabel(slot.type),
      lane,
      bypassed: slot.bypassed,
      selected: false,
    };
    blocks.push(blk);

    if (hasAbSplit && splitIdx >= 0 && mergeIdx > splitIdx) {
      if (idx < splitIdx) {
        preBlocks.push(blk);
      } else if (idx > mergeIdx) {
        postBlocks.push(blk);
      } else if (lane === 'B') {
        laneBBlocks.push(blk);
      } else {
        blk.lane = 'A';
        laneABlocks.push(blk);
      }
    } else if (lane === 'A') {
      laneABlocks.push(blk);
    } else if (lane === 'B') {
      laneBBlocks.push(blk);
    } else {
      preBlocks.push(blk);
    }
  });

  const flow: AnagramSignalFlow = {
    preBlocks,
    laneABlocks,
    laneBBlocks,
    postBlocks,
  };
  const windows = computeAdaptiveWindowsForFlow(flow, hasAbSplit);
  let activeWindowIdx = params.activeWindowIndex ?? 0;
  if (windows.length === 0) {
    activeWindowIdx = 0;
  } else {
    if (activeWindowIdx < 0) activeWindowIdx = 0;
    if (activeWindowIdx >= windows.length) activeWindowIdx = windows.length - 1;
  }

  const activeWindow = windows[activeWindowIdx] ?? null;
  let selectedIdx = params.selectedVisibleIndex;
  if (blocks.length === 0) {
    selectedIdx = 0;
  } else if (activeWindow && activeWindow.blocks.length > 0) {
    selectedIdx = activeWindow.blocks[0].visibleIndex;
    activeWindow.blocks.forEach((b) => {
      b.selected = true;
    });
  } else {
    if (selectedIdx < 0) selectedIdx = 0;
    if (selectedIdx >= blocks.length) selectedIdx = blocks.length - 1;
    blocks[selectedIdx].selected = true;
  }

  const fs2Block =
    activeWindow?.kind === 'ab-split'
      ? (activeWindow.laneABlocks?.[0] ?? null)
      : (activeWindow?.blocks[0] ?? null);
  const fs3Block =
    activeWindow?.kind === 'ab-split'
      ? (activeWindow.laneBBlocks?.[0] ?? null)
      : (activeWindow?.blocks[1] ?? null);

  const inTune =
    params.tuner.active &&
    params.tuner.confidence >= 0.5 &&
    Math.abs(params.tuner.cents) <= 2.0;

  return {
    view: params.view,
    presetIndex: params.presetIndex,
    presetName: params.presetName || 'MK300 BASS',
    sceneNumber: Math.max(1, Math.min(4, params.activeScene + 1)),
    hasAbSplit,
    showVolumeIndicator: false,
    blocks,
    flow,
    windows,
    activeWindowIndex: activeWindowIdx,
    activeWindow,
    fs2Block,
    fs3Block,
    selectedVisibleIndex: selectedIdx,
    tuner: {
      active: params.tuner.active,
      inTune,
      noteName: formatMidiNoteName(params.tuner.midiNote, params.tuner.active),
      freqHz: params.tuner.freqHz,
      cents: params.tuner.cents,
      centsLabel: params.tuner.active ? formatSignedCents(params.tuner.cents) : '',
      confidence: params.tuner.confidence,
    },
  };
}

function makeSlot(
  id: string,
  type: BlockType,
  bypassed = false,
  lane: 'main' | 'A' | 'B' = 'main',
): SlotState {
  return {
    id,
    type,
    bypassed,
    lane,
    params: defaultParamsForBlock(type),
  };
}

export function createAnagramExamplePreset(example: AnagramExampleId): {
  presetName: string;
  slots: SlotState[];
  baseParamsBySlotId: Record<string, Record<string, number>>;
  scenes: SceneSnapshot[];
} {
  let slots: SlotState[];
  let presetName: string;

  if (example === 'linear_bass') {
    presetName = 'Stage Linear';
    slots = [
      makeSlot('s0', 'gate', false),
      makeSlot('s1', 'comp', false),
      makeSlot('s2', 'amp_nam', false),
      makeSlot('s3', 'cab_ir', false),
      makeSlot('s4', 'tuner', true),
      ...Array.from({ length: 11 }, (_, i) => makeSlot(`s${i + 5}`, 'empty', false)),
    ];
  } else if (example === 'synth_rig') {
    presetName = 'Stage Bass Synth';
    slots = [
      makeSlot('s0', 'gate', false),
      makeSlot('s1', 'comp', false),
      makeSlot('s2', 'synth', false),
      makeSlot('s3', 'amp_nam', false),
      makeSlot('s4', 'cab_ir', false),
      makeSlot('s5', 'tuner', true),
      ...Array.from({ length: 10 }, (_, i) => makeSlot(`s${i + 6}`, 'empty', false)),
    ];
  } else {
    presetName = 'Stage A/B Split';
    slots = [
      makeSlot('s0', 'gate', false),
      makeSlot('s1', 'comp', false),
      makeSlot('s2', 'split', false),
      makeSlot('s3', 'amp_nam', false, 'A'),
      makeSlot('s4', 'oc5', false, 'B'),
      makeSlot('s5', 'gain_eq', true, 'B'),
      makeSlot('s6', 'merge', false),
      makeSlot('s7', 'cab_ir', false),
      makeSlot('s8', 'tuner', true),
      ...Array.from({ length: 7 }, (_, i) => makeSlot(`s${i + 9}`, 'empty', false)),
    ];
  }

  normalizeLanes(slots);
  return {
    presetName,
    slots,
    baseParamsBySlotId: captureBaseParams(slots),
    scenes: createDefaultScenes(slots),
  };
}
