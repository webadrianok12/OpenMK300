/**
 * Validators for Tone3000 .nam captures (Lite/Feather/Nano) and 48 kHz .wav IRs.
 * Mirrors hardware static limits in core-dsp/include/dsp_amp_nam.h and dsp_cab_ir.h.
 */

export const NAM_MAX_WEIGHTS = 16384; // 64 KB float32 budget
export const NAM_MKNAM_MAX_BYTES = 65536; // 64 KB total .mknam file limit in AC792N
export const NAM_MKNAM_MAGIC = 'MKNM';
export const NAM_MKNAM_VERSION = 1;
export const NAM_WN_MAX_LAYERS = 16;
export const NAM_WN_MAX_CHANNELS = 8;
export const NAM_WN_MAX_KERNEL = 3;
export const NAM_WN_RING_LEN = 256;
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
  } else if (weightsArr.some((w) => typeof w !== 'number' || !Number.isFinite(w))) {
    errors.push('Model weights contain non-finite values (NaN/Inf).');
  }

  const config = (parsed.config ?? {}) as Record<string, unknown>;
  let tier: NamValidationResult['tier'] = 'Unsupported';
  let mknamHeaderBytes = 32;

  if (arch === 'WaveNet') {
    const layers = Array.isArray(config.layers) ? config.layers : [];
    const firstLayer = (layers[0] ?? {}) as Record<string, unknown>;
    const channels = typeof firstLayer.channels === 'number' ? firstLayer.channels : 0;
    const kernelSize = typeof firstLayer.kernel_size === 'number' ? firstLayer.kernel_size : 3;
    const headSize = typeof firstLayer.head_size === 'number' ? firstLayer.head_size : 1;
    const dilationsRaw = Array.isArray(firstLayer.dilations) ? firstLayer.dilations : [];
    const totalLayers = layers.reduce<number>((acc, l) => {
      const dilations = (l as Record<string, unknown>).dilations;
      return acc + (Array.isArray(dilations) ? dilations.length : 1);
    }, 0);

    if (layers.length !== 1) {
      errors.push(`WaveNet must have exactly 1 uniform layer group (got ${layers.length}).`);
    }
    if (channels <= 0 || channels > NAM_WN_MAX_CHANNELS) {
      errors.push(`WaveNet channels (${channels}) must be 1..${NAM_WN_MAX_CHANNELS}.`);
    }
    if (totalLayers <= 0 || totalLayers > NAM_WN_MAX_LAYERS) {
      errors.push(`WaveNet layers (${totalLayers}) must be 1..${NAM_WN_MAX_LAYERS}.`);
    }
    if (kernelSize <= 0 || kernelSize > NAM_WN_MAX_KERNEL) {
      errors.push(`WaveNet kernel_size (${kernelSize}) must be 1..${NAM_WN_MAX_KERNEL}.`);
    }
    if (headSize !== 1) {
      errors.push(`WaveNet head_size (${headSize}) is unsupported (expected 1).`);
    }
    if (dilationsRaw.length === 0) {
      errors.push('WaveNet layer group is missing dilations array.');
    } else {
      for (const d of dilationsRaw) {
        if (
          typeof d !== 'number' ||
          !Number.isInteger(d) ||
          d <= 0 ||
          d * (kernelSize - 1) >= NAM_WN_RING_LEN
        ) {
          errors.push(`WaveNet dilation (${String(d)}) exceeds ring buffer (${NAM_WN_RING_LEN}).`);
          break;
        }
      }
    }

    mknamHeaderBytes = 32 + 4 + 4 * dilationsRaw.length;
    if (errors.length === 0) {
      tier = channels <= 4 ? 'Nano' : channels <= 6 ? 'Feather' : 'Lite';
    }
  } else if (arch === 'LSTM') {
    const numLayers = typeof config.num_layers === 'number' ? config.num_layers : 1;
    const hiddenSize = typeof config.hidden_size === 'number' ? config.hidden_size : 0;
    const inputSize = typeof config.input_size === 'number' ? config.input_size : 1;
    if (inputSize !== 1) {
      errors.push(`LSTM input_size (${inputSize}) is unsupported (expected 1).`);
    }
    if (numLayers <= 0 || numLayers > NAM_LSTM_MAX_LAYERS) {
      errors.push(`LSTM layers (${numLayers}) must be 1..${NAM_LSTM_MAX_LAYERS}.`);
    }
    if (hiddenSize <= 0 || hiddenSize > NAM_LSTM_MAX_HIDDEN) {
      errors.push(`LSTM hidden_size (${hiddenSize}) must be 1..${NAM_LSTM_MAX_HIDDEN}.`);
    }
    mknamHeaderBytes = 32;
    if (errors.length === 0) {
      tier = hiddenSize <= 12 ? 'Nano' : hiddenSize <= 16 ? 'Feather' : 'Lite';
    }
  } else {
    errors.push(`Unsupported NAM architecture "${arch}" (supported: WaveNet, LSTM).`);
  }

  const mknamTotalBytes = mknamHeaderBytes + weightCount * 4;
  if (weightCount > 0 && mknamTotalBytes > NAM_MKNAM_MAX_BYTES) {
    errors.push(
      `Packed .mknam size (${mknamTotalBytes} B) exceeds ${NAM_MKNAM_MAX_BYTES} B limit.`,
    );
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

/**
 * Packs a validated Tone3000 .nam JSON model into the .mknam ("MKNM") binary
 * format expected by fw-mk300 (fw_upload.c) and scripts/convert_nam.py.
 */
export function prepareNamForUpload(
  jsonText: string,
  fileName: string,
): PreparedNamPayload {
  const validation = validateNamJson(jsonText, fileName);
  if (!validation.valid) {
    throw new Error(validation.errors[0] ?? 'Invalid .nam model');
  }

  const parsed = JSON.parse(jsonText) as {
    architecture: string;
    config?: Record<string, unknown>;
    weights: number[];
  };
  const cfg = parsed.config ?? {};
  const weights = parsed.weights;
  const weightCount = weights.length;
  const isLstm = parsed.architecture === 'LSTM';
  const archCode = isLstm ? 2 : 1;

  let numLayers: number;
  let channelsOrHidden: number;
  let kernelSize: number;
  let gated = 0;
  let dilations: number[] = [];

  if (isLstm) {
    numLayers = typeof cfg.num_layers === 'number' ? cfg.num_layers : 1;
    channelsOrHidden = typeof cfg.hidden_size === 'number' ? cfg.hidden_size : 0;
    kernelSize = 1;
  } else {
    const layers = Array.isArray(cfg.layers) ? cfg.layers : [];
    const grp = (layers[0] ?? {}) as Record<string, unknown>;
    dilations = Array.isArray(grp.dilations) ? (grp.dilations as number[]) : [];
    numLayers = dilations.length;
    channelsOrHidden = typeof grp.channels === 'number' ? grp.channels : 0;
    kernelSize = typeof grp.kernel_size === 'number' ? grp.kernel_size : 3;
    gated = grp.gated ? 1 : 0;
  }

  const headerBytes = isLstm ? 32 : 32 + 4 + 4 * dilations.length;
  const totalBytes = headerBytes + weightCount * 4;
  if (totalBytes > NAM_MKNAM_MAX_BYTES) {
    throw new Error(
      `Packed .mknam size (${totalBytes} B) exceeds ${NAM_MKNAM_MAX_BYTES} B limit.`,
    );
  }

  const bytes = new Uint8Array(totalBytes);
  const view = new DataView(bytes.buffer);

  // 32-byte fixed header: "MKNM", version=1, arch, sample_rate=48000, layers, ch/hid, kernel, weights
  bytes[0] = NAM_MKNAM_MAGIC.charCodeAt(0);
  bytes[1] = NAM_MKNAM_MAGIC.charCodeAt(1);
  bytes[2] = NAM_MKNAM_MAGIC.charCodeAt(2);
  bytes[3] = NAM_MKNAM_MAGIC.charCodeAt(3);
  view.setUint32(4, NAM_MKNAM_VERSION, true);
  view.setUint32(8, archCode, true);
  view.setUint32(12, CAB_IR_TARGET_SAMPLE_RATE, true);
  view.setUint32(16, numLayers, true);
  view.setUint32(20, channelsOrHidden, true);
  view.setUint32(24, kernelSize, true);
  view.setUint32(28, weightCount, true);

  let pos = 32;
  if (!isLstm) {
    view.setUint32(pos, gated, true);
    pos += 4;
    for (let i = 0; i < dilations.length; i++) {
      view.setUint32(pos, dilations[i], true);
      pos += 4;
    }
  }

  for (let i = 0; i < weightCount; i++) {
    const w = weights[i];
    if (!Number.isFinite(w)) {
      throw new Error(`Non-finite weight at index ${i}`);
    }
    view.setFloat32(pos + i * 4, w, true);
  }

  return {
    archCode,
    weightCount,
    bytes,
  };
}
