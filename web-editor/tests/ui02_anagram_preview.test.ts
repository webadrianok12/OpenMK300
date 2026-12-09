import { describe, expect, it } from 'vitest';
import {
  ANAGRAM_PALETTE,
  ANAGRAM_TUNER_SAMPLES,
  buildAnagramSnapshot,
  createAnagramExamplePreset,
  formatMidiNoteName,
  formatSignedCents,
} from '../src/model/anagramUiModel.ts';
import { applySceneToSlots } from '../src/model/chainState.ts';

describe('UI-02: Anagram Minimalist Stage UI Model', () => {
  it('filters out empty slots and preserves A/B split lanes in ab_split_bass example', () => {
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
    expect(snap.blocks.length).toBe(9);
    expect(snap.blocks.every((b) => b.type !== 'empty')).toBe(true);
    expect(snap.blocks.some((b) => b.label === 'SPLIT')).toBe(true);
    expect(snap.blocks.some((b) => b.label === 'MERGE')).toBe(true);
    expect(snap.blocks.some((b) => b.lane === 'A')).toBe(true);
    expect(snap.blocks.some((b) => b.lane === 'B')).toBe(true);
    expect(snap.blocks[0].selected).toBe(true);
  });

  it('supports linear chain without A/B split and omits empty slots', () => {
    const preset = createAnagramExamplePreset('linear_bass');
    const snap = buildAnagramSnapshot({
      view: 'chain',
      presetIndex: 2,
      presetName: preset.presetName,
      activeScene: 3,
      slots: preset.slots,
      selectedVisibleIndex: 99,
      tuner: ANAGRAM_TUNER_SAMPLES.silent.telemetry,
    });

    expect(snap.hasAbSplit).toBe(false);
    expect(snap.blocks.map((b) => b.label)).toEqual(['GATE', 'COMP', 'AMP', 'CAB', 'TUNER']);
    expect(snap.sceneNumber).toBe(4);
    expect(snap.selectedVisibleIndex).toBe(4);
    expect(snap.blocks[4].selected).toBe(true);
    expect(snap.showVolumeIndicator).toBe(false);
  });

  it('reflects Active vs Bypass toggling across Scenes 1..4', () => {
    const preset = createAnagramExamplePreset('linear_bass');
    // Scene 2 (index 1): bypass AMP (slot 2)
    preset.scenes[1].bypassedBySlotId[preset.slots[2].id] = true;
    const s2Slots = applySceneToSlots(preset.slots, preset.scenes[1], preset.baseParamsBySlotId);

    const snapS2 = buildAnagramSnapshot({
      view: 'chain',
      presetIndex: 0,
      presetName: preset.presetName,
      activeScene: 1,
      slots: s2Slots,
      selectedVisibleIndex: 2,
      tuner: ANAGRAM_TUNER_SAMPLES.a1_in_tune.telemetry,
    });

    expect(snapS2.sceneNumber).toBe(2);
    expect(snapS2.blocks[2].label).toBe('AMP');
    expect(snapS2.blocks[2].bypassed).toBe(true);
    expect(snapS2.blocks[2].selected).toBe(true);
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
