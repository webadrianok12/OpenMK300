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
  reorderSlots,
  type SceneSnapshot,
  type SlotState,
  toggleParallelSplit,
  validateChain,
} from './model/chainState.ts';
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
  buildSceneSelectFrame,
  buildSlotBypassFrame,
  buildSlotReorderFrame,
  buildSlotSetTypeFrame,
  buildUploadChunkFrames,
  MsgType,
  msgTypeName,
} from './protocol/messages.ts';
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

interface AppState {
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
  logs: string[];
  namResult: NamValidationResult | null;
  namPayload: PreparedNamPayload | null;
  namUploadPct: number | null;
  irResult: WavIrValidationResult | null;
  irPayload: PreparedIrPayload | null;
  irUploadPct: number | null;
  dragFromIndex: number | null;
}

const adapters: Record<TransportKind, TransportAdapter> = {
  mock: new MockTransport(),
  webmidi: new WebMidiTransport(),
  webserial: new WebSerialTransport(),
};

const transportManager = new TransportManager(adapters);

const initialSlots = createDefaultChain();
const state: AppState = {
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
  namResult: null,
  namPayload: null,
  namUploadPct: null,
  irResult: null,
  irPayload: null,
  irUploadPct: null,
  dragFromIndex: null,
};

function pushLog(dir: 'TX' | 'RX' | 'SYS', text: string): void {
  const ts = new Date().toLocaleTimeString('en-US', { hour12: false });
  state.logs.unshift(`[${ts}] ${dir} ${text}`);
  if (state.logs.length > 40) state.logs.length = 40;
}

function nextSeq(): number {
  const s = state.seq;
  state.seq = (state.seq + 1) & 0xff;
  return s;
}

async function sendFrame(frame: Uint8Array, label: string): Promise<void> {
  if (transportManager.getStatus() !== 'connected') return;
  try {
    pushLog('TX', `${label} (${frame.length}B)`);
    await transportManager.send(frame);
  } catch (err) {
    const msg = err instanceof Error ? err.message : 'Send failed';
    pushLog('SYS', `ERR: ${msg}`);
  }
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
  } catch {
    pushLog('RX', `RAW (${frame.length}B)`);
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
  render();

  await sendFrame(
    buildNamUploadMetaFrame(nextSeq(), archCode, weightCount, bytes.length),
    `NAM_UPLOAD_META(weights=${weightCount}, bytes=${bytes.length})`,
  );

  const chunks = buildUploadChunkFrames(MsgType.NAM_UPLOAD_CHUNK, nextSeq(), bytes, 128);
  for (let i = 0; i < chunks.length; i++) {
    await sendFrame(chunks[i], `NAM_CHUNK(${i + 1}/${chunks.length})`);
    state.namUploadPct = Math.round(((i + 1) / Math.max(1, chunks.length)) * 100);
    if (i % 4 === 0 || i === chunks.length - 1) render();
  }
}

async function uploadIrToDevice(): Promise<void> {
  if (!state.irPayload) return;
  const { targetSampleRate, sampleCount, bytes } = state.irPayload;
  state.irUploadPct = 0;
  render();

  await sendFrame(
    buildIrUploadMetaFrame(nextSeq(), targetSampleRate, sampleCount, bytes.length),
    `IR_UPLOAD_META(${targetSampleRate}Hz, ${sampleCount}smp)`,
  );

  const chunks = buildUploadChunkFrames(MsgType.IR_UPLOAD_CHUNK, nextSeq(), bytes, 128);
  for (let i = 0; i < chunks.length; i++) {
    await sendFrame(chunks[i], `IR_CHUNK(${i + 1}/${chunks.length})`);
    state.irUploadPct = Math.round(((i + 1) / Math.max(1, chunks.length)) * 100);
    if (i % 4 === 0 || i === chunks.length - 1) render();
  }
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

  if (slot.bypassed) {
    const bypassBadge = document.createElement('span');
    bypassBadge.className = 'pedal-bypass-tag';
    bypassBadge.textContent = 'BYPASS';
    wrapper.append(bypassBadge);
  }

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
      state.namPayload = state.namResult.valid
        ? prepareNamForUpload(text, file.name)
        : null;
    } else {
      const buf = await file.arrayBuffer();
      state.irResult = validateWavIr(buf, file.name);
      state.irUploadPct = null;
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
    sendBtn.textContent =
      state.namUploadPct === 100
        ? 'Sent to MK-300'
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
    sendBtn.textContent =
      state.irUploadPct === 100
        ? 'Sent to MK-300'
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
  brand.innerHTML = `
    <span class="brand-mark">MK-300</span>
    <span class="preset-title">Bass Modern Rig</span>
  `;

  // 4-Scene Bar
  const sceneBar = document.createElement('nav');
  sceneBar.className = 'scene-bar';
  sceneBar.setAttribute('aria-label', 'Scenes');
  state.scenes.forEach((sc, idx) => {
    const btn = document.createElement('button');
    btn.type = 'button';
    btn.className = `scene-btn ${idx === state.activeScene ? 'active' : ''}`;
    btn.textContent = `${idx + 1} · ${sc.name}`;
    btn.addEventListener('click', () => selectScene(idx));
    sceneBar.append(btn);
  });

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

  pill.append(dot, sel);

  const logBtn = document.createElement('button');
  logBtn.type = 'button';
  logBtn.className = `ghost-btn ${state.showLog ? 'active' : ''}`;
  logBtn.textContent = 'SysEx Log';
  logBtn.addEventListener('click', () => {
    state.showLog = !state.showLog;
    render();
  });

  actions.append(pill, logBtn);
  topbar.append(brand, sceneBar, actions);

  shell.append(topbar, renderChainSection(), renderInspector());

  if (state.showLog) {
    const logBox = document.createElement('aside');
    logBox.className = 'protocol-log';
    logBox.innerHTML =
      state.logs.length > 0
        ? state.logs.map((l) => `<div class="log-line">${l}</div>`).join('')
        : '<div class="log-line">No SysEx frames yet.</div>';
    shell.append(logBox);
  }

  root.append(shell);
}

void connectTransport('mock');
