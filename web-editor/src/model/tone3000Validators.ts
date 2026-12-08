/**
 * Validators for Tone3000 .nam captures (Lite/Feather/Nano) and 48 kHz .wav IRs.
 * Mirrors hardware static limits in core-dsp/include/dsp_amp_nam.h and dsp_cab_ir.h.
 */

export const NAM_MAX_WEIGHTS = 16384; // 64 KB float32 budget
export const NAM_WN_MAX_LAYERS = 16;
export const NAM_WN_MAX_CHANNELS = 8;
export const NAM_LSTM_MAX_LAYERS = 2;
export const NAM_LSTM_MAX_HIDDEN = 24;

export const CAB_IR_TARGET_SAMPLE_RATE = 48000;
export const CAB_IR_MAX_SAMPLES = 2048;

export interface NamValidationResult {
  valid: boolean;
  fileName: string;
  architecture: string;
  tier: 'Nano' | 'Feather' | 'Lite' | 'Unsupported';
  weightCount: number;
  budgetPct: number;
  warnings: string[];
  errors: string[];
}

export interface WavIrValidationResult {
  valid: boolean;
  fileName: string;
  sampleRate: number;
  channels: number;
  bitsPerSample: number;
  sampleCount: number;
  durationMs: number;
  needsResample: boolean;
  warnings: string[];
  errors: string[];
}

export function validateNamJson(jsonText: string, fileName: string): NamValidationResult {
  const warnings: string[] = [];
  const errors: string[] = [];

  let parsed: Record<string, unknown>;
  try {
    parsed = JSON.parse(jsonText) as Record<string, unknown>;
  } catch {
    return {
      valid: false,
      fileName,
      architecture: 'Invalid JSON',
      tier: 'Unsupported',
      weightCount: 0,
      budgetPct: 0,
      warnings,
      errors: ['File is not valid JSON.'],
    };
  }

  const arch = typeof parsed.architecture === 'string' ? parsed.architecture : 'Unknown';
  const weightsArr = Array.isArray(parsed.weights) ? parsed.weights : [];
  const weightCount = weightsArr.length;
  const budgetPct = Math.round((weightCount / NAM_MAX_WEIGHTS) * 100);

  if (weightCount === 0) {
    errors.push('No model weights array found in .nam file.');
  } else if (weightCount > NAM_MAX_WEIGHTS) {
    errors.push(
      `Model has ${weightCount} weights, exceeding AC792N static budget (${NAM_MAX_WEIGHTS}). Use Lite/Feather/Nano.`,
    );
  }

  const config = (parsed.config ?? {}) as Record<string, unknown>;
  let tier: NamValidationResult['tier'] = 'Unsupported';

  if (arch === 'WaveNet') {
    const layers = Array.isArray(config.layers) ? config.layers : [];
    const firstLayer = (layers[0] ?? {}) as Record<string, unknown>;
    const channels = typeof firstLayer.channels === 'number' ? firstLayer.channels : 0;
    const totalLayers = layers.reduce<number>((acc, l) => {
      const dilations = (l as Record<string, unknown>).dilations;
      return acc + (Array.isArray(dilations) ? dilations.length : 1);
    }, 0);

    if (channels > NAM_WN_MAX_CHANNELS) {
      errors.push(`WaveNet channels (${channels}) exceed max ${NAM_WN_MAX_CHANNELS}.`);
    }
    if (totalLayers > NAM_WN_MAX_LAYERS) {
      errors.push(`WaveNet layers (${totalLayers}) exceed max ${NAM_WN_MAX_LAYERS}.`);
    }

    if (errors.length === 0) {
      tier = channels <= 4 ? 'Nano' : channels <= 6 ? 'Feather' : 'Lite';
    }
  } else if (arch === 'LSTM') {
    const numLayers = typeof config.num_layers === 'number' ? config.num_layers : 1;
    const hiddenSize = typeof config.hidden_size === 'number' ? config.hidden_size : 0;
    if (numLayers > NAM_LSTM_MAX_LAYERS) {
      errors.push(`LSTM layers (${numLayers}) exceed max ${NAM_LSTM_MAX_LAYERS}.`);
    }
    if (hiddenSize > NAM_LSTM_MAX_HIDDEN) {
      errors.push(`LSTM hidden_size (${hiddenSize}) exceeds max ${NAM_LSTM_MAX_HIDDEN}.`);
    }
    if (errors.length === 0) {
      tier = hiddenSize <= 12 ? 'Nano' : hiddenSize <= 16 ? 'Feather' : 'Lite';
    }
  } else {
    errors.push(`Unsupported NAM architecture "${arch}" (supported: WaveNet, LSTM).`);
  }

  if (typeof parsed.sample_rate === 'number' && parsed.sample_rate !== 48000) {
    warnings.push(`Model trained at ${parsed.sample_rate} Hz (target is 48000 Hz).`);
  }

  return {
    valid: errors.length === 0,
    fileName,
    architecture: arch,
    tier,
    weightCount,
    budgetPct,
    warnings,
    errors,
  };
}

export function validateWavIr(buffer: ArrayBuffer, fileName: string): WavIrValidationResult {
  const warnings: string[] = [];
  const errors: string[] = [];

  if (buffer.byteLength < 44) {
    return {
      valid: false,
      fileName,
      sampleRate: 0,
      channels: 0,
      bitsPerSample: 0,
      sampleCount: 0,
      durationMs: 0,
      needsResample: false,
      warnings,
      errors: ['WAV file too small (< 44 bytes).'],
    };
  }

  const view = new DataView(buffer);
  const readStr = (offset: number, len: number): string => {
    let s = '';
    for (let i = 0; i < len; i++) {
      s += String.fromCharCode(view.getUint8(offset + i));
    }
    return s;
  };

  if (readStr(0, 4) !== 'RIFF' || readStr(8, 4) !== 'WAVE') {
    return {
      valid: false,
      fileName,
      sampleRate: 0,
      channels: 0,
      bitsPerSample: 0,
      sampleCount: 0,
      durationMs: 0,
      needsResample: false,
      warnings,
      errors: ['Invalid RIFF/WAVE header.'],
    };
  }

  let offset = 12;
  let audioFormat = 0;
  let channels = 0;
  let sampleRate = 0;
  let bitsPerSample = 0;
  let dataBytes = 0;

  while (offset + 8 <= buffer.byteLength) {
    const chunkId = readStr(offset, 4);
    const chunkSize = view.getUint32(offset + 4, true);
    const bodyOffset = offset + 8;

    if (chunkId === 'fmt ' && bodyOffset + 16 <= buffer.byteLength) {
      audioFormat = view.getUint16(bodyOffset, true);
      channels = view.getUint16(bodyOffset + 2, true);
      sampleRate = view.getUint32(bodyOffset + 4, true);
      bitsPerSample = view.getUint16(bodyOffset + 14, true);
    } else if (chunkId === 'data') {
      dataBytes = chunkSize;
    }

    offset = bodyOffset + chunkSize + (chunkSize % 2);
  }

  if (audioFormat !== 1 && audioFormat !== 3) {
    errors.push(`Unsupported WAV format (${audioFormat}); expected PCM or IEEE Float.`);
  }
  if (channels !== 1) {
    errors.push(`Expected mono IR (1 channel), got ${channels} channels.`);
  }

  const needsResample = sampleRate !== CAB_IR_TARGET_SAMPLE_RATE;
  if (needsResample) {
    warnings.push(
      `IR sample rate is ${sampleRate} Hz (48000 Hz required; resample needed before upload).`,
    );
  }

  const bytesPerSample = Math.max(1, bitsPerSample / 8);
  const sampleCount =
    channels > 0 ? Math.floor(dataBytes / (bytesPerSample * channels)) : 0;
  const durationMs = sampleRate > 0 ? (sampleCount / sampleRate) * 1000 : 0;

  if (sampleCount === 0) {
    errors.push('WAV data chunk is empty.');
  } else if (sampleCount > CAB_IR_MAX_SAMPLES) {
    warnings.push(
      `IR length (${sampleCount} smp) exceeds ${CAB_IR_MAX_SAMPLES} smp; will truncate to 2048 smp.`,
    );
  }

  return {
    valid: errors.length === 0,
    fileName,
    sampleRate,
    channels,
    bitsPerSample,
    sampleCount,
    durationMs: Number(durationMs.toFixed(2)),
    needsResample,
    warnings,
    errors,
  };
}

export interface PreparedNamPayload {
  archCode: number; // 1 = WaveNet, 2 = LSTM
  weightCount: number;
  bytes: Uint8Array;
}

export function prepareNamForUpload(
  jsonText: string,
  fileName: string,
): PreparedNamPayload {
  const validation = validateNamJson(jsonText, fileName);
  if (!validation.valid) {
    throw new Error(validation.errors[0] ?? 'Invalid .nam model');
  }
  const parsed = JSON.parse(jsonText) as { architecture: string; weights: number[] };
  const f32 = new Float32Array(parsed.weights);
  const bytes = new Uint8Array(f32.buffer, f32.byteOffset, f32.byteLength);
  return {
    archCode: parsed.architecture === 'LSTM' ? 2 : 1,
    weightCount: f32.length,
    bytes: new Uint8Array(bytes),
  };
}
