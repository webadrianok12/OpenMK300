import { describe, expect, it } from 'vitest';
import {
  ANAGRAM_PALETTE,
  ANAGRAM_TUNER_SAMPLES,
  buildAnagramSnapshot,
  computeSplitWindows,
  createAnagramExamplePreset,
  formatMidiNoteName,
  formatSignedCents,
  resolveFootswitchAction,
  splitBlocksIntoTwoRows,
  toggleTunerView,
} from '../src/model/anagramUiModel.ts';
import { applySceneToSlots } from '../src/model/chainState.ts';
import { defaultParamsForBlock } from '../src/model/dspSchema.ts';
import { renderPedalSvg } from '../src/ui/pedalArtwork.ts';

describe('UI-02b: Anagram Minimalist Signal-Flow UI Model', () => {
  it('omits empty/split/merge/tuner blocks and builds real A/B flow bifurcation', () => {
    const preset = createAnagramExamplePreset('ab_split_bass');
    const snap = buildAnagramSnapshot({
      view: 'chain',
      presetIndex: 0,
      presetName: preset.presetName,
      activeScene: 0,
      slots: preset.slots,
      selectedVisibleIndex: 0,
      tuner: ANAGRAM_TUNER_SAMPLES.a1_in_tune.telemetry,
    });

    expect(snap.showVolumeIndicator).toBe(false);
    expect(snap.hasAbSplit).toBe(true);
    expect(snap.blocks.map((b) => b.label)).toEqual(['GATE', 'COMP', 'AMP', 'OCT', 'EQ', 'CAB']);
    expect(
      snap.blocks.every(
        (b) => b.type !== 'empty' && b.type !== 'split' && b.type !== 'merge' && b.type !== 'tuner',
      ),
    ).toBe(true);

    expect(snap.flow.preBlocks.map((b) => b.label)).toEqual(['GATE', 'COMP']);
    expect(snap.flow.laneABlocks.map((b) => b.label)).toEqual(['AMP']);
    expect(snap.flow.laneBBlocks.map((b) => b.label)).toEqual(['OCT', 'EQ']);
    expect(snap.flow.postBlocks.map((b) => b.label)).toEqual(['CAB']);
    expect(snap.blocks[0].selected).toBe(true);
    const svg = renderPedalSvg(snap.blocks[0].slot, snap.blocks[0].slotIndex, false);
    expect(svg).toContain('<svg');
    expect(svg).toContain('GATE');
  });

  it('splits linear chains into 2 balanced rows for larger pedals', () => {
    const preset = createAnagramExamplePreset('linear_bass');
    const snap = buildAnagramSnapshot({
      view: 'chain',
      presetIndex: 0,
      presetName: preset.presetName,
      activeScene: 0,
      slots: preset.slots,
      selectedVisibleIndex: 0,
      tuner: ANAGRAM_TUNER_SAMPLES.silent.telemetry,
    });

    const twoRow = splitBlocksIntoTwoRows(snap.blocks);
    expect(twoRow.row1.map((b) => b.label)).toEqual(['GATE', 'COMP']);
    expect(twoRow.row2.map((b) => b.label)).toEqual(['AMP', 'CAB']);

    const smallRow = splitBlocksIntoTwoRows(snap.blocks.slice(0, 2));
    expect(smallRow.row1.length).toBe(2);
    expect(smallRow.row2.length).toBe(0);
  });

  it('frames Split A/B paired (A top, B bottom) from 1+1 up to max 4+4', () => {
    const abPreset = createAnagramExamplePreset('ab_split_bass');
    const abSnap = buildAnagramSnapshot({
      view: 'chain',
      presetIndex: 0,
      presetName: abPreset.presetName,
      activeScene: 0,
      slots: abPreset.slots,
      selectedVisibleIndex: 0,
      activeWindowIndex: 1,
      tuner: ANAGRAM_TUNER_SAMPLES.silent.telemetry,
    });

    // Window 0: [GATE, COMP], Window 1: A/B(1+2) with cap=2, Window 2: [CAB]
    expect(abSnap.windows.map((w) => w.kind)).toEqual(['pair', 'ab-split', 'single']);
    expect(abSnap.activeWindow?.kind).toBe('ab-split');
    expect(abSnap.activeWindow?.splitCapacity).toBe(2);
    expect(abSnap.activeWindow?.laneABlocks?.map((b) => b.label)).toEqual(['AMP']);
    expect(abSnap.activeWindow?.laneBBlocks?.map((b) => b.label)).toEqual(['OCT', 'EQ']);
    expect(abSnap.fs2Block?.label).toBe('AMP');
    expect(abSnap.fs3Block?.label).toBe('OCT');

    // 1+1 when wide Bass Synth block is inside split
    const mkBlock = (idx: number, type: 'gate' | 'comp' | 'synth' | 'oc5' | 'gain_eq', lane: 'A' | 'B') => ({
      slotIndex: idx,
      visibleIndex: idx,
      slot: { id: `b${idx}`, type, bypassed: false, lane, params: defaultParamsForBlock(type) },
      type,
      label: type.toUpperCase(),
      lane,
      bypassed: false,
      selected: false,
    });

    const split1x1 = computeSplitWindows(
      [mkBlock(0, 'synth', 'A'), mkBlock(1, 'comp', 'A')],
      [mkBlock(2, 'oc5', 'B')],
    );
    expect(split1x1.length).toBe(2);
    expect(split1x1[0].splitCapacity).toBe(1);
    expect(split1x1[0].laneABlocks?.length).toBe(1);
    expect(split1x1[0].laneBBlocks?.length).toBe(1);

    // 4+4 max per window, paging 5+5 into [4+4, 1+1]
    const laneA5 = [
      mkBlock(0, 'gate', 'A'),
      mkBlock(1, 'comp', 'A'),
      mkBlock(2, 'oc5', 'A'),
      mkBlock(3, 'gain_eq', 'A'),
      mkBlock(4, 'gate', 'A'),
    ];
    const laneB5 = [
      mkBlock(5, 'comp', 'B'),
      mkBlock(6, 'oc5', 'B'),
      mkBlock(7, 'gain_eq', 'B'),
      mkBlock(8, 'gate', 'B'),
      mkBlock(9, 'comp', 'B'),
    ];
    const split4x4 = computeSplitWindows(laneA5, laneB5);
    expect(split4x4.length).toBe(2);
    expect(split4x4[0].splitCapacity).toBe(4);
    expect(split4x4[0].laneABlocks?.length).toBe(4);
    expect(split4x4[0].laneBBlocks?.length).toBe(4);
    expect(split4x4[1].laneABlocks?.length).toBe(1);
    expect(split4x4[1].laneBBlocks?.length).toBe(1);
  });

  it('supports linear chain without A/B split and groups AMP+CAB into a stacked window', () => {
    const preset = createAnagramExamplePreset('linear_bass');
    const snap = buildAnagramSnapshot({
      view: 'chain',
      presetIndex: 2,
      presetName: preset.presetName,
      activeScene: 3,
      slots: preset.slots,
      selectedVisibleIndex: 0,
      activeWindowIndex: 99,
      tuner: ANAGRAM_TUNER_SAMPLES.silent.telemetry,
    });

    expect(snap.hasAbSplit).toBe(false);
    expect(snap.blocks.map((b) => b.label)).toEqual(['GATE', 'COMP', 'AMP', 'CAB']);
    expect(snap.windows.length).toBe(2);
    expect(snap.windows[0].kind).toBe('pair');
    expect(snap.windows[0].blocks.map((b) => b.label)).toEqual(['GATE', 'COMP']);
    expect(snap.windows[1].kind).toBe('amp-cab-stack');
    expect(snap.windows[1].blocks.map((b) => b.label)).toEqual(['AMP', 'CAB']);
    expect(snap.activeWindowIndex).toBe(1);
    expect(snap.fs2Block?.label).toBe('AMP');
    expect(snap.fs3Block?.label).toBe('CAB');
    expect(snap.sceneNumber).toBe(4);
    expect(snap.showVolumeIndicator).toBe(false);
  });

  it('frames wide Bass Synth block as single-wide window with FS2 focus', () => {
    const preset = createAnagramExamplePreset('synth_rig');
    const snap = buildAnagramSnapshot({
      view: 'chain',
      presetIndex: 0,
      presetName: preset.presetName,
      activeScene: 0,
      slots: preset.slots,
      selectedVisibleIndex: 0,
      activeWindowIndex: 1,
      tuner: ANAGRAM_TUNER_SAMPLES.silent.telemetry,
    });

    expect(snap.windows.map((w) => w.kind)).toEqual(['pair', 'single-wide', 'amp-cab-stack']);
    expect(snap.activeWindow?.kind).toBe('single-wide');
    expect(snap.fs2Block?.label).toBe('SYNTH');
    expect(snap.fs3Block).toBeNull();
  });

  it('reflects Active vs Bypass toggling across Scenes 1..4', () => {
    const preset = createAnagramExamplePreset('linear_bass');
    preset.scenes[1].bypassedBySlotId[preset.slots[2].id] = true;
    const s2Slots = applySceneToSlots(preset.slots, preset.scenes[1], preset.baseParamsBySlotId);

    const snapS2 = buildAnagramSnapshot({
      view: 'chain',
      presetIndex: 0,
      presetName: preset.presetName,
      activeScene: 1,
      slots: s2Slots,
      selectedVisibleIndex: 2,
      activeWindowIndex: 1,
      tuner: ANAGRAM_TUNER_SAMPLES.a1_in_tune.telemetry,
    });

    expect(snapS2.sceneNumber).toBe(2);
    expect(snapS2.fs2Block?.label).toBe('AMP');
    expect(snapS2.fs2Block?.bypassed).toBe(true);
    expect(snapS2.fs3Block?.label).toBe('CAB');
    expect(snapS2.fs3Block?.bypassed).toBe(false);
  });

  it('formats on-demand TUNER_TELEMETRY cleanly without polluting chain view', () => {
    const preset = createAnagramExamplePreset('linear_bass');
    const snapTuner = buildAnagramSnapshot({
      view: 'tuner',
      presetIndex: 0,
      presetName: preset.presetName,
      activeScene: 0,
      slots: preset.slots,
      selectedVisibleIndex: 0,
      tuner: ANAGRAM_TUNER_SAMPLES.a1_in_tune.telemetry,
    });

    expect(snapTuner.view).toBe('tuner');
    expect(snapTuner.tuner.active).toBe(true);
    expect(snapTuner.tuner.inTune).toBe(true);
    expect(snapTuner.tuner.noteName).toBe('A1');
    expect(snapTuner.tuner.centsLabel).toBe('+1c');
    expect(snapTuner.showVolumeIndicator).toBe(false);

    expect(formatMidiNoteName(28, true)).toBe('E1');
    expect(formatMidiNoteName(28, false)).toBe('---');
    expect(formatSignedCents(-8.2)).toBe('-8c');
    expect(ANAGRAM_PALETTE.bg).toBe('#0B0D10');
    expect(ANAGRAM_PALETTE.active).toBe('#00E5A8');
  });

  it('toggles Tuner via header shortcut and footswitch hold without affecting short-press nav', () => {
    let view = toggleTunerView('chain');
    expect(view).toBe('tuner');
    expect(resolveFootswitchAction('chain', 'hold')).toBe('toggle-tuner');
    expect(resolveFootswitchAction('tuner', 'hold')).toBe('toggle-tuner');
    expect(resolveFootswitchAction('chain', 'short')).toBe('navigate-window');
    expect(resolveFootswitchAction('tuner', 'short')).toBe('none');
    view = toggleTunerView(view);
    expect(view).toBe('chain');
  });
});
