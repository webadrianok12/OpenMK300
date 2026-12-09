import {
  ANAGRAM_TUNER_SAMPLES,
  buildAnagramSnapshot,
  type AnagramExampleId,
  type AnagramTunerTelemetry,
  type AnagramViewMode,
} from '../model/anagramUiModel.ts';
import type { SlotState } from '../model/chainState.ts';

export interface AnagramPreviewCallbacks {
  onToggleBlockBypass: (slotIndex: number) => void;
  onSelectScene: (sceneIndex: number) => void;
  onLoadExample: (example: AnagramExampleId) => void;
  onChangeView: (view: AnagramViewMode) => void;
  onChangeSelectedVisible: (nextIdx: number) => void;
  onSelectTunerSample: (sampleKey: string) => void;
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
  title.textContent = 'MK-300 Stage Display Simulator (Anagram Minimalist · NO-GO Hardware)';

  const exampleBtns = document.createElement('div');
  exampleBtns.className = 'anagram-toolbar-actions';

  const linearBtn = document.createElement('button');
  linearBtn.type = 'button';
  linearBtn.className = 'ghost-btn mini-btn';
  linearBtn.textContent = 'Example: Linear';
  linearBtn.addEventListener('click', () => params.callbacks.onLoadExample('linear_bass'));

  const splitBtn = document.createElement('button');
  splitBtn.type = 'button';
  splitBtn.className = 'ghost-btn mini-btn';
  splitBtn.textContent = 'Example: A/B Split';
  splitBtn.addEventListener('click', () => params.callbacks.onLoadExample('ab_split_bass'));

  const tunerToggleBtn = document.createElement('button');
  tunerToggleBtn.type = 'button';
  tunerToggleBtn.className = `ghost-btn mini-btn ${snap.view === 'tuner' ? 'active' : ''}`;
  tunerToggleBtn.textContent = snap.view === 'tuner' ? 'Back to Chain' : 'Tuner (On-Demand)';
  tunerToggleBtn.addEventListener('click', () =>
    params.callbacks.onChangeView(snap.view === 'tuner' ? 'chain' : 'tuner'),
  );

  exampleBtns.append(linearBtn, splitBtn, tunerToggleBtn);
  topRow.append(title, exampleBtns);

  // Simulated 480x320 LCD screen (strictly no volume indicator)
  const lcd = document.createElement('div');
  lcd.className = 'anagram-lcd';
  lcd.dataset.showVolume = String(snap.showVolumeIndicator);

  const lcdHeader = document.createElement('div');
  lcdHeader.className = 'anagram-lcd-header';

  const presetLabel = document.createElement('div');
  presetLabel.className = 'anagram-preset-label';
  presetLabel.textContent = `P${snap.presetIndex + 1} ${snap.presetName}`;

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

  lcdHeader.append(presetLabel, scenePills);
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
    const grid = document.createElement('div');
    grid.className = 'anagram-chain-grid';

    if (snap.blocks.length === 0) {
      const emptyMsg = document.createElement('div');
      emptyMsg.className = 'anagram-empty-msg';
      emptyMsg.textContent = 'CHAIN EMPTY';
      grid.append(emptyMsg);
    } else {
      snap.blocks.forEach((blk, visIdx) => {
        const card = document.createElement('button');
        card.type = 'button';
        card.className = [
          'anagram-block',
          blk.bypassed ? 'bypassed' : 'active',
          blk.selected ? 'selected' : '',
          blk.lane === 'A' ? 'lane-a' : blk.lane === 'B' ? 'lane-b' : '',
        ]
          .filter(Boolean)
          .join(' ');
        card.title = 'Click to select & toggle Active / Bypass';
        card.addEventListener('click', () => {
          params.callbacks.onChangeSelectedVisible(visIdx);
          params.callbacks.onToggleBlockBypass(blk.slotIndex);
        });

        const top = document.createElement('div');
        top.className = 'anagram-block-top';

        const nameEl = document.createElement('span');
        nameEl.className = 'anagram-block-name';
        nameEl.textContent = blk.label;

        top.append(nameEl);
        if (blk.lane !== 'MAIN') {
          const laneBadge = document.createElement('span');
          laneBadge.className = `anagram-lane-badge lane-${blk.lane.toLowerCase()}`;
          laneBadge.textContent = blk.lane;
          top.append(laneBadge);
        }

        const stateEl = document.createElement('div');
        stateEl.className = 'anagram-block-state';
        stateEl.textContent = blk.bypassed ? 'BYP' : 'ON';

        card.append(top, stateEl);
        grid.append(card);
      });
    }

    lcd.append(grid);
  }

  // Stage navigation controls (simulating hardware Dial/Footswitch actions without pin assumptions)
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
  toggleBypBtn.textContent = 'Toggle ON/BYP';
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

  panel.append(topRow, lcd, controls);
  return panel;
}
