import { CAB_IR_MAX_SAMPLES, CAB_IR_TARGET_SAMPLE_RATE } from './tone3000Validators.ts';

export interface PreparedIrPayload {
  originalSampleRate: number;
  targetSampleRate: number;
  resampled: boolean;
  sampleCount: number;
  samples: Float32Array;
  bytes: Uint8Array;
}

/**
 * Decodes PCM (16/24/32-bit) or IEEE Float (32-bit) mono WAV data into Float32Array [-1..1].
 */
export function decodeMonoWavSamples(buffer: ArrayBuffer): {
  sampleRate: number;
  samples: Float32Array;
} {
  const view = new DataView(buffer);
  const readStr = (offset: number, len: number): string => {
    let s = '';
    for (let i = 0; i < len; i++) s += String.fromCharCode(view.getUint8(offset + i));
    return s;
  };

  if (buffer.byteLength < 44 || readStr(0, 4) !== 'RIFF' || readStr(8, 4) !== 'WAVE') {
    throw new Error('Invalid RIFF/WAVE file');
  }

  let offset = 12;
  let audioFormat = 0;
  let channels = 0;
  let sampleRate = 0;
  let bitsPerSample = 0;
  let dataOffset = 0;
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
      dataOffset = bodyOffset;
      dataBytes = Math.min(chunkSize, buffer.byteLength - bodyOffset);
    }
    offset = bodyOffset + chunkSize + (chunkSize % 2);
  }

  if (channels !== 1) {
    throw new Error(`Expected mono WAV (1 channel), got ${channels}`);
  }
  if (dataOffset === 0 || dataBytes === 0) {
    throw new Error('WAV data chunk missing or empty');
  }

  const bytesPerSample = bitsPerSample / 8;
  const count = Math.floor(dataBytes / bytesPerSample);
  const out = new Float32Array(count);

  for (let i = 0; i < count; i++) {
    const pos = dataOffset + i * bytesPerSample;
    if (audioFormat === 3 && bitsPerSample === 32) {
      out[i] = view.getFloat32(pos, true);
    } else if (audioFormat === 1 && bitsPerSample === 16) {
      out[i] = view.getInt16(pos, true) / 32768;
    } else if (audioFormat === 1 && bitsPerSample === 24) {
      const b0 = view.getUint8(pos);
      const b1 = view.getUint8(pos + 1);
      const b2 = view.getUint8(pos + 2);
      let val = b0 | (b1 << 8) | (b2 << 16);
      if (val & 0x800000) val |= ~0xffffff;
      out[i] = val / 8388608;
    } else if (audioFormat === 1 && bitsPerSample === 32) {
      out[i] = view.getInt32(pos, true) / 2147483648;
    } else {
      throw new Error(`Unsupported WAV format=${audioFormat} bits=${bitsPerSample}`);
    }
  }

  return { sampleRate, samples: out };
}

/**
 * Pure-TS linear resampler (used directly in headless tests and as OfflineAudioContext fallback).
 */
export function resampleMonoLinear(
  input: Float32Array,
  srcRate: number,
  dstRate: number,
): Float32Array {
  if (srcRate === dstRate || input.length === 0) {
    return input.slice(0, CAB_IR_MAX_SAMPLES);
  }
  const ratio = srcRate / dstRate;
  const outLen = Math.min(CAB_IR_MAX_SAMPLES, Math.max(1, Math.round(input.length / ratio)));
  const out = new Float32Array(outLen);
  for (let i = 0; i < outLen; i++) {
    const srcPos = i * ratio;
    const idx = Math.floor(srcPos);
    const frac = srcPos - idx;
    const s0 = input[Math.min(idx, input.length - 1)];
    const s1 = input[Math.min(idx + 1, input.length - 1)];
    out[i] = s0 + (s1 - s0) * frac;
  }
  return out;
}

/**
 * Prepares a mono WAV IR for MK-300 (48 kHz, <= 2048 float32 samples).
 * Uses OfflineAudioContext in browser when resampling from 44.1 kHz, with linear fallback.
 */
export async function prepareWavIrForUpload(
  buffer: ArrayBuffer,
): Promise<PreparedIrPayload> {
  const { sampleRate, samples } = decodeMonoWavSamples(buffer);
  let finalSamples: Float32Array;
  const resampled = sampleRate !== CAB_IR_TARGET_SAMPLE_RATE;

  if (!resampled) {
    finalSamples = samples.slice(0, CAB_IR_MAX_SAMPLES);
  } else if (typeof OfflineAudioContext !== 'undefined') {
    const targetLen = Math.min(
      CAB_IR_MAX_SAMPLES,
      Math.max(1, Math.round((samples.length * CAB_IR_TARGET_SAMPLE_RATE) / sampleRate)),
    );
    const ctx = new OfflineAudioContext(1, targetLen, CAB_IR_TARGET_SAMPLE_RATE);
    const audioBuf = ctx.createBuffer(1, samples.length, sampleRate);
    audioBuf.getChannelData(0).set(samples);
    const src = ctx.createBufferSource();
    src.buffer = audioBuf;
    src.connect(ctx.destination);
    src.start(0);
    const rendered = await ctx.startRendering();
    finalSamples = rendered.getChannelData(0).slice(0, CAB_IR_MAX_SAMPLES);
  } else {
    finalSamples = resampleMonoLinear(samples, sampleRate, CAB_IR_TARGET_SAMPLE_RATE);
  }

  const bytes = new Uint8Array(
    finalSamples.buffer,
    finalSamples.byteOffset,
    finalSamples.byteLength,
  );

  return {
    originalSampleRate: sampleRate,
    targetSampleRate: CAB_IR_TARGET_SAMPLE_RATE,
    resampled,
    sampleCount: finalSamples.length,
    samples: finalSamples,
    bytes: new Uint8Array(bytes),
  };
}
