import { describe, expect, it } from 'vitest';
import {
  ANAGRAM_PALETTE,
  ANAGRAM_TUNER_SAMPLES,
  buildAnagramSnapshot,
  createAnagramExamplePreset,
  formatMidiNoteName,
  formatSignedCents,
  splitBlocksIntoTwoRows,
} from '../src/model/anagramUiModel.ts';
import { applySceneToSlots } from '../src/model/chainState.ts';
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
});
