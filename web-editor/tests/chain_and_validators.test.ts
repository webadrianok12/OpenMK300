import { describe, expect, it } from 'vitest';
import {
  createDefaultChain,
  MAX_SLOTS,
  reorderSlots,
  toggleParallelSplit,
  validateChain,
} from '../src/model/chainState.ts';
import { validateNamJson, validateWavIr } from '../src/model/tone3000Validators.ts';
import { buildParamSetLiveFrame, MsgType } from '../src/protocol/messages.ts';
import { decodeSysExFrame, encodeSysExFrame } from '../src/protocol/sysex7bit.ts';
import { MockTransport } from '../src/transport/MockTransport.ts';

function makeTestWav(sampleRate: number, channels: number, samples: number): ArrayBuffer {
  const dataBytes = samples * channels * 2;
  const buf = new ArrayBuffer(44 + dataBytes);
  const view = new DataView(buf);
  const writeStr = (off: number, s: string) => {
    for (let i = 0; i < s.length; i++) view.setUint8(off + i, s.charCodeAt(i));
  };
  writeStr(0, 'RIFF');
  view.setUint32(4, 36 + dataBytes, true);
  writeStr(8, 'WAVE');
  writeStr(12, 'fmt ');
  view.setUint32(16, 16, true);
  view.setUint16(20, 1, true); // PCM
  view.setUint16(22, channels, true);
  view.setUint32(24, sampleRate, true);
  view.setUint32(28, sampleRate * channels * 2, true);
  view.setUint16(32, channels * 2, true);
  view.setUint16(34, 16, true);
  writeStr(36, 'data');
  view.setUint32(40, dataBytes, true);
  return buf;
}

describe('Chain state & Parallel A/B', () => {
  it('validates default 16-slot chain with Split A/B', () => {
    const chain = createDefaultChain();
    expect(chain.length).toBe(MAX_SLOTS);
    const val = validateChain(chain);
    expect(val.valid).toBe(true);
    expect(val.hasSplit).toBe(true);
  });

  it('reorders slots and toggles parallel split cleanly', () => {
    const chain = createDefaultChain();
    const reordered = reorderSlots(chain, 0, 1);
    expect(reordered[0].type).toBe('comp');
    expect(reordered[1].type).toBe('gate');

    const withoutSplit = toggleParallelSplit(reordered);
    expect(validateChain(withoutSplit).hasSplit).toBe(false);
    expect(withoutSplit.length).toBe(MAX_SLOTS);

    const withSplitAgain = toggleParallelSplit(withoutSplit);
    expect(validateChain(withSplitAgain).hasSplit).toBe(true);
    expect(withSplitAgain.length).toBe(MAX_SLOTS);
  });
});

describe('MockTransport', () => {
  it('responds with PONG and ACK to PING and PARAM_SET_LIVE', async () => {
    const mock = new MockTransport();
    const received: number[] = [];
    mock.onMessage((frame) => {
      received.push(decodeSysExFrame(frame).msgType);
    });

    await mock.connect();
    expect(mock.getStatus()).toBe('connected');

    await mock.send(encodeSysExFrame(MsgType.PING, 1));
    await mock.send(buildParamSetLiveFrame(2, 7, 0, 6.0));

    expect(received).toEqual([MsgType.PONG, MsgType.ACK]);
    expect(mock.deviceState.lastParamUpdate).toEqual({
      slotIndex: 7,
      paramIndex: 0,
      value: 6.0,
    });
  });
});

describe('Tone3000 Validators', () => {
  it('validates WaveNet Nano .nam within AC792N budget and rejects oversized models', () => {
    const validNam = JSON.stringify({
      architecture: 'WaveNet',
      sample_rate: 48000,
      config: { layers: [{ channels: 4, dilations: [1, 2, 4, 8] }] },
      weights: new Array(1024).fill(0.01),
    });
    const res = validateNamJson(validNam, 'b15_nano.nam');
    expect(res.valid).toBe(true);
    expect(res.tier).toBe('Nano');

    const tooBig = JSON.stringify({
      architecture: 'WaveNet',
      config: { layers: [{ channels: 8, dilations: [1, 2, 4] }] },
      weights: new Array(20000).fill(0.01),
    });
    const resBig = validateNamJson(tooBig, 'huge.nam');
    expect(resBig.valid).toBe(false);
  });

  it('validates 48 kHz mono .wav IR and flags 44.1 kHz / stereo', () => {
    const okWav = validateWavIr(makeTestWav(48000, 1, 1024), 'svt810.wav');
    expect(okWav.valid).toBe(true);
    expect(okWav.needsResample).toBe(false);
    expect(okWav.sampleCount).toBe(1024);

    const sr44 = validateWavIr(makeTestWav(44100, 1, 1024), 'svt44.wav');
    expect(sr44.valid).toBe(true);
    expect(sr44.needsResample).toBe(true);

    const stereo = validateWavIr(makeTestWav(48000, 2, 1024), 'stereo.wav');
    expect(stereo.valid).toBe(false);
  });
});
