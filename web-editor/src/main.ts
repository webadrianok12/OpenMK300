import './styles.css';
import {
  ADDABLE_BLOCK_TYPES,
  BLOCK_DEFINITIONS,
  type BlockType,
  defaultParamsForBlock,
} from './model/dspSchema.ts';
import {
  applySceneToSlots,
  captureBaseParams,
  createDefaultChain,
  createDefaultScenes,
  getParamIndex,
  normalizeLanes,
  renameScene,
  reorderSlots,
  resetScene,
  type SceneSnapshot,
  type SlotState,
  toggleParallelSplit,
  validateChain,
} from './model/chainState.ts';
import { exportPresetJson, importPresetJson } from './model/presetSerializer.ts';
import { prepareWavIrForUpload, type PreparedIrPayload } from './model/irResampler.ts';
import {
  type NamValidationResult,
  prepareNamForUpload,
  type PreparedNamPayload,
  validateNamJson,
  validateWavIr,
  type WavIrValidationResult,
} from './model/tone3000Validators.ts';
import { LiveParamScheduler } from './protocol/liveParamScheduler.ts';
import {
  buildChainSyncFrame,
  buildIrUploadMetaFrame,
  buildNamUploadMetaFrame,
  buildParamSetLiveFrame,
  buildPresetDumpDataFrame,
  buildPresetDumpReqFrame,
  buildSceneSelectFrame,
  buildSlotBypassFrame,
  buildSlotReorderFrame,
  buildSlotSetTypeFrame,
  buildUploadChunkFrames,
  MsgType,
  msgTypeName,
  parsePresetDumpDataPayload,
} from './protocol/messages.ts';
import { computeCrc16 } from './protocol/crc16.ts';
import { decodeSysExFrame, encodeSysExFrame } from './protocol/sysex7bit.ts';
import { MockTransport } from './transport/MockTransport.ts';
import type {
  TransportAdapter,
  TransportKind,
  TransportStatus,
} from './transport/TransportAdapter.ts';
import { TransportManager } from './transport/TransportManager.ts';
import { WebMidiTransport } from './transport/WebMidiTransport.ts';
import { WebSerialTransport } from './transport/WebSerialTransport.ts';
import { renderPedalSvg } from './ui/pedalArtwork.ts';
import { createPolyTuneDisplay, createRotaryKnob } from './ui/rotaryKnob.ts';
import {
  ANAGRAM_TUNER_SAMPLES,
  createAnagramExamplePreset,
  type AnagramExampleId,
  type AnagramViewMode,
} from './model/anagramUiModel.ts';
import { renderAnagramPreviewPanel } from './ui/anagramPreview.ts';

interface LogEntry {
  dir: 'TX' | 'RX' | 'SYS' | 'ERR';
  text: string;
}

interface AppState {
  presetName: string;
  slots: SlotState[];
  baseParamsBySlotId: Record<string, Record<string, number>>;
  scenes: SceneSnapshot[];
  activeScene: number;
  selectedSlotIndex: number;
  transportKind: TransportKind;
  transportStatus: TransportStatus;
  transportDetail: string;
  seq: number;
  showLog: boolean;
  logs: LogEntry[];
  protocolErrorCount: number;
  namResult: NamValidationResult | null;
  namPayload: PreparedNamPayload | null;
  namUploadPct: number | null;
  namTransferConfirmed: boolean;
  irResult: WavIrValidationResult | null;
  irPayload: PreparedIrPayload | null;
  irUploadPct: number | null;
  irTransferConfirmed: boolean;
  dragFromIndex: number | null;
  showAnagramPreview: boolean;
  anagramView: AnagramViewMode;
  anagramSelectedVisible: number;
  anagramTunerSampleKey: string;
}

const adapters: Record<TransportKind, TransportAdapter> = {
  mock: new MockTransport(),
  webmidi: new WebMidiTransport(),
  webserial: new WebSerialTransport(),
};

const transportManager = new TransportManager(adapters);

const initialSlots = createDefaultChain();
const state: AppState = {
  presetName: 'Bass Modern Rig',
  slots: initialSlots,
  baseParamsBySlotId: captureBaseParams(initialSlots),
  scenes: createDefaultScenes(initialSlots),
  activeScene: 0,
  selectedSlotIndex: 7, // AmpNAM selected by default
  transportKind: 'mock',
  transportStatus: 'disconnected',
  transportDetail: 'Initializing...',
  seq: 1,
  showLog: false,
  logs: [],
  protocolErrorCount: 0,
  namResult: null,
  namPayload: null,
  namUploadPct: null,
  namTransferConfirmed: false,
  irResult: null,
  irPayload: null,
  irUploadPct: null,
  irTransferConfirmed: false,
  dragFromIndex: null,
  showAnagramPreview: true,
  anagramView: 'chain',
  anagramSelectedVisible: 0,
  anagramTunerSampleKey: 'a1_in_tune',
};

const ackWaiters = new Map<number, { resolve: () => void; reject: (err: Error) => void }>();
let presetDumpWaiter: { resolve: () => void; reject: (err: Error) => void } | null = null;

function pushLog(dir: LogEntry['dir'], text: string): void {
  const ts = new Date().toLocaleTimeString('en-US', { hour12: false });
  state.logs.unshift({ dir, text: `[${ts}] ${dir} ${text}` });
  if (dir === 'ERR') state.protocolErrorCount += 1;
  if (state.logs.length > 60) state.logs.length = 60;
}

function nextSeq(): number {
  const s = state.seq;
  state.seq = (state.seq + 1) & 0xff;
  return s;
}

async function sendFrame(frame: Uint8Array, label: string): Promise<void> {
  if (transportManager.getStatus() !== 'connected') {
    pushLog('ERR', `TX blocked (disconnected): ${label}`);
    return;
  }
  try {
    pushLog('TX', `${label} (${frame.length}B)`);
    await transportManager.send(frame);
  } catch (err) {
    const msg = err instanceof Error ? err.message : 'Send failed';
    pushLog('ERR', `TX failed: ${msg}`);
  }
}

async function sendFrameWithAck(
  frame: Uint8Array,
  seq: number,
  label: string,
  timeoutMs = 1500,
): Promise<void> {
  if (transportManager.getStatus() !== 'connected') {
    throw new Error('Transport not connected');
  }
  const ackPromise = new Promise<void>((resolve, reject) => {
    const timer = setTimeout(() => {
      ackWaiters.delete(seq);
      const err = new Error(`ACK timeout for ${label} (seq=${seq})`);
      pushLog('ERR', err.message);
      reject(err);
    }, timeoutMs);
    ackWaiters.set(seq, {
      resolve: () => {
        clearTimeout(timer);
        resolve();
      },
      reject: (err) => {
        clearTimeout(timer);
        reject(err);
      },
    });
  });

  pushLog('TX', `${label} (${frame.length}B)`);
  await transportManager.send(frame);
  await ackPromise;
}

const liveParamScheduler = new LiveParamScheduler(25, (slotIndex, paramIndex, value) => {
  void sendFrame(
    buildParamSetLiveFrame(nextSeq(), slotIndex, paramIndex, value),
    `PARAM_SET_LIVE(slot=${slotIndex + 1}, p=${paramIndex}, v=${value})`,
  );
});

transportManager.onStatus((status, detail) => {
  state.transportStatus = status;
  state.transportDetail = detail ?? status;
  state.transportKind = transportManager.getActiveKind();
  render();
});

transportManager.onMessage((frame) => {
  try {
    const dec = decodeSysExFrame(frame);
    pushLog('RX', `${msgTypeName(dec.msgType)} seq=${dec.seq}`);

    if (dec.msgType === MsgType.ACK) {
      const waiter = ackWaiters.get(dec.seq);
      if (waiter) {
        ackWaiters.delete(dec.seq);
        waiter.resolve();
      }
    } else if (dec.msgType === MsgType.NACK) {
      const err = new Error(`Device NACK (seq=${dec.seq})`);
      pushLog('ERR', err.message);
      const waiter = ackWaiters.get(dec.seq);
      if (waiter) {
        ackWaiters.delete(dec.seq);
        waiter.reject(err);
      }
    } else if (dec.msgType === MsgType.PRESET_DUMP_DATA) {
      const json = parsePresetDumpDataPayload(dec.payload);
      const imported = importPresetJson(json);
      state.presetName = imported.name;
      state.slots = imported.slots;
      state.baseParamsBySlotId = imported.baseParamsBySlotId;
      state.scenes = imported.scenes;
      state.activeScene = imported.activeScene;
      pushLog('SYS', `Preset "${imported.name}" loaded from device`);
      presetDumpWaiter?.resolve();
      presetDumpWaiter = null;
      render();
    }
  } catch (err) {
    const msg = err instanceof Error ? err.message : 'Invalid SysEx / CRC error';
    pushLog('ERR', `RX Protocol Error: ${msg} (${frame.length}B)`);
  }
  if (state.showLog) render();
});

async function connectTransport(kind: TransportKind): Promise<void> {
  const result = await transportManager.connect(kind, { fallbackToMock: true });
  state.transportKind = result.activeKind;
  if (result.fellBackToMock && result.reason) {
    pushLog('SYS', `Fallback to Mock: ${result.reason}`);
  }
  await sendFrame(encodeSysExFrame(MsgType.PING, nextSeq()), 'PING');
  await syncFullChain();
  render();
}

async function syncFullChain(): Promise<void> {
  liveParamScheduler.flushAll();
  await sendFrame(
    buildChainSyncFrame(nextSeq(), state.activeScene, state.slots),
    `CHAIN_SYNC(scene=${state.activeScene + 1}, slots=${state.slots.length})`,
  );
}

function selectScene(sceneIndex: number): void {
  liveParamScheduler.flushAll();
  state.activeScene = sceneIndex;
  const scene = state.scenes[sceneIndex];
  if (scene) {
    state.slots = applySceneToSlots(state.slots, scene, state.baseParamsBySlotId);
  }
  void sendFrame(buildSceneSelectFrame(nextSeq(), sceneIndex), `SCENE_SELECT(${sceneIndex + 1})`);
  render();
}

function toggleBypass(slotIndex: number): void {
  const slot = state.slots[slotIndex];
  if (!slot || slot.type === 'empty') return;
  slot.bypassed = !slot.bypassed;
  const scene = state.scenes[state.activeScene];
  if (scene) {
    scene.bypassedBySlotId[slot.id] = slot.bypassed;
  }
  void sendFrame(
    buildSlotBypassFrame(nextSeq(), slotIndex, slot.bypassed),
    `SLOT_BYPASS(slot=${slotIndex + 1}, ${slot.bypassed ? 'OFF' : 'ON'})`,
  );
  render();
}

function moveSlot(fromIndex: number, toIndex: number): void {
  if (fromIndex === toIndex) return;
  state.slots = reorderSlots(state.slots, fromIndex, toIndex);
  if (state.selectedSlotIndex === fromIndex) {
    state.selectedSlotIndex = toIndex;
  }
  void sendFrame(
    buildSlotReorderFrame(nextSeq(), fromIndex, toIndex),
    `SLOT_REORDER(${fromIndex + 1} -> ${toIndex + 1})`,
  );
  render();
}

function setSlotBlockType(slotIndex: number, newType: BlockType): void {
  const slot = state.slots[slotIndex];
  if (!slot) return;
  slot.type = newType;
  slot.bypassed = false;
  slot.params = defaultParamsForBlock(newType);
  state.baseParamsBySlotId[slot.id] = { ...slot.params };
  const def = BLOCK_DEFINITIONS[newType];
  void sendFrame(
    buildSlotSetTypeFrame(nextSeq(), slotIndex, def.typeId),
    `SLOT_SET_TYPE(slot=${slotIndex + 1}, ${def.shortName})`,
  );
  render();
}

function toggleSlotLane(slotIndex: number): void {
  const slot = state.slots[slotIndex];
  if (!slot) return;
  slot.lane = slot.lane === 'B' ? 'A' : 'B';
  state.slots = normalizeLanes(state.slots);
  void syncFullChain();
  render();
}

function updateLiveParam(slotIndex: number, key: string, value: number): void {
  const slot = state.slots[slotIndex];
  if (!slot) return;
  slot.params[key] = value;

  const scene = state.scenes[state.activeScene];
  if (scene) {
    scene.paramOverrides[slot.id] ??= {};
    scene.paramOverrides[slot.id][key] = value;
  }

  const paramIndex = getParamIndex(slot.type, key);
  if (paramIndex >= 0) {
    liveParamScheduler.schedule(slotIndex, paramIndex, value);
  }
}

async function uploadNamToDevice(): Promise<void> {
  if (!state.namPayload) return;
  const { archCode, weightCount, bytes } = state.namPayload;
  state.namUploadPct = 0;
  state.namTransferConfirmed = false;
  render();

  try {
    const metaSeq = nextSeq();
    const crc16 = computeCrc16(bytes);
    await sendFrameWithAck(
      buildNamUploadMetaFrame(metaSeq, archCode, weightCount, bytes.length, crc16),
      metaSeq,
      `NAM_UPLOAD_META(mknam, weights=${weightCount}, bytes=${bytes.length}, crc=0x${crc16.toString(16).padStart(4, '0')})`,
    );

    const startSeq = nextSeq();
    const chunks = buildUploadChunkFrames(MsgType.NAM_UPLOAD_CHUNK, startSeq, bytes, 128);
    state.seq = (startSeq + chunks.length) & 0xff;
    for (let i = 0; i < chunks.length; i++) {
      const chunkSeq = (startSeq + i) & 0xff;
      await sendFrameWithAck(chunks[i], chunkSeq, `NAM_CHUNK(${i + 1}/${chunks.length})`);
      state.namUploadPct = Math.round(((i + 1) / Math.max(1, chunks.length)) * 100);
      if (i % 4 === 0 || i === chunks.length - 1) render();
    }
    state.namTransferConfirmed = true;
    pushLog('SYS', `NAM transfer confirmed (${weightCount} weights, CRC-16 OK)`);
  } catch (err) {
    const msg = err instanceof Error ? err.message : 'NAM transfer failed';
    pushLog('ERR', `NAM upload aborted: ${msg}`);
    state.namUploadPct = null;
  }
  render();
}

async function uploadIrToDevice(): Promise<void> {
  if (!state.irPayload) return;
  const { targetSampleRate, sampleCount, bytes } = state.irPayload;
  state.irUploadPct = 0;
  state.irTransferConfirmed = false;
  render();

  try {
    const metaSeq = nextSeq();
    await sendFrameWithAck(
      buildIrUploadMetaFrame(metaSeq, targetSampleRate, sampleCount, bytes.length),
      metaSeq,
      `IR_UPLOAD_META(${targetSampleRate}Hz, ${sampleCount}smp)`,
    );

    const startSeq = nextSeq();
    const chunks = buildUploadChunkFrames(MsgType.IR_UPLOAD_CHUNK, startSeq, bytes, 128);
    state.seq = (startSeq + chunks.length) & 0xff;
    for (let i = 0; i < chunks.length; i++) {
      const chunkSeq = (startSeq + i) & 0xff;
      await sendFrameWithAck(chunks[i], chunkSeq, `IR_CHUNK(${i + 1}/${chunks.length})`);
      state.irUploadPct = Math.round(((i + 1) / Math.max(1, chunks.length)) * 100);
      if (i % 4 === 0 || i === chunks.length - 1) render();
    }
    state.irTransferConfirmed = true;
    pushLog('SYS', `IR transfer confirmed (${targetSampleRate}Hz, ${sampleCount}smp, CRC-16 OK)`);
  } catch (err) {
    const msg = err instanceof Error ? err.message : 'IR transfer failed';
    pushLog('ERR', `IR upload aborted: ${msg}`);
    state.irUploadPct = null;
  }
  render();
}

async function pushPresetToDevice(): Promise<void> {
  liveParamScheduler.flushAll();
  const seq = nextSeq();
  try {
    await sendFrameWithAck(
      buildPresetDumpDataFrame(seq, state.presetName, state.activeScene, state.slots, state.scenes),
      seq,
      `PRESET_DUMP_DATA("${state.presetName}")`,
    );
    await syncFullChain();
    pushLog('SYS', `Preset "${state.presetName}" pushed to device`);
  } catch (err) {
    const msg = err instanceof Error ? err.message : 'Push preset failed';
    pushLog('ERR', msg);
  }
  render();
}

async function pullPresetFromDevice(): Promise<void> {
  if (transportManager.getStatus() !== 'connected') {
    pushLog('ERR', 'Cannot pull preset: transport disconnected');
    render();
    return;
  }
  const seq = nextSeq();
  const dumpPromise = new Promise<void>((resolve, reject) => {
    const timer = setTimeout(() => {
      presetDumpWaiter = null;
      const err = new Error('PRESET_DUMP_REQ timeout');
      pushLog('ERR', err.message);
      reject(err);
    }, 1500);
    presetDumpWaiter = {
      resolve: () => {
        clearTimeout(timer);
        resolve();
      },
      reject: (err) => {
        clearTimeout(timer);
        reject(err);
      },
    };
  });
  await sendFrame(buildPresetDumpReqFrame(seq), 'PRESET_DUMP_REQ');
  try {
    await dumpPromise;
  } catch {
    // Error already logged
  }
  render();
}

function handleExportPreset(): void {
  liveParamScheduler.flushAll();
  const json = exportPresetJson(state.presetName, state.activeScene, state.slots, state.scenes);
  const blob = new Blob([json], { type: 'application/json' });
  const url = URL.createObjectURL(blob);
  const a = document.createElement('a');
  const slug = state.presetName.toLowerCase().replace(/[^a-z0-9]+/g, '-').replace(/^-|-$/g, '') || 'preset';
  a.href = url;
  a.download = `${slug}.mk300.json`;
  a.click();
  URL.revokeObjectURL(url);
  pushLog('SYS', `Exported ${a.download}`);
  render();
}

async function handleImportPresetFile(file: File): Promise<void> {
  try {
    const text = await file.text();
    const imported = importPresetJson(text);
    state.presetName = imported.name;
    state.slots = imported.slots;
    state.baseParamsBySlotId = imported.baseParamsBySlotId;
    state.scenes = imported.scenes;
    state.activeScene = imported.activeScene;
    pushLog('SYS', `Imported preset "${imported.name}"`);
    await pushPresetToDevice();
  } catch (err) {
    const msg = err instanceof Error ? err.message : 'Invalid preset file';
    pushLog('ERR', `Import failed: ${msg}`);
  }
  render();
}

function handleRenameScene(sceneIndex: number): void {
  const current = state.scenes[sceneIndex]?.name ?? `Scene ${sceneIndex + 1}`;
  const next = window.prompt(`Rename Scene ${sceneIndex + 1}:`, current);
  if (next === null) return;
  state.scenes = renameScene(state.scenes, sceneIndex, next);
  pushLog('SYS', `Scene ${sceneIndex + 1} renamed to "${state.scenes[sceneIndex].name}"`);
  render();
}

function handleResetScene(sceneIndex: number): void {
  state.scenes = resetScene(state.scenes, sceneIndex, state.slots);
  if (state.activeScene === sceneIndex) {
    state.slots = applySceneToSlots(state.slots, state.scenes[sceneIndex], state.baseParamsBySlotId);
  }
  pushLog('SYS', `Scene ${sceneIndex + 1} reset`);
  void syncFullChain();
  render();
}

function attachDragHandlers(el: HTMLElement, index: number): void {
  el.draggable = true;
  el.dataset.index = String(index);

  el.addEventListener('click', () => {
    state.selectedSlotIndex = index;
    render();
  });

  el.addEventListener('dragstart', (e) => {
    state.dragFromIndex = index;
    if (e.dataTransfer) {
      e.dataTransfer.effectAllowed = 'move';
      e.dataTransfer.setData('text/plain', String(index));
    }
  });

  el.addEventListener('dragover', (e) => {
    e.preventDefault();
    el.classList.add('drag-over');
  });

  el.addEventListener('dragleave', () => {
    el.classList.remove('drag-over');
  });

  el.addEventListener('drop', (e) => {
    e.preventDefault();
    el.classList.remove('drag-over');
    if (state.dragFromIndex !== null && state.dragFromIndex !== index) {
      moveSlot(state.dragFromIndex, index);
    }
    state.dragFromIndex = null;
  });
}

function createSlotCard(slot: SlotState, index: number, inParallel: boolean): HTMLElement {
  const def = BLOCK_DEFINITIONS[slot.type];

  if (slot.type === 'empty') {
    const pad = document.createElement('button');
    pad.type = 'button';
    pad.className = `empty-pad ${index === state.selectedSlotIndex ? 'selected' : ''}`;
    pad.title = `Slot ${index + 1} (Empty)`;
    pad.textContent = '+';
    attachDragHandlers(pad, index);
    return pad;
  }

  const wrapper = document.createElement('div');
  const sizeClass =
    slot.type === 'amp_nam'
      ? 'size-amp'
      : slot.type === 'cab_ir'
        ? 'size-cab'
        : slot.type === 'synth'
          ? 'size-synth'
          : 'size-pedal';
  wrapper.className = `pedal-wrapper ${sizeClass}`;
  if (index === state.selectedSlotIndex) wrapper.classList.add('selected');
  if (slot.bypassed) wrapper.classList.add('bypassed');
  wrapper.style.setProperty('--pedal-accent', def.accent);
  wrapper.innerHTML = renderPedalSvg(slot, index, inParallel);

  // Transparent hit target over the unit's bypass control (power switch for Amp, LED for Cab, footswitch for pedals)
  const stompHit = document.createElement('button');
  stompHit.type = 'button';
  stompHit.className = `pedal-stomp-hit ${slot.type === 'amp_nam' ? 'hit-amp' : slot.type === 'cab_ir' ? 'hit-cab' : ''}`;
  stompHit.title = slot.bypassed ? `Engage ${def.shortName}` : `Bypass ${def.shortName}`;
  stompHit.setAttribute('aria-label', `Toggle bypass for ${def.shortName}`);
  stompHit.addEventListener('click', (e) => {
    e.stopPropagation();
    toggleBypass(index);
  });
  wrapper.append(stompHit);

  attachDragHandlers(wrapper, index);
  return wrapper;
}

function renderChainSection(): HTMLElement {
  const panel = document.createElement('section');
  panel.className = 'chain-stage';

  const validation = validateChain(state.slots);

  const header = document.createElement('div');
  header.className = 'stage-toolbar';

  const title = document.createElement('span');
  title.className = 'stage-label';
  title.textContent = 'Signal Chain · 16 Slots';

  const meta = document.createElement('div');
  meta.className = 'chain-meta';

  const syncBtn = document.createElement('button');
  syncBtn.type = 'button';
  syncBtn.className = 'ghost-btn';
  syncBtn.textContent = 'Sync Chain';
  syncBtn.addEventListener('click', () => {
    void syncFullChain();
  });

  const splitBtn = document.createElement('button');
  splitBtn.type = 'button';
  splitBtn.className = `ghost-btn ${validation.hasSplit ? 'active' : ''}`;
  splitBtn.textContent = validation.hasSplit ? 'Parallel A/B: ON' : 'Parallel A/B: OFF';
  splitBtn.addEventListener('click', () => {
    state.slots = toggleParallelSplit(state.slots);
    void syncFullChain();
    render();
  });

  meta.append(syncBtn, splitBtn);
  header.append(title, meta);

  const track = document.createElement('div');
  track.className = 'chain-track';

  if (validation.hasSplit) {
    const { splitIndex, mergeIndex } = validation;
    for (let i = 0; i <= splitIndex; i++) {
      track.append(createSlotCard(state.slots[i], i, false));
    }

    const parallelGroup = document.createElement('div');
    parallelGroup.className = 'parallel-group';

    const laneA = document.createElement('div');
    laneA.className = 'parallel-lane';
    const tagA = document.createElement('span');
    tagA.className = 'lane-tag';
    tagA.textContent = 'A';
    laneA.append(tagA);

    const laneB = document.createElement('div');
    laneB.className = 'parallel-lane';
    const tagB = document.createElement('span');
    tagB.className = 'lane-tag';
    tagB.textContent = 'B';
    laneB.append(tagB);

    let countA = 0;
    let countB = 0;
    for (let i = splitIndex + 1; i < mergeIndex; i++) {
      const slot = state.slots[i];
      if (slot.lane === 'B') {
        laneB.append(createSlotCard(slot, i, true));
        countB++;
      } else {
        laneA.append(createSlotCard(slot, i, true));
        countA++;
      }
    }

    if (countA === 0) {
      const emptyA = document.createElement('span');
      emptyA.className = 'lane-empty';
      emptyA.textContent = 'Direct A';
      laneA.append(emptyA);
    }
    if (countB === 0) {
      const emptyB = document.createElement('span');
      emptyB.className = 'lane-empty';
      emptyB.textContent = 'Direct B';
      laneB.append(emptyB);
    }

    parallelGroup.append(laneA, laneB);
    track.append(parallelGroup);

    for (let i = mergeIndex; i < state.slots.length; i++) {
      track.append(createSlotCard(state.slots[i], i, false));
    }
  } else {
    state.slots.forEach((slot, i) => {
      track.append(createSlotCard(slot, i, false));
    });
  }

  panel.append(header, track);
  return panel;
}

function renderTone3000Card(kind: 'nam' | 'ir'): HTMLElement {
  const card = document.createElement('div');
  card.className = 'context-strip';

  const row = document.createElement('div');
  row.className = 'context-row';

  const title = document.createElement('span');
  title.className = 'stage-label';
  title.textContent =
    kind === 'nam'
      ? 'Tone3000 NAM Loader (Lite / Feather / Nano · <= 16,384 weights)'
      : 'Tone3000 Cab IR Loader (48 kHz Mono · Auto-Resample 44.1 kHz)';

  const actions = document.createElement('div');
  actions.className = 'upload-actions';

  const label = document.createElement('label');
  label.className = 'file-drop-label';
  label.textContent = kind === 'nam' ? 'Select .nam File' : 'Select .wav IR';

  const input = document.createElement('input');
  input.type = 'file';
  input.accept = kind === 'nam' ? '.nam,.json' : '.wav';
  input.addEventListener('change', async () => {
    const file = input.files?.[0];
    if (!file) return;
    if (kind === 'nam') {
      const text = await file.text();
      state.namResult = validateNamJson(text, file.name);
      state.namUploadPct = null;
      state.namTransferConfirmed = false;
      state.namPayload = state.namResult.valid
        ? prepareNamForUpload(text, file.name)
        : null;
    } else {
      const buf = await file.arrayBuffer();
      state.irResult = validateWavIr(buf, file.name);
      state.irUploadPct = null;
      state.irTransferConfirmed = false;
      state.irPayload = state.irResult.valid ? await prepareWavIrForUpload(buf) : null;
    }
    render();
  });

  label.append(input);
  actions.append(label);

  if (kind === 'nam' && state.namPayload) {
    const sendBtn = document.createElement('button');
    sendBtn.type = 'button';
    sendBtn.className = 'ghost-btn active';
    sendBtn.textContent = state.namTransferConfirmed
      ? 'Sent to MK-300 (CRC OK)'
      : state.namUploadPct !== null
        ? `Sending ${state.namUploadPct}%`
        : 'Send .nam';
    sendBtn.addEventListener('click', () => void uploadNamToDevice());
    actions.append(sendBtn);
  }

  if (kind === 'ir' && state.irPayload) {
    const sendBtn = document.createElement('button');
    sendBtn.type = 'button';
    sendBtn.className = 'ghost-btn active';
    sendBtn.textContent = state.irTransferConfirmed
      ? 'Sent to MK-300 (CRC OK)'
      : state.irUploadPct !== null
        ? `Sending ${state.irUploadPct}%`
        : state.irPayload.resampled
          ? 'Resample 48k & Send'
          : 'Send IR';
    sendBtn.addEventListener('click', () => void uploadIrToDevice());
    actions.append(sendBtn);
  }

  row.append(title, actions);
  card.append(row);

  if (kind === 'nam' && state.namResult) {
    const r = state.namResult;
    const statusRow = document.createElement('div');
    statusRow.className = 'context-row';
    const badge = document.createElement('span');
    badge.className = `badge ${r.valid ? 'ok' : 'err'}`;
    badge.textContent = r.valid
      ? `${r.tier} · ${r.architecture} · ${r.weightCount} / 16,384 w (${r.budgetPct}%)`
      : `INVALID: ${r.errors[0] ?? 'Unsupported .nam'}`;
    const fname = document.createElement('span');
    fname.className = 'inspector-subtitle';
    fname.textContent = r.fileName;
    statusRow.append(fname, badge);

    const barTrack = document.createElement('div');
    barTrack.className = 'meter-bar-track';
    const barFill = document.createElement('div');
    barFill.className = `meter-bar-fill ${!r.valid ? 'err' : r.budgetPct > 85 ? 'warn' : ''}`;
    barFill.style.width = `${Math.min(100, r.budgetPct)}%`;
    barTrack.append(barFill);

    card.append(statusRow, barTrack);
  }

  if (kind === 'ir' && state.irResult) {
    const r = state.irResult;
    const statusRow = document.createElement('div');
    statusRow.className = 'context-row';
    const badge = document.createElement('span');
    badge.className = `badge ${!r.valid ? 'err' : r.needsResample ? 'warn' : 'ok'}`;
    const preparedText = state.irPayload?.resampled
      ? ` -> Prepared ${state.irPayload.targetSampleRate} Hz (${state.irPayload.sampleCount} smp)`
      : '';
    badge.textContent = r.valid
      ? `${r.sampleRate} Hz · ${r.sampleCount} smp (${r.durationMs} ms)${preparedText}`
      : `INVALID: ${r.errors[0] ?? 'Unsupported .wav'}`;
    const fname = document.createElement('span');
    fname.className = 'inspector-subtitle';
    fname.textContent = r.fileName;
    statusRow.append(fname, badge);
    card.append(statusRow);
  }

  return card;
}

function renderInspector(): HTMLElement {
  const panel = document.createElement('section');
  panel.className = 'inspector-dock';

  const slotIndex = state.selectedSlotIndex;
  const slot = state.slots[slotIndex];
  const def = BLOCK_DEFINITIONS[slot.type];
  const val = validateChain(state.slots);
  const isInsideParallel =
    val.hasSplit && slotIndex > val.splitIndex && slotIndex < val.mergeIndex;

  const header = document.createElement('div');
  header.className = 'inspector-header';

  const titleGroup = document.createElement('div');
  titleGroup.className = 'inspector-title-group';

  const dot = document.createElement('div');
  dot.className = 'inspector-dot';
  dot.style.background = def.accent;

  const titleWrap = document.createElement('div');
  const h2 = document.createElement('h2');
  h2.className = 'inspector-title';
  h2.textContent = `Slot ${String(slotIndex + 1).padStart(2, '0')} · ${def.fullName}`;

  titleWrap.append(h2);
  titleGroup.append(dot, titleWrap);

  const controls = document.createElement('div');
  controls.className = 'inspector-controls';

  if (slot.type !== 'split' && slot.type !== 'merge') {
    const typeSelect = document.createElement('select');
    typeSelect.className = 'block-select';
    typeSelect.setAttribute('aria-label', 'Block type');
    const emptyOpt = document.createElement('option');
    emptyOpt.value = 'empty';
    emptyOpt.textContent = 'Empty (Remove)';
    emptyOpt.selected = slot.type === 'empty';
    typeSelect.append(emptyOpt);

    for (const bt of ADDABLE_BLOCK_TYPES) {
      const opt = document.createElement('option');
      opt.value = bt;
      opt.textContent = BLOCK_DEFINITIONS[bt].fullName;
      opt.selected = slot.type === bt;
      typeSelect.append(opt);
    }
    typeSelect.addEventListener('change', () => {
      setSlotBlockType(slotIndex, typeSelect.value as BlockType);
    });
    controls.append(typeSelect);
  }

  if (isInsideParallel && slot.type !== 'empty') {
    const laneBtn = document.createElement('button');
    laneBtn.type = 'button';
    laneBtn.className = 'ghost-btn active';
    laneBtn.textContent = `Lane ${slot.lane}`;
    laneBtn.title = 'Switch between Parallel Path A and Path B';
    laneBtn.addEventListener('click', () => toggleSlotLane(slotIndex));
    controls.append(laneBtn);
  }

  const leftBtn = document.createElement('button');
  leftBtn.type = 'button';
  leftBtn.className = 'ghost-btn';
  leftBtn.textContent = '◀';
  leftBtn.disabled = slotIndex === 0;
  leftBtn.title = 'Move slot left';
  leftBtn.addEventListener('click', () => moveSlot(slotIndex, slotIndex - 1));

  const rightBtn = document.createElement('button');
  rightBtn.type = 'button';
  rightBtn.className = 'ghost-btn';
  rightBtn.textContent = '▶';
  rightBtn.disabled = slotIndex === state.slots.length - 1;
  rightBtn.title = 'Move slot right';
  rightBtn.addEventListener('click', () => moveSlot(slotIndex, slotIndex + 1));

  controls.append(leftBtn, rightBtn);

  if (slot.type !== 'empty') {
    const bypassBtn = document.createElement('button');
    bypassBtn.type = 'button';
    bypassBtn.className = `ghost-btn ${slot.bypassed ? '' : 'active'}`;
    bypassBtn.textContent = slot.bypassed ? 'Bypassed' : 'Active';
    bypassBtn.addEventListener('click', () => toggleBypass(slotIndex));
    controls.append(bypassBtn);
  }

  header.append(titleGroup, controls);
  panel.append(header);

  const consoleBody = document.createElement('div');
  consoleBody.className = 'console-body';

  if (slot.type === 'tuner') {
    const a4 = slot.params.a4_hz ?? 440;
    const muted = (slot.params.mute_when_active ?? 1) >= 0.5;
    consoleBody.append(createPolyTuneDisplay(a4, muted));
  }

  if (def.params.length > 0) {
    const grid = document.createElement('div');
    grid.className = 'knobs-row';

    for (const p of def.params) {
      const currentVal = slot.params[p.key] ?? p.defaultValue;
      const inputId = `param-${slot.id}-${p.key}`;

      if (p.kind === 'toggle') {
        const cell = document.createElement('div');
        cell.className = 'knob-cell';

        const lbl = document.createElement('span');
        lbl.className = 'knob-label';
        lbl.textContent = p.label;

        const isOn = currentVal >= 0.5;
        const sw = document.createElement('button');
        sw.type = 'button';
        sw.id = inputId;
        sw.className = `hw-toggle ${isOn ? 'on' : ''}`;
        sw.setAttribute('aria-pressed', String(isOn));
        sw.setAttribute('aria-label', p.label);
        sw.innerHTML = `
          <span class="hw-toggle-led"></span>
          <span class="hw-toggle-bat"></span>
        `;
        sw.addEventListener('click', () => {
          const next = isOn ? 0 : 1;
          updateLiveParam(slotIndex, p.key, next);
          render();
        });

        const valEl = document.createElement('span');
        valEl.className = 'knob-value';
        valEl.textContent = isOn ? 'ON' : 'OFF';

        cell.append(lbl, sw, valEl);
        grid.append(cell);
      } else if (p.kind === 'select' && p.options) {
        const cell = document.createElement('div');
        cell.className = 'knob-cell';

        const lbl = document.createElement('label');
        lbl.className = 'knob-label';
        lbl.htmlFor = inputId;
        lbl.textContent = p.label;

        const sel = document.createElement('select');
        sel.id = inputId;
        sel.className = 'block-select';
        for (const o of p.options) {
          const opt = document.createElement('option');
          opt.value = String(o.value);
          opt.textContent = o.label;
          opt.selected = o.value === currentVal;
          sel.append(opt);
        }
        sel.addEventListener('change', () => {
          updateLiveParam(slotIndex, p.key, Number(sel.value));
          render();
        });

        const selectedOpt = p.options.find((o) => o.value === currentVal);
        const valEl = document.createElement('span');
        valEl.className = 'knob-value';
        valEl.textContent = selectedOpt?.label ?? String(currentVal);

        cell.append(lbl, sel, valEl);
        grid.append(cell);
      } else {
        const knobEl = createRotaryKnob({
          id: inputId,
          label: p.label,
          unit: p.unit,
          min: p.min,
          max: p.max,
          step: p.step,
          value: currentVal,
          defaultValue: p.defaultValue,
          accent: slot.type === 'tuner' ? '#009FE3' : def.accent,
          onChange: (next) => {
            updateLiveParam(slotIndex, p.key, next);
            if (slot.type === 'tuner') {
              const calEl = consoleBody.querySelector('.polytune-telemetry .polytune-num:last-of-type');
              if (calEl) calEl.textContent = `A4 = ${next} Hz`;
            }
          },
        });
        grid.append(knobEl);
      }
    }
    consoleBody.append(grid);
  }

  panel.append(consoleBody);

  if (slot.type === 'amp_nam') {
    panel.append(renderTone3000Card('nam'));
  } else if (slot.type === 'cab_ir') {
    panel.append(renderTone3000Card('ir'));
  }

  return panel;
}

function render(): void {
  const root = document.getElementById('app');
  if (!root) return;
  root.innerHTML = '';

  const shell = document.createElement('div');
  shell.className = 'app-shell';

  // Topbar
  const topbar = document.createElement('header');
  topbar.className = 'topbar';

  const brand = document.createElement('div');
  brand.className = 'brand';

  const brandMark = document.createElement('span');
  brandMark.className = 'brand-mark';
  brandMark.textContent = 'MK-300';

  const presetTitleBtn = document.createElement('button');
  presetTitleBtn.type = 'button';
  presetTitleBtn.className = 'preset-title-btn';
  presetTitleBtn.title = 'Click to rename preset';
  presetTitleBtn.textContent = state.presetName;
  presetTitleBtn.addEventListener('click', () => {
    const next = window.prompt('Preset name:', state.presetName);
    if (next && next.trim()) {
      state.presetName = next.trim().slice(0, 32);
      render();
    }
  });

  const presetTools = document.createElement('div');
  presetTools.className = 'preset-tools';

  const exportBtn = document.createElement('button');
  exportBtn.type = 'button';
  exportBtn.className = 'ghost-btn mini-btn';
  exportBtn.textContent = 'Export';
  exportBtn.title = 'Export preset (.mk300.json)';
  exportBtn.addEventListener('click', () => handleExportPreset());

  const importLabel = document.createElement('label');
  importLabel.className = 'ghost-btn mini-btn file-btn';
  importLabel.textContent = 'Import';
  importLabel.title = 'Import preset (.mk300.json)';
  const importInput = document.createElement('input');
  importInput.type = 'file';
  importInput.accept = '.json,.mk300.json';
  importInput.addEventListener('change', () => {
    const file = importInput.files?.[0];
    if (file) void handleImportPresetFile(file);
  });
  importLabel.append(importInput);

  const pullBtn = document.createElement('button');
  pullBtn.type = 'button';
  pullBtn.className = 'ghost-btn mini-btn';
  pullBtn.textContent = 'Pull';
  pullBtn.title = 'Request full preset from device via SysEx';
  pullBtn.addEventListener('click', () => void pullPresetFromDevice());

  const pushBtn = document.createElement('button');
  pushBtn.type = 'button';
  pushBtn.className = 'ghost-btn mini-btn';
  pushBtn.textContent = 'Push';
  pushBtn.title = 'Send full preset to device via SysEx';
  pushBtn.addEventListener('click', () => void pushPresetToDevice());

  presetTools.append(exportBtn, importLabel, pullBtn, pushBtn);
  brand.append(brandMark, presetTitleBtn, presetTools);

  // 4-Scene Bar
  const sceneBar = document.createElement('nav');
  sceneBar.className = 'scene-bar';
  sceneBar.setAttribute('aria-label', 'Scenes');
  state.scenes.forEach((sc, idx) => {
    const btn = document.createElement('button');
    btn.type = 'button';
    btn.className = `scene-btn ${idx === state.activeScene ? 'active' : ''}`;
    btn.textContent = `${idx + 1} · ${sc.name}`;
    btn.title = 'Click to select · Double-click to rename';
    btn.addEventListener('click', () => selectScene(idx));
    btn.addEventListener('dblclick', () => handleRenameScene(idx));
    sceneBar.append(btn);
  });

  const renameSceneBtn = document.createElement('button');
  renameSceneBtn.type = 'button';
  renameSceneBtn.className = 'scene-util-btn';
  renameSceneBtn.textContent = '✎';
  renameSceneBtn.title = `Rename Scene ${state.activeScene + 1}`;
  renameSceneBtn.addEventListener('click', () => handleRenameScene(state.activeScene));

  const resetSceneBtn = document.createElement('button');
  resetSceneBtn.type = 'button';
  resetSceneBtn.className = 'scene-util-btn';
  resetSceneBtn.textContent = '↺';
  resetSceneBtn.title = `Reset Scene ${state.activeScene + 1}`;
  resetSceneBtn.addEventListener('click', () => handleResetScene(state.activeScene));

  sceneBar.append(renameSceneBtn, resetSceneBtn);

  // Transport & Log Toggle
  const actions = document.createElement('div');
  actions.className = 'topbar-actions';

  const pill = document.createElement('div');
  pill.className = 'transport-pill';
  pill.title = state.transportDetail;

  const dot = document.createElement('span');
  dot.className = `status-dot ${state.transportStatus}`;

  const sel = document.createElement('select');
  sel.className = 'transport-select';
  sel.setAttribute('aria-label', 'Transport adapter');
  (['mock', 'webmidi', 'webserial'] as TransportKind[]).forEach((k) => {
    const opt = document.createElement('option');
    opt.value = k;
    opt.textContent = adapters[k].label;
    opt.selected = state.transportKind === k;
    sel.append(opt);
  });
  sel.addEventListener('change', () => {
    void connectTransport(sel.value as TransportKind);
  });

  const detailSpan = document.createElement('span');
  detailSpan.className = 'transport-detail';
  detailSpan.textContent = state.transportDetail;

  pill.append(dot, sel, detailSpan);

  if (state.transportKind === 'webmidi') {
    const midiAdapter = adapters.webmidi as WebMidiTransport;
    const ports = midiAdapter.listPorts();
    if (ports.outputs.length > 1) {
      const portSel = document.createElement('select');
      portSel.className = 'transport-select';
      portSel.setAttribute('aria-label', 'MIDI Output Port');
      for (const p of ports.outputs) {
        const opt = document.createElement('option');
        opt.value = p.id;
        opt.textContent = p.name;
        portSel.append(opt);
      }
      portSel.addEventListener('change', () => {
        midiAdapter.selectPorts(portSel.value);
      });
      pill.append(portSel);
    }
  }

  const stageBtn = document.createElement('button');
  stageBtn.type = 'button';
  stageBtn.className = `ghost-btn ${state.showAnagramPreview ? 'active' : ''}`;
  stageBtn.textContent = 'Stage UI';
  stageBtn.title = 'Toggle MK-300 Anagram Minimalist Display Preview';
  stageBtn.addEventListener('click', () => {
    state.showAnagramPreview = !state.showAnagramPreview;
    render();
  });

  const logBtn = document.createElement('button');
  logBtn.type = 'button';
  logBtn.className = `ghost-btn ${state.showLog ? 'active' : ''}`;
  logBtn.textContent =
    state.protocolErrorCount > 0 ? `SysEx Log (${state.protocolErrorCount} err)` : 'SysEx Log';
  logBtn.addEventListener('click', () => {
    state.showLog = !state.showLog;
    render();
  });

  actions.append(pill, stageBtn, logBtn);
  topbar.append(brand, sceneBar, actions);

  shell.append(topbar);

  if (state.showAnagramPreview) {
    const sampleEntry =
      ANAGRAM_TUNER_SAMPLES[state.anagramTunerSampleKey] ?? ANAGRAM_TUNER_SAMPLES.a1_in_tune;
    shell.append(
      renderAnagramPreviewPanel({
        presetIndex: 0,
        presetName: state.presetName,
        activeScene: state.activeScene,
        slots: state.slots,
        view: state.anagramView,
        activeWindowIndex: state.anagramSelectedVisible,
        tunerSampleKey: state.anagramTunerSampleKey,
        tunerTelemetry: sampleEntry.telemetry,
        callbacks: {
          onToggleBlockBypass: (slotIndex) => toggleBypass(slotIndex),
          onSelectScene: (sceneIndex) => selectScene(sceneIndex),
          onLoadExample: (example: AnagramExampleId) => {
            const next = createAnagramExamplePreset(example);
            state.presetName = next.presetName;
            state.slots = next.slots;
            state.baseParamsBySlotId = next.baseParamsBySlotId;
            state.scenes = next.scenes;
            state.activeScene = 0;
            state.selectedSlotIndex = 0;
            state.anagramSelectedVisible = 0;
            state.anagramView = 'chain';
            void syncFullChain();
            render();
          },
          onChangeView: (view) => {
            state.anagramView = view;
            render();
          },
          onChangeActiveWindow: (nextWindowIdx) => {
            state.anagramSelectedVisible = nextWindowIdx;
            render();
          },
          onSelectTunerSample: (sampleKey) => {
            state.anagramTunerSampleKey = sampleKey;
            render();
          },
        },
      }),
    );
  }

  shell.append(renderChainSection(), renderInspector());

  if (state.showLog) {
    const logBox = document.createElement('aside');
    logBox.className = 'protocol-log';

    const logHeader = document.createElement('div');
    logHeader.className = 'log-header';
    const logTitle = document.createElement('span');
    logTitle.textContent = `SysEx / Protocol Diagnostics · Errors: ${state.protocolErrorCount}`;
    const clearBtn = document.createElement('button');
    clearBtn.type = 'button';
    clearBtn.className = 'ghost-btn mini-btn';
    clearBtn.textContent = 'Clear';
    clearBtn.addEventListener('click', () => {
      state.logs = [];
      state.protocolErrorCount = 0;
      render();
    });
    logHeader.append(logTitle, clearBtn);
    logBox.append(logHeader);

    if (state.logs.length > 0) {
      for (const entry of state.logs) {
        const line = document.createElement('div');
        line.className = `log-line log-${entry.dir.toLowerCase()}`;
        line.textContent = entry.text;
        logBox.append(line);
      }
    } else {
      const emptyLine = document.createElement('div');
      emptyLine.className = 'log-line';
      emptyLine.textContent = 'No SysEx frames yet.';
      logBox.append(emptyLine);
    }
    shell.append(logBox);
  }

  root.append(shell);
}

void connectTransport('mock');
