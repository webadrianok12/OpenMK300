import {
  ANAGRAM_TUNER_SAMPLES,
  buildAnagramSnapshot,
  splitBlocksIntoTwoRows,
  type AnagramExampleId,
  type AnagramTunerTelemetry,
  type AnagramViewMode,
  type AnagramVisibleBlock,
} from '../model/anagramUiModel.ts';
import type { SlotState } from '../model/chainState.ts';
import { renderPedalSvg } from './pedalArtwork.ts';

export interface AnagramPreviewCallbacks {
  onToggleBlockBypass: (slotIndex: number) => void;
  onSelectScene: (sceneIndex: number) => void;
  onLoadExample: (example: AnagramExampleId) => void;
  onChangeView: (view: AnagramViewMode) => void;
  onChangeSelectedVisible: (nextIdx: number) => void;
  onSelectTunerSample: (sampleKey: string) => void;
}

function createBlockCard(
  blk: AnagramVisibleBlock,
  callbacks: AnagramPreviewCallbacks,
): HTMLButtonElement {
  const sizeClass =
    blk.type === 'amp_nam'
      ? 'size-amp'
      : blk.type === 'cab_ir'
        ? 'size-cab'
        : blk.type === 'synth'
          ? 'size-synth'
          : 'size-pedal';

  const card = document.createElement('button');
  card.type = 'button';
  card.className = [
    'anagram-pedal-btn',
    sizeClass,
    blk.bypassed ? 'bypassed' : 'active',
    blk.selected ? 'selected' : '',
    blk.lane === 'A' ? 'lane-a' : blk.lane === 'B' ? 'lane-b' : '',
  ]
    .filter(Boolean)
    .join(' ');
  card.title = `${blk.label} (${blk.bypassed ? 'Bypassed' : 'Active'}) · Click to toggle`;
  card.setAttribute('aria-pressed', String(!blk.bypassed));
  card.innerHTML = renderPedalSvg(blk.slot, blk.slotIndex, blk.lane !== 'MAIN');
  card.addEventListener('click', () => {
    callbacks.onChangeSelectedVisible(blk.visibleIndex);
    callbacks.onToggleBlockBypass(blk.slotIndex);
  });

  return card;
}

function createForkSvg(kind: 'split' | 'merge'): SVGSVGElement {
  const ns = 'http://www.w3.org/2000/svg';
  const svg = document.createElementNS(ns, 'svg');
  svg.setAttribute('viewBox', '0 0 24 88');
  svg.setAttribute('width', '24');
  svg.setAttribute('height', '88');
  svg.setAttribute('fill', 'none');
  svg.classList.add('anagram-fork-svg');

  const pathA = document.createElementNS(ns, 'path');
  const pathB = document.createElementNS(ns, 'path');

  if (kind === 'split') {
    pathA.setAttribute('d', 'M0 44 C10 44, 12 20, 24 20');
    pathB.setAttribute('d', 'M0 44 C10 44, 12 68, 24 68');
  } else {
    pathA.setAttribute('d', 'M0 20 C12 20, 14 44, 24 44');
    pathB.setAttribute('d', 'M0 68 C12 68, 14 44, 24 44');
  }

  pathA.setAttribute('stroke', '#38BDF8');
  pathA.setAttribute('stroke-width', '2');
  pathB.setAttribute('stroke', '#F59E0B');
  pathB.setAttribute('stroke-width', '2');

  svg.append(pathA, pathB);
  return svg;
}

export function renderAnagramPreviewPanel(params: {
  presetIndex: number;
  presetName: string;
  activeScene: number;
  slots: SlotState[];
  view: AnagramViewMode;
  selectedVisibleIndex: number;
  tunerSampleKey: string;
  tunerTelemetry: AnagramTunerTelemetry;
  callbacks: AnagramPreviewCallbacks;
}): HTMLElement {
  const snap = buildAnagramSnapshot({
    view: params.view,
    presetIndex: params.presetIndex,
    presetName: params.presetName,
    activeScene: params.activeScene,
    slots: params.slots,
    selectedVisibleIndex: params.selectedVisibleIndex,
    tuner: params.tunerTelemetry,
  });

  const panel = document.createElement('section');
  panel.className = 'anagram-preview-panel';
  panel.setAttribute('aria-label', 'MK-300 Anagram Stage UI Preview');

  const topRow = document.createElement('div');
  topRow.className = 'anagram-toolbar';

  const title = document.createElement('div');
  title.className = 'anagram-toolbar-title';
  title.textContent = 'MK-300 Stage Display (3.5" 480×320 · Anagram Minimalist · NO-GO)';

  const exampleBtns = document.createElement('div');
  exampleBtns.className = 'anagram-toolbar-actions';

  const linearBtn = document.createElement('button');
  linearBtn.type = 'button';
  linearBtn.className = 'ghost-btn mini-btn';
  linearBtn.textContent = 'Linear Rig';
  linearBtn.addEventListener('click', () => params.callbacks.onLoadExample('linear_bass'));

  const splitBtn = document.createElement('button');
  splitBtn.type = 'button';
  splitBtn.className = 'ghost-btn mini-btn';
  splitBtn.textContent = 'A/B Split Rig';
  splitBtn.addEventListener('click', () => params.callbacks.onLoadExample('ab_split_bass'));

  const tunerToggleBtn = document.createElement('button');
  tunerToggleBtn.type = 'button';
  tunerToggleBtn.className = `ghost-btn mini-btn ${snap.view === 'tuner' ? 'active' : ''}`;
  tunerToggleBtn.textContent = snap.view === 'tuner' ? 'Exit Tuner' : 'Tuner (On-Demand)';
  tunerToggleBtn.addEventListener('click', () =>
    params.callbacks.onChangeView(snap.view === 'tuner' ? 'chain' : 'tuner'),
  );

  exampleBtns.append(linearBtn, splitBtn, tunerToggleBtn);
  topRow.append(title, exampleBtns);

  // Hardware Bezel Frame (3.5" 480x320 aspect ratio, zero volume indicator)
  const bezel = document.createElement('div');
  bezel.className = 'anagram-bezel';

  const lcd = document.createElement('div');
  lcd.className = 'anagram-lcd';
  lcd.dataset.showVolume = String(snap.showVolumeIndicator);

  const lcdHeader = document.createElement('div');
  lcdHeader.className = 'anagram-lcd-header';

  const presetWrap = document.createElement('div');
  presetWrap.className = 'anagram-preset-wrap';

  const presetNum = document.createElement('span');
  presetNum.className = 'anagram-preset-num';
  presetNum.textContent = String(snap.presetIndex + 1).padStart(2, '0');

  const presetName = document.createElement('span');
  presetName.className = 'anagram-preset-name';
  presetName.textContent = snap.presetName;

  presetWrap.append(presetNum, presetName);

  const scenePills = document.createElement('div');
  scenePills.className = 'anagram-scene-pills';
  for (let sc = 1; sc <= 4; sc++) {
    const sBtn = document.createElement('button');
    sBtn.type = 'button';
    sBtn.className = `anagram-scene-pill ${snap.sceneNumber === sc ? 'active' : ''}`;
    sBtn.textContent = `S${sc}`;
    sBtn.addEventListener('click', () => params.callbacks.onSelectScene(sc - 1));
    scenePills.append(sBtn);
  }

  lcdHeader.append(presetWrap, scenePills);
  lcd.append(lcdHeader);

  if (snap.view === 'tuner') {
    const tunerView = document.createElement('div');
    tunerView.className = 'anagram-tuner-view';

    const tag = document.createElement('div');
    tag.className = 'anagram-tuner-tag';
    tag.textContent = 'TUNER';

    const noteEl = document.createElement('div');
    noteEl.className = `anagram-tuner-note ${
      !snap.tuner.active ? 'inactive' : snap.tuner.inTune ? 'in-tune' : 'off-tune'
    }`;
    noteEl.textContent = snap.tuner.noteName;

    const centsEl = document.createElement('div');
    centsEl.className = 'anagram-tuner-cents';
    centsEl.textContent = snap.tuner.active
      ? `${snap.tuner.centsLabel} · ${snap.tuner.freqHz.toFixed(1)} Hz`
      : 'Waiting for bass signal...';

    const meter = document.createElement('div');
    meter.className = 'anagram-tuner-meter';
    const needle = document.createElement('div');
    needle.className = `anagram-tuner-needle ${snap.tuner.inTune ? 'in-tune' : ''}`;
    const clampedCents = Math.max(-50, Math.min(50, snap.tuner.cents));
    needle.style.left = `${50 + clampedCents}%`;
    meter.append(needle);

    tunerView.append(tag, noteEl, meter, centsEl);
    lcd.append(tunerView);
  } else {
    const flowStage = document.createElement('div');
    flowStage.className = 'anagram-flow-stage';

    if (snap.blocks.length === 0) {
      const emptyMsg = document.createElement('div');
      emptyMsg.className = 'anagram-empty-msg';
      emptyMsg.textContent = 'CHAIN EMPTY';
      flowStage.append(emptyMsg);
    } else if (!snap.hasAbSplit) {
      const { row1, row2 } = splitBlocksIntoTwoRows(snap.blocks);
      const twoRowWrap = document.createElement('div');
      twoRowWrap.className = 'anagram-two-row-wrap';

      const lineRow1 = document.createElement('div');
      lineRow1.className = 'anagram-signal-row anagram-row-large';
      row1.forEach((blk) => lineRow1.append(createBlockCard(blk, params.callbacks)));
      twoRowWrap.append(lineRow1);

      if (row2.length > 0) {
        const connector = document.createElement('div');
        connector.className = 'anagram-row-connector';
        connector.setAttribute('aria-hidden', 'true');

        const lineRow2 = document.createElement('div');
        lineRow2.className = 'anagram-signal-row anagram-row-large';
        row2.forEach((blk) => lineRow2.append(createBlockCard(blk, params.callbacks)));
        twoRowWrap.append(connector, lineRow2);
      }

      flowStage.append(twoRowWrap);
    } else {
      const twoRowWrap = document.createElement('div');
      twoRowWrap.className = 'anagram-two-row-wrap';

      const flowRow1 = document.createElement('div');
      flowRow1.className = 'anagram-signal-row anagram-row-split';

      if (snap.flow.preBlocks.length > 0) {
        const preGroup = document.createElement('div');
        preGroup.className = 'anagram-inline-group';
        snap.flow.preBlocks.forEach((b) => preGroup.append(createBlockCard(b, params.callbacks)));
        flowRow1.append(preGroup);
      }

      flowRow1.append(createForkSvg('split'));

      const parallelWrap = document.createElement('div');
      parallelWrap.className = 'anagram-parallel-branches';

      const rowA = document.createElement('div');
      rowA.className = 'anagram-branch-row branch-a';
      const tagA = document.createElement('span');
      tagA.className = 'anagram-branch-tag a';
      tagA.textContent = 'A';
      rowA.append(tagA);
      if (snap.flow.laneABlocks.length > 0) {
        snap.flow.laneABlocks.forEach((b) => rowA.append(createBlockCard(b, params.callbacks)));
      } else {
        const thruA = document.createElement('span');
        thruA.className = 'anagram-branch-thru';
        thruA.textContent = 'DRY';
        rowA.append(thruA);
      }

      const rowB = document.createElement('div');
      rowB.className = 'anagram-branch-row branch-b';
      const tagB = document.createElement('span');
      tagB.className = 'anagram-branch-tag b';
      tagB.textContent = 'B';
      rowB.append(tagB);
      if (snap.flow.laneBBlocks.length > 0) {
        snap.flow.laneBBlocks.forEach((b) => rowB.append(createBlockCard(b, params.callbacks)));
      } else {
        const thruB = document.createElement('span');
        thruB.className = 'anagram-branch-thru';
        thruB.textContent = 'DRY';
        rowB.append(thruB);
      }

      parallelWrap.append(rowA, rowB);
      flowRow1.append(parallelWrap, createForkSvg('merge'));
      twoRowWrap.append(flowRow1);

      if (snap.flow.postBlocks.length > 0) {
        const connector = document.createElement('div');
        connector.className = 'anagram-row-connector';
        connector.setAttribute('aria-hidden', 'true');

        const flowRow2 = document.createElement('div');
        flowRow2.className = 'anagram-signal-row anagram-row-large';
        snap.flow.postBlocks.forEach((b) => flowRow2.append(createBlockCard(b, params.callbacks)));
        twoRowWrap.append(connector, flowRow2);
      }

      flowStage.append(twoRowWrap);
    }

    lcd.append(flowStage);
  }

  // Stage navigation / footswitch controls aligned directly below the 480x320 LCD
  const controls = document.createElement('div');
  controls.className = 'anagram-stage-controls';

  const prevBtn = document.createElement('button');
  prevBtn.type = 'button';
  prevBtn.className = 'ghost-btn mini-btn';
  prevBtn.textContent = '◀ Block';
  prevBtn.disabled = snap.blocks.length === 0;
  prevBtn.addEventListener('click', () => {
    if (snap.blocks.length === 0) return;
    const prev = (snap.selectedVisibleIndex - 1 + snap.blocks.length) % snap.blocks.length;
    params.callbacks.onChangeSelectedVisible(prev);
  });

  const nextBtn = document.createElement('button');
  nextBtn.type = 'button';
  nextBtn.className = 'ghost-btn mini-btn';
  nextBtn.textContent = 'Block ▶';
  nextBtn.disabled = snap.blocks.length === 0;
  nextBtn.addEventListener('click', () => {
    if (snap.blocks.length === 0) return;
    const next = (snap.selectedVisibleIndex + 1) % snap.blocks.length;
    params.callbacks.onChangeSelectedVisible(next);
  });

  const toggleBypBtn = document.createElement('button');
  toggleBypBtn.type = 'button';
  toggleBypBtn.className = 'ghost-btn mini-btn';
  toggleBypBtn.textContent = 'Toggle Active / Bypass';
  toggleBypBtn.disabled = snap.blocks.length === 0 || snap.view !== 'chain';
  toggleBypBtn.addEventListener('click', () => {
    const blk = snap.blocks[snap.selectedVisibleIndex];
    if (blk) params.callbacks.onToggleBlockBypass(blk.slotIndex);
  });

  controls.append(prevBtn, nextBtn, toggleBypBtn);

  if (snap.view === 'tuner') {
    const sampleSel = document.createElement('select');
    sampleSel.className = 'transport-select';
    sampleSel.setAttribute('aria-label', 'Tuner telemetry sample');
    Object.entries(ANAGRAM_TUNER_SAMPLES).forEach(([key, item]) => {
      const opt = document.createElement('option');
      opt.value = key;
      opt.textContent = item.label;
      opt.selected = key === params.tunerSampleKey;
      sampleSel.append(opt);
    });
    sampleSel.addEventListener('change', () => {
      params.callbacks.onSelectTunerSample(sampleSel.value);
    });
    controls.append(sampleSel);
  }

  bezel.append(lcd, controls);
  panel.append(topRow, bezel);
  return panel;
}
