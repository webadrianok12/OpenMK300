import {
  ANAGRAM_TUNER_SAMPLES,
  buildAnagramSnapshot,
  resolveFootswitchAction,
  toggleTunerView,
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
  onChangeActiveWindow: (nextWindowIdx: number) => void;
  onSelectTunerSample: (sampleKey: string) => void;
}

function createFocusPedalCard(
  blk: AnagramVisibleBlock,
  footLabel: 'FS2' | 'FS3' | null,
  layoutMode: 'normal' | 'wide' | 'stack' | 'split',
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
    'anagram-focus-pedal',
    sizeClass,
    `mode-${layoutMode}`,
    blk.bypassed ? 'bypassed' : 'active',
    blk.lane === 'A' ? 'lane-a' : blk.lane === 'B' ? 'lane-b' : '',
  ]
    .filter(Boolean)
    .join(' ');
  const prefix = footLabel ? `${footLabel} · ` : '';
  card.title = `${prefix}${blk.label} (${blk.bypassed ? 'Bypassed' : 'Active'}) · Click to toggle`;
  card.setAttribute('aria-pressed', String(!blk.bypassed));

  if (footLabel) {
    const badge = document.createElement('span');
    badge.className = `anagram-fs-badge ${blk.bypassed ? 'bypassed' : 'active'}`;
    badge.textContent = blk.lane !== 'MAIN' ? `${footLabel} · ${blk.lane}` : footLabel;
    card.append(badge);
  }

  const svgHost = document.createElement('span');
  svgHost.className = 'anagram-pedal-svg-host';
  svgHost.innerHTML = renderPedalSvg(blk.slot, blk.slotIndex, blk.lane !== 'MAIN');

  card.append(svgHost);
  card.addEventListener('click', () => {
    callbacks.onToggleBlockBypass(blk.slotIndex);
  });

  return card;
}

export function renderAnagramPreviewPanel(params: {
  presetIndex: number;
  presetName: string;
  activeScene: number;
  slots: SlotState[];
  view: AnagramViewMode;
  activeWindowIndex: number;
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
    selectedVisibleIndex: 0,
    activeWindowIndex: params.activeWindowIndex,
    tuner: params.tunerTelemetry,
  });

  const panel = document.createElement('section');
  panel.className = 'anagram-preview-panel';
  panel.setAttribute('aria-label', 'MK-300 Anagram Stage UI Preview');

  const topRow = document.createElement('div');
  topRow.className = 'anagram-toolbar';

  const title = document.createElement('div');
  title.className = 'anagram-toolbar-title';
  title.textContent = 'MK-300 Stage Display (3.5" 480×320 · 4-Footswitch Adaptive Window · NO-GO)';

  const exampleBtns = document.createElement('div');
  exampleBtns.className = 'anagram-toolbar-actions';

  const linearBtn = document.createElement('button');
  linearBtn.type = 'button';
  linearBtn.className = 'ghost-btn mini-btn';
  linearBtn.textContent = 'Linear Rig';
  linearBtn.addEventListener('click', () => params.callbacks.onLoadExample('linear_bass'));

  const synthBtn = document.createElement('button');
  synthBtn.type = 'button';
  synthBtn.className = 'ghost-btn mini-btn';
  synthBtn.textContent = 'Synth + Amp/Cab';
  synthBtn.addEventListener('click', () => params.callbacks.onLoadExample('synth_rig'));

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
    params.callbacks.onChangeView(toggleTunerView(snap.view)),
  );

  exampleBtns.append(linearBtn, synthBtn, splitBtn, tunerToggleBtn);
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

  const headerRight = document.createElement('div');
  headerRight.className = 'anagram-header-right';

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

  const headerTunerBtn = document.createElement('button');
  headerTunerBtn.type = 'button';
  headerTunerBtn.className = `anagram-header-tuner-btn ${snap.view === 'tuner' ? 'active' : ''}`;
  headerTunerBtn.textContent = 'TUNER';
  headerTunerBtn.title = snap.view === 'tuner' ? 'Back to Chain' : 'Open Tuner (On-Demand)';
  headerTunerBtn.addEventListener('click', () =>
    params.callbacks.onChangeView(toggleTunerView(snap.view)),
  );

  headerRight.append(scenePills, headerTunerBtn);
  lcdHeader.append(presetWrap, headerRight);
  lcd.append(lcdHeader);

  if (snap.view === 'tuner') {
    const tunerView = document.createElement('div');
    tunerView.className = 'anagram-tuner-view';

    const tagRow = document.createElement('div');
    tagRow.className = 'anagram-tuner-tag-row';

    const tag = document.createElement('span');
    tag.className = 'anagram-tuner-tag';
    tag.textContent = 'TUNER';

    const statusBadge = document.createElement('span');
    statusBadge.className = `anagram-tuner-status ${
      !snap.tuner.active ? 'inactive' : snap.tuner.inTune ? 'in-tune' : 'off-tune'
    }`;
    statusBadge.textContent = !snap.tuner.active
      ? 'NO SIGNAL'
      : snap.tuner.inTune
        ? 'IN TUNE'
        : snap.tuner.cents < 0
          ? 'FLAT'
          : 'SHARP';

    tagRow.append(tag, statusBadge);

    const noteEl = document.createElement('div');
    noteEl.className = `anagram-tuner-note ${
      !snap.tuner.active ? 'inactive' : snap.tuner.inTune ? 'in-tune' : 'off-tune'
    }`;
    noteEl.textContent = snap.tuner.noteName;

    const meter = document.createElement('div');
    meter.className = 'anagram-tuner-meter';
    const centerTick = document.createElement('div');
    centerTick.className = 'anagram-tuner-center-tick';
    const needle = document.createElement('div');
    needle.className = `anagram-tuner-needle ${snap.tuner.inTune ? 'in-tune' : ''}`;
    const clampedCents = Math.max(-50, Math.min(50, snap.tuner.cents));
    needle.style.left = `${50 + clampedCents}%`;
    meter.append(centerTick, needle);

    const centsEl = document.createElement('div');
    centsEl.className = 'anagram-tuner-cents';
    centsEl.textContent = snap.tuner.active
      ? `${snap.tuner.centsLabel} · ${snap.tuner.freqHz.toFixed(1)} Hz`
      : 'Waiting for bass signal...';

    const tunerActions = document.createElement('div');
    tunerActions.className = 'anagram-tuner-actions';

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

    const backBtn = document.createElement('button');
    backBtn.type = 'button';
    backBtn.className = 'anagram-tuner-back-btn';
    backBtn.textContent = 'Back to Chain';
    backBtn.addEventListener('click', () => params.callbacks.onChangeView('chain'));

    tunerActions.append(sampleSel, backBtn);
    tunerView.append(tagRow, noteEl, meter, centsEl, tunerActions);
    lcd.append(tunerView);
  } else {
    const flowStage = document.createElement('div');
    flowStage.className = 'anagram-flow-stage';

    if (!snap.activeWindow || snap.activeWindow.blocks.length === 0) {
      const emptyMsg = document.createElement('div');
      emptyMsg.className = 'anagram-empty-msg';
      emptyMsg.textContent = 'CHAIN EMPTY';
      flowStage.append(emptyMsg);
    } else if (snap.activeWindow.kind === 'ab-split') {
      const cap = snap.activeWindow.splitCapacity ?? 2;
      const splitWrap = document.createElement('div');
      splitWrap.className = `anagram-split-window cap-${cap}`;

      const laneA = snap.activeWindow.laneABlocks ?? [];
      const rowA = document.createElement('div');
      rowA.className = 'anagram-branch-row branch-a anagram-split-lane';
      const tagA = document.createElement('span');
      tagA.className = 'anagram-branch-tag a';
      tagA.textContent = 'A';
      rowA.append(tagA);
      if (laneA.length === 0) {
        const directA = document.createElement('span');
        directA.className = 'anagram-branch-thru';
        directA.textContent = 'Direct A';
        rowA.append(directA);
      } else {
        laneA.forEach((b, idx) =>
          rowA.append(createFocusPedalCard(b, idx === 0 ? 'FS2' : null, 'split', params.callbacks)),
        );
      }

      const laneB = snap.activeWindow.laneBBlocks ?? [];
      const rowB = document.createElement('div');
      rowB.className = 'anagram-branch-row branch-b anagram-split-lane';
      const tagB = document.createElement('span');
      tagB.className = 'anagram-branch-tag b';
      tagB.textContent = 'B';
      rowB.append(tagB);
      if (laneB.length === 0) {
        const directB = document.createElement('span');
        directB.className = 'anagram-branch-thru';
        directB.textContent = 'Direct B';
        rowB.append(directB);
      } else {
        laneB.forEach((b, idx) =>
          rowB.append(createFocusPedalCard(b, idx === 0 ? 'FS3' : null, 'split', params.callbacks)),
        );
      }

      splitWrap.append(rowA, rowB);
      flowStage.append(splitWrap);
    } else if (snap.activeWindow.kind === 'amp-cab-stack') {
      const stack = document.createElement('div');
      stack.className = 'anagram-amp-cab-stack';
      const ampBlk = snap.activeWindow.blocks[0];
      const cabBlk = snap.activeWindow.blocks[1];
      stack.append(createFocusPedalCard(ampBlk, 'FS2', 'stack', params.callbacks));
      if (cabBlk) {
        stack.append(createFocusPedalCard(cabBlk, 'FS3', 'stack', params.callbacks));
      }
      flowStage.append(stack);
    } else if (snap.activeWindow.kind === 'single-wide') {
      const wideRow = document.createElement('div');
      wideRow.className = 'anagram-signal-row anagram-focus-row';
      wideRow.append(
        createFocusPedalCard(snap.activeWindow.blocks[0], 'FS2', 'wide', params.callbacks),
      );
      flowStage.append(wideRow);
    } else {
      const pairRow = document.createElement('div');
      pairRow.className = 'anagram-signal-row anagram-focus-row';
      pairRow.append(
        createFocusPedalCard(snap.activeWindow.blocks[0], 'FS2', 'normal', params.callbacks),
      );
      if (snap.activeWindow.blocks[1]) {
        pairRow.append(
          createFocusPedalCard(snap.activeWindow.blocks[1], 'FS3', 'normal', params.callbacks),
        );
      }
      flowStage.append(pairRow);
    }

    lcd.append(flowStage);

    // Compact chain window indicator (e.g. [GATE·COMP] [SYNTH] [AMP+CAB])
    if (snap.windows.length > 0) {
      const navStrip = document.createElement('div');
      navStrip.className = 'anagram-window-strip';
      if (snap.hasAbSplit) {
        const abTag = document.createElement('span');
        abTag.className = 'anagram-ab-pill';
        abTag.textContent = 'A/B';
        navStrip.append(abTag);
      }
      snap.windows.forEach((win) => {
        const pill = document.createElement('button');
        pill.type = 'button';
        pill.className = `anagram-win-pill ${win.windowIndex === snap.activeWindowIndex ? 'active' : ''}`;
        pill.textContent =
          win.kind === 'ab-split'
            ? `A/B(${win.laneABlocks?.length ?? 0}+${win.laneBBlocks?.length ?? 0})`
            : win.blocks.map((b) => b.label).join(win.kind === 'amp-cab-stack' ? '+' : '·');
        pill.addEventListener('click', () => params.callbacks.onChangeActiveWindow(win.windowIndex));
        navStrip.append(pill);
      });
      lcd.append(navStrip);
    }
  }

  // 4-Footswitch hardware bar aligned directly below the 480x320 LCD
  const fsBar = document.createElement('div');
  fsBar.className = 'anagram-footswitch-bar';

  const fs1Btn = document.createElement('button');
  fs1Btn.type = 'button';
  fs1Btn.className = 'anagram-fs-btn nav';
  fs1Btn.textContent = 'FS1 · ◀';
  fs1Btn.title = 'FS1: Previous chain window';
  fs1Btn.disabled = snap.windows.length <= 1 || snap.view !== 'chain';
  fs1Btn.addEventListener('click', () => {
    if (snap.windows.length <= 1) return;
    const prev = (snap.activeWindowIndex - 1 + snap.windows.length) % snap.windows.length;
    params.callbacks.onChangeActiveWindow(prev);
  });

  const fs2Blk = snap.fs2Block;
  const fs2Btn = document.createElement('button');
  fs2Btn.type = 'button';
  fs2Btn.className = `anagram-fs-btn toggle ${fs2Blk ? (fs2Blk.bypassed ? 'bypassed' : 'active') : ''}`;
  fs2Btn.textContent = fs2Blk ? `FS2 · ${fs2Blk.label}` : 'FS2 · —';
  fs2Btn.title = fs2Blk ? `FS2: Toggle ${fs2Blk.label} Active/Bypass` : 'FS2: Empty';
  fs2Btn.disabled = !fs2Blk || snap.view !== 'chain';
  fs2Btn.addEventListener('click', () => {
    if (fs2Blk) params.callbacks.onToggleBlockBypass(fs2Blk.slotIndex);
  });

  const fs3Blk = snap.fs3Block;
  const fs3Btn = document.createElement('button');
  fs3Btn.type = 'button';
  fs3Btn.className = `anagram-fs-btn toggle ${fs3Blk ? (fs3Blk.bypassed ? 'bypassed' : 'active') : ''}`;
  fs3Btn.textContent = fs3Blk ? `FS3 · ${fs3Blk.label}` : 'FS3 · —';
  fs3Btn.title = fs3Blk ? `FS3: Toggle ${fs3Blk.label} Active/Bypass` : 'FS3: Single-block window';
  fs3Btn.disabled = !fs3Blk || snap.view !== 'chain';
  fs3Btn.addEventListener('click', () => {
    if (fs3Blk) params.callbacks.onToggleBlockBypass(fs3Blk.slotIndex);
  });

  const fs4Btn = document.createElement('button');
  fs4Btn.type = 'button';
  fs4Btn.className = `anagram-fs-btn nav ${snap.view === 'tuner' ? 'tuner-hold-active' : ''}`;
  fs4Btn.textContent = snap.view === 'tuner' ? 'FS4 · Hold: Exit' : 'FS4 · ▶ (Hold)';
  fs4Btn.title = 'Short press: Next window · Hold (450ms): Toggle Tuner';

  let holdTimer: ReturnType<typeof setTimeout> | null = null;
  let holdTriggered = false;

  const clearHold = () => {
    if (holdTimer !== null) {
      clearTimeout(holdTimer);
      holdTimer = null;
    }
  };

  fs4Btn.addEventListener('pointerdown', () => {
    holdTriggered = false;
    clearHold();
    holdTimer = setTimeout(() => {
      holdTriggered = true;
      if (resolveFootswitchAction(snap.view, 'hold') === 'toggle-tuner') {
        params.callbacks.onChangeView(toggleTunerView(snap.view));
      }
    }, 450);
  });

  fs4Btn.addEventListener('pointerleave', clearHold);
  fs4Btn.addEventListener('pointercancel', clearHold);
  fs4Btn.addEventListener('pointerup', () => {
    clearHold();
    if (holdTriggered) {
      holdTriggered = false;
      return;
    }
    if (resolveFootswitchAction(snap.view, 'short') === 'navigate-window' && snap.windows.length > 1) {
      const next = (snap.activeWindowIndex + 1) % snap.windows.length;
      params.callbacks.onChangeActiveWindow(next);
    }
  });

  fsBar.append(fs1Btn, fs2Btn, fs3Btn, fs4Btn);

  bezel.append(lcd, fsBar);
  panel.append(topRow, bezel);
  return panel;
}
