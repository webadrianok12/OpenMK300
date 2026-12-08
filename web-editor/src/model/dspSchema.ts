export type BlockType =
  | 'empty'
  | 'gate'
  | 'comp'
  | 'oc5'
  | 'pitch'
  | 'synth'
  | 'amp_nam'
  | 'cab_ir'
  | 'tuner'
  | 'gain_eq'
  | 'split'
  | 'merge';

export type ParamKind = 'range' | 'toggle' | 'select';

export interface ParamDescriptor {
  key: string;
  label: string;
  unit: string;
  min: number;
  max: number;
  step: number;
  defaultValue: number;
  kind: ParamKind;
  options?: { value: number; label: string }[];
}

export interface BlockDefinition {
  type: BlockType;
  typeId: number;
  shortName: string;
  fullName: string;
  category: 'dynamics' | 'pitch' | 'amp' | 'routing' | 'utility' | 'empty';
  accent: string;
  params: ParamDescriptor[];
}

export const BLOCK_DEFINITIONS: Record<BlockType, BlockDefinition> = {
  empty: {
    type: 'empty',
    typeId: 0,
    shortName: 'Empty',
    fullName: 'Empty Slot',
    category: 'empty',
    accent: '#475569',
    params: [],
  },
  gain_eq: {
    type: 'gain_eq',
    typeId: 1,
    shortName: 'Gain/EQ',
    fullName: 'Gain & LPF',
    category: 'utility',
    accent: '#94a3b8',
    params: [
      { key: 'gain_db', label: 'Gain', unit: 'dB', min: -18, max: 18, step: 0.5, defaultValue: 0, kind: 'range' },
      { key: 'enable_eq', label: 'LPF Active', unit: '', min: 0, max: 1, step: 1, defaultValue: 0, kind: 'toggle' },
      { key: 'lpf_hz', label: 'LPF Cutoff', unit: 'Hz', min: 400, max: 16000, step: 50, defaultValue: 6000, kind: 'range' },
    ],
  },
  gate: {
    type: 'gate',
    typeId: 2,
    shortName: 'Gate',
    fullName: 'Noise Gate',
    category: 'dynamics',
    accent: '#38bdf8',
    params: [
      { key: 'open_db', label: 'Open Thresh', unit: 'dB', min: -70, max: -10, step: 0.5, defaultValue: -42, kind: 'range' },
      { key: 'close_db', label: 'Close Thresh', unit: 'dB', min: -80, max: -15, step: 0.5, defaultValue: -48, kind: 'range' },
      { key: 'attack_ms', label: 'Attack', unit: 'ms', min: 0.2, max: 20, step: 0.2, defaultValue: 1.0, kind: 'range' },
      { key: 'hold_ms', label: 'Hold', unit: 'ms', min: 5, max: 250, step: 5, defaultValue: 35, kind: 'range' },
      { key: 'release_ms', label: 'Release', unit: 'ms', min: 10, max: 500, step: 5, defaultValue: 110, kind: 'range' },
      { key: 'floor_db', label: 'Floor', unit: 'dB', min: -80, max: -12, step: 1, defaultValue: -72, kind: 'range' },
    ],
  },
  comp: {
    type: 'comp',
    typeId: 3,
    shortName: 'Comp',
    fullName: 'Bass Compressor',
    category: 'dynamics',
    accent: '#22d3ee',
    params: [
      { key: 'threshold_db', label: 'Threshold', unit: 'dB', min: -40, max: 0, step: 0.5, defaultValue: -18, kind: 'range' },
      { key: 'ratio', label: 'Ratio', unit: ':1', min: 1.5, max: 12, step: 0.5, defaultValue: 4.5, kind: 'range' },
      { key: 'attack_ms', label: 'Attack', unit: 'ms', min: 0.2, max: 50, step: 0.5, defaultValue: 1.5, kind: 'range' },
      { key: 'release_ms', label: 'Release', unit: 'ms', min: 20, max: 400, step: 5, defaultValue: 120, kind: 'range' },
      { key: 'makeup_db', label: 'Makeup', unit: 'dB', min: -6, max: 18, step: 0.5, defaultValue: 4, kind: 'range' },
      { key: 'sc_hpf_hz', label: 'SC HPF', unit: 'Hz', min: 0, max: 200, step: 5, defaultValue: 90, kind: 'range' },
      { key: 'mix', label: 'Mix', unit: '%', min: 0, max: 100, step: 1, defaultValue: 100, kind: 'range' },
    ],
  },
  oc5: {
    type: 'oc5',
    typeId: 4,
    shortName: 'OC-5',
    fullName: 'SubOctaver OC-5',
    category: 'pitch',
    accent: '#a78bfa',
    params: [
      {
        key: 'mode',
        label: 'Mode',
        unit: '',
        min: 0,
        max: 1,
        step: 1,
        defaultValue: 0,
        kind: 'select',
        options: [
          { value: 0, label: 'Vintage (OC-2)' },
          { value: 1, label: 'Clean (Poly/WSOLA)' },
        ],
      },
      { key: 'dry_level', label: 'Dry', unit: '%', min: 0, max: 100, step: 1, defaultValue: 85, kind: 'range' },
      { key: 'sub1_level', label: 'Sub -1', unit: '%', min: 0, max: 100, step: 1, defaultValue: 75, kind: 'range' },
      { key: 'sub2_level', label: 'Sub -2', unit: '%', min: 0, max: 100, step: 1, defaultValue: 20, kind: 'range' },
      { key: 'oct_up_level', label: 'Oct +1', unit: '%', min: 0, max: 100, step: 1, defaultValue: 0, kind: 'range' },
      { key: 'tone_hz', label: 'Oct+1 Tone', unit: 'Hz', min: 1000, max: 10000, step: 100, defaultValue: 5500, kind: 'range' },
    ],
  },
  pitch: {
    type: 'pitch',
    typeId: 5,
    shortName: 'Pitch',
    fullName: 'Pitch Shifter',
    category: 'pitch',
    accent: '#c084fc',
    params: [
      { key: 'semitones', label: 'Semitones', unit: 'st', min: -12, max: 12, step: 1, defaultValue: 12, kind: 'range' },
      { key: 'cents', label: 'Fine', unit: 'ct', min: -50, max: 50, step: 1, defaultValue: 0, kind: 'range' },
      { key: 'mix', label: 'Mix', unit: '%', min: 0, max: 100, step: 1, defaultValue: 50, kind: 'range' },
      { key: 'tone_hz', label: 'Tone LPF', unit: 'Hz', min: 800, max: 12000, step: 100, defaultValue: 5500, kind: 'range' },
    ],
  },
  synth: {
    type: 'synth',
    typeId: 6,
    shortName: 'BassSynth',
    fullName: 'Bass Synth Ladder',
    category: 'pitch',
    accent: '#f472b6',
    params: [
      { key: 'saw_level', label: 'Saw', unit: '%', min: 0, max: 100, step: 1, defaultValue: 65, kind: 'range' },
      { key: 'square_level', label: 'Square', unit: '%', min: 0, max: 100, step: 1, defaultValue: 35, kind: 'range' },
      { key: 'sub_level', label: 'Sub -1', unit: '%', min: 0, max: 100, step: 1, defaultValue: 80, kind: 'range' },
      { key: 'dry_level', label: 'Dry', unit: '%', min: 0, max: 100, step: 1, defaultValue: 20, kind: 'range' },
      { key: 'cutoff_hz', label: 'Cutoff', unit: 'Hz', min: 40, max: 4000, step: 10, defaultValue: 320, kind: 'range' },
      { key: 'resonance', label: 'Resonance', unit: '%', min: 0, max: 95, step: 1, defaultValue: 48, kind: 'range' },
      { key: 'env_amount', label: 'Env Mod', unit: '%', min: 0, max: 100, step: 1, defaultValue: 75, kind: 'range' },
      { key: 'env_decay_ms', label: 'Decay', unit: 'ms', min: 20, max: 1000, step: 10, defaultValue: 260, kind: 'range' },
    ],
  },
  amp_nam: {
    type: 'amp_nam',
    typeId: 8,
    shortName: 'AmpNAM',
    fullName: 'NAM Neural Amp',
    category: 'amp',
    accent: '#fb923c',
    params: [
      { key: 'input_gain_db', label: 'Input Drive', unit: 'dB', min: -18, max: 18, step: 0.5, defaultValue: 4, kind: 'range' },
      { key: 'bass_db', label: 'Bass', unit: 'dB', min: -12, max: 12, step: 0.5, defaultValue: 1.5, kind: 'range' },
      { key: 'mid_db', label: 'Mid', unit: 'dB', min: -12, max: 12, step: 0.5, defaultValue: -1.0, kind: 'range' },
      { key: 'treble_db', label: 'Treble', unit: 'dB', min: -12, max: 12, step: 0.5, defaultValue: 2.0, kind: 'range' },
      { key: 'output_db', label: 'Output', unit: 'dB', min: -18, max: 18, step: 0.5, defaultValue: 0, kind: 'range' },
      { key: 'mix', label: 'Mix', unit: '%', min: 0, max: 100, step: 1, defaultValue: 100, kind: 'range' },
    ],
  },
  cab_ir: {
    type: 'cab_ir',
    typeId: 7,
    shortName: 'CabIR',
    fullName: 'Cabinet IR (48 kHz)',
    category: 'amp',
    accent: '#f59e0b',
    params: [
      { key: 'hpf_hz', label: 'HPF', unit: 'Hz', min: 20, max: 200, step: 5, defaultValue: 45, kind: 'range' },
      { key: 'lpf_hz', label: 'LPF', unit: 'Hz', min: 2000, max: 16000, step: 100, defaultValue: 8500, kind: 'range' },
      { key: 'mix', label: 'Mix', unit: '%', min: 0, max: 100, step: 1, defaultValue: 100, kind: 'range' },
      { key: 'level_db', label: 'Level', unit: 'dB', min: -12, max: 12, step: 0.5, defaultValue: 0, kind: 'range' },
    ],
  },
  tuner: {
    type: 'tuner',
    typeId: 9,
    shortName: 'Tuner',
    fullName: 'Chromatic Bass Tuner',
    category: 'utility',
    accent: '#34d399',
    params: [
      { key: 'a4_hz', label: 'A4 Cal', unit: 'Hz', min: 432, max: 445, step: 1, defaultValue: 440, kind: 'range' },
      { key: 'mute_when_active', label: 'Mute Output', unit: '', min: 0, max: 1, step: 1, defaultValue: 1, kind: 'toggle' },
    ],
  },
  split: {
    type: 'split',
    typeId: 10,
    shortName: 'Split A/B',
    fullName: 'Parallel Split A/B',
    category: 'routing',
    accent: '#60a5fa',
    params: [],
  },
  merge: {
    type: 'merge',
    typeId: 12,
    shortName: 'Merge A/B',
    fullName: 'Parallel Merge A/B',
    category: 'routing',
    accent: '#60a5fa',
    params: [
      { key: 'mix_b', label: 'Path B Mix', unit: '%', min: 0, max: 100, step: 1, defaultValue: 50, kind: 'range' },
      { key: 'invert_phase_b', label: 'Phase B (Ø)', unit: '', min: 0, max: 1, step: 1, defaultValue: 0, kind: 'toggle' },
    ],
  },
};

export const ADDABLE_BLOCK_TYPES: BlockType[] = [
  'gate',
  'comp',
  'oc5',
  'pitch',
  'synth',
  'amp_nam',
  'cab_ir',
  'tuner',
  'gain_eq',
];

export function defaultParamsForBlock(type: BlockType): Record<string, number> {
  const def = BLOCK_DEFINITIONS[type];
  const out: Record<string, number> = {};
  for (const p of def.params) {
    out[p.key] = p.defaultValue;
  }
  return out;
}
