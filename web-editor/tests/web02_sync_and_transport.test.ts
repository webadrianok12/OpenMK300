import { afterEach, beforeEach, describe, expect, it, vi } from 'vitest';
import {
  applySceneToSlots,
  captureBaseParams,
  createDefaultChain,
  createDefaultScenes,
} from '../src/model/chainState.ts';
import { prepareWavIrForUpload } from '../src/model/irResampler.ts';
import { prepareNamForUpload } from '../src/model/tone3000Validators.ts';
import { LiveParamScheduler } from '../src/protocol/liveParamScheduler.ts';
import {
  buildChainSyncFrame,
  buildIrUploadMetaFrame,
  buildNamUploadMetaFrame,
  buildUploadChunkFrames,
  MsgType,
  parseChainSyncPayload,
} from '../src/protocol/messages.ts';
import { decodeSysExFrame } from '../src/protocol/sysex7bit.ts';
import { MockTransport } from '../src/transport/MockTransport.ts';
import { TransportManager } from '../src/transport/TransportManager.ts';
import { WebMidiTransport } from '../src/transport/WebMidiTransport.ts';
import { WebSerialTransport } from '../src/transport/WebSerialTransport.ts';

function makeSineWav44k(samples: number): ArrayBuffer {
  const buf = new ArrayBuffer(44 + samples * 2);
  const view = new DataView(buf);
  const writeStr = (off: number, s: string) => {
    for (let i = 0; i < s.length; i++) view.setUint8(off + i, s.charCodeAt(i));
  };
  writeStr(0, 'RIFF');
  view.setUint32(4, 36 + samples * 2, true);
  writeStr(8, 'WAVE');
  writeStr(12, 'fmt ');
  view.setUint32(16, 16, true);
  view.setUint16(20, 1, true);
  view.setUint16(22, 1, true);
  view.setUint32(24, 44100, true);
  view.setUint32(28, 44100 * 2, true);
  view.setUint16(32, 2, true);
  view.setUint16(34, 16, true);
  writeStr(36, 'data');
  view.setUint32(40, samples * 2, true);
  for (let i = 0; i < samples; i++) {
    const val = Math.round(Math.sin((2 * Math.PI * 100 * i) / 44100) * 16000);
    view.setInt16(44 + i * 2, val, true);
  }
  return buf;
}

describe('LiveParamScheduler debounce/rate-limit', () => {
  beforeEach(() => {
    vi.useFakeTimers();
  });
  afterEach(() => {
    vi.useRealTimers();
  });

  it('throttles rapid slider drags and flushes the final value', () => {
    const sent: number[] = [];
    const scheduler = new LiveParamScheduler(25, (_s, _p, v) => sent.push(v));

    scheduler.schedule(7, 0, 1.0);
    scheduler.schedule(7, 0, 2.0);
    scheduler.schedule(7, 0, 3.0);
    scheduler.schedule(7, 0, 4.5);

    expect(sent).toEqual([1.0]);
    vi.advanceTimersByTime(30);
    expect(sent).toEqual([1.0, 4.5]);
  });
});

describe('TransportManager fallback & reconnect', () => {
  it('falls back to MockTransport when WebMIDI/WebSerial is unsupported', async () => {
    const manager = new TransportManager({
      mock: new MockTransport(),
      webmidi: new WebMidiTransport(),
      webserial: new WebSerialTransport(),
    });

    const res = await manager.connect('webmidi', { fallbackToMock: true });
    expect(res.fellBackToMock).toBe(true);
    expect(res.activeKind).toBe('mock');
    expect(manager.getStatus()).toBe('connected');

    const res2 = await manager.reconnect();
    expect(res2.activeKind).toBe('mock');
    expect(manager.getStatus()).toBe('connected');
  });
});

describe('Scene param overrides & CHAIN_SYNC', () => {
  it('applies scene overrides without altering 16-slot topology', () => {
    const slots = createDefaultChain();
    const base = captureBaseParams(slots);
    const scenes = createDefaultScenes(slots);

    scenes[2].paramOverrides['s08'] = { input_gain_db: 11.5 };
    const applied = applySceneToSlots(slots, scenes[2], base);

    expect(applied.map((s) => s.type)).toEqual(slots.map((s) => s.type));
    expect(applied[7].params.input_gain_db).toBe(11.5);

    const backToScene0 = applySceneToSlots(applied, scenes[0], base);
    expect(backToScene0[7].params.input_gain_db).toBe(4);
  });

  it('encodes CHAIN_SYNC and syncs with MockTransport', async () => {
    const mock = new MockTransport();
    await mock.connect();
    const slots = createDefaultChain();
    const frame = buildChainSyncFrame(5, 2, slots);
    const decoded = decodeSysExFrame(frame);
    expect(decoded.msgType).toBe(MsgType.CHAIN_SYNC);
    expect(parseChainSyncPayload(decoded.payload)).toEqual({
      activeScene: 2,
      slotCount: 16,
    });

    await mock.send(frame);
    expect(mock.deviceState.activeScene).toBe(2);
    expect(mock.deviceState.syncedSlots).toBe(16);
  });
});

describe('Tone3000 IR resample & NAM chunked upload', () => {
  it('resamples 44.1 kHz mono WAV IR to 48 kHz and streams chunks to MockTransport', async () => {
    const wav44 = makeSineWav44k(1024);
    const prepared = await prepareWavIrForUpload(wav44);
    expect(prepared.originalSampleRate).toBe(44100);
    expect(prepared.targetSampleRate).toBe(48000);
    expect(prepared.resampled).toBe(true);
    expect(prepared.sampleCount).toBeGreaterThan(1024);
    expect(prepared.sampleCount).toBeLessThanOrEqual(2048);

    const mock = new MockTransport();
    await mock.connect();
    await mock.send(
      buildIrUploadMetaFrame(1, prepared.targetSampleRate, prepared.sampleCount, prepared.bytes.length),
    );
    const chunks = buildUploadChunkFrames(MsgType.IR_UPLOAD_CHUNK, 2, prepared.bytes, 128);
    for (const c of chunks) await mock.send(c);
    expect(mock.deviceState.irChunksReceived).toBe(chunks.length);
  });

  it('prepares .nam weights and streams chunks to MockTransport', async () => {
    const namJson = JSON.stringify({
      architecture: 'WaveNet',
      config: { layers: [{ channels: 4, dilations: [1, 2] }] },
      weights: new Array(256).fill(0.25),
    });
    const prepared = prepareNamForUpload(namJson, 'test_nano.nam');
    expect(prepared.archCode).toBe(1);
    expect(prepared.weightCount).toBe(256);
    expect(prepared.bytes.length).toBe(256 * 4);

    const mock = new MockTransport();
    await mock.connect();
    await mock.send(
      buildNamUploadMetaFrame(1, prepared.archCode, prepared.weightCount, prepared.bytes.length),
    );
    const chunks = buildUploadChunkFrames(MsgType.NAM_UPLOAD_CHUNK, 2, prepared.bytes, 128);
    for (const c of chunks) await mock.send(c);
    expect(mock.deviceState.namChunksReceived).toBe(chunks.length);
  });
});
