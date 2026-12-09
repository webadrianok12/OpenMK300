import { describe, expect, it } from 'vitest';
import {
  createDefaultChain,
  createDefaultScenes,
  renameScene,
  resetScene,
} from '../src/model/chainState.ts';
import { prepareWavIrForUpload } from '../src/model/irResampler.ts';
import { exportPresetJson, importPresetJson } from '../src/model/presetSerializer.ts';
import { prepareNamForUpload } from '../src/model/tone3000Validators.ts';
import {
  buildIrUploadMetaFrame,
  buildNamUploadMetaFrame,
  buildPresetDumpDataFrame,
  buildPresetDumpReqFrame,
  buildUploadChunkFrames,
  MsgType,
  parsePresetDumpDataPayload,
} from '../src/protocol/messages.ts';
import { computeCrc16 } from '../src/protocol/crc16.ts';
import { decodeSysExFrame, encodeSysExFrame } from '../src/protocol/sysex7bit.ts';
import { MockTransport } from '../src/transport/MockTransport.ts';
import { TransportManager } from '../src/transport/TransportManager.ts';
import { WebMidiTransport } from '../src/transport/WebMidiTransport.ts';
import { WebSerialTransport } from '../src/transport/WebSerialTransport.ts';

function makeWav48k(samples: number): ArrayBuffer {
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
  view.setUint32(24, 48000, true);
  view.setUint32(28, 48000 * 2, true);
  view.setUint16(32, 2, true);
  view.setUint16(34, 16, true);
  writeStr(36, 'data');
  view.setUint32(40, samples * 2, true);
  for (let i = 0; i < samples; i++) {
    view.setInt16(44 + i * 2, i === 0 ? 16384 : 0, true);
  }
  return buf;
}

describe('Preset JSON export/import & Scene rename/reset', () => {
  it('round-trips a full 16-slot preset + 4 scenes via JSON', () => {
    const slots = createDefaultChain();
    let scenes = createDefaultScenes(slots);
    scenes = renameScene(scenes, 1, 'Slap Verse');
    scenes[1].paramOverrides['s08'] = { input_gain_db: 9.5 };

    const json = exportPresetJson('Live Bass Rig', 1, slots, scenes);
    const imported = importPresetJson(json);

    expect(imported.name).toBe('Live Bass Rig');
    expect(imported.activeScene).toBe(1);
    expect(imported.slots).toHaveLength(16);
    expect(imported.scenes[1].name).toBe('Slap Verse');
    expect(imported.slots[7].params.input_gain_db).toBe(9.5);
  });

  it('rejects malformed JSON or invalid slot counts', () => {
    expect(() => importPresetJson('{bad json')).toThrow(/malformed/i);
    expect(() => importPresetJson(JSON.stringify({ slots: [] }))).toThrow(/16 slots/i);
  });

  it('resets a scene without altering 16-slot chain topology', () => {
    const slots = createDefaultChain();
    let scenes = createDefaultScenes(slots);
    scenes = renameScene(scenes, 2, 'Custom Synth');
    scenes[2].paramOverrides['s06'] = { cutoff_hz: 1800 };

    const reset = resetScene(scenes, 2, slots);
    expect(reset[2].name).toBe('Synth Lead');
    expect(reset[2].paramOverrides).toEqual({});
    expect(slots).toHaveLength(16);
  });
});

describe('Full Preset SysEx round-trip & Tone3000 transfer confirmation', () => {
  it('pushes and pulls full preset via PRESET_DUMP_DATA / PRESET_DUMP_REQ on MockTransport', async () => {
    const mock = new MockTransport();
    await mock.connect();

    const received: Uint8Array[] = [];
    mock.onMessage((f) => received.push(f));

    const slots = createDefaultChain();
    const scenes = renameScene(createDefaultScenes(slots), 0, 'Studio Clean');
    await mock.send(buildPresetDumpDataFrame(10, 'Studio Rig', 0, slots, scenes));

    const ackDec = decodeSysExFrame(received[0]);
    expect(ackDec.msgType).toBe(MsgType.ACK);

    await mock.send(buildPresetDumpReqFrame(11));
    const dumpDec = decodeSysExFrame(received[1]);
    expect(dumpDec.msgType).toBe(MsgType.PRESET_DUMP_DATA);

    const parsed = importPresetJson(parsePresetDumpDataPayload(dumpDec.payload));
    expect(parsed.name).toBe('Studio Rig');
    expect(parsed.scenes[0].name).toBe('Studio Clean');
  });

  it('confirms complete .nam and 48 kHz .wav IR transfers on MockTransport', async () => {
    const mock = new MockTransport();
    await mock.connect();

    const nam = prepareNamForUpload(
      JSON.stringify({
        architecture: 'LSTM',
        config: { num_layers: 1, hidden_size: 12 },
        weights: new Array(300).fill(0.05),
      }),
      'bass_lstm_nano.nam',
    );
    expect(String.fromCharCode(...nam.bytes.subarray(0, 4))).toBe('MKNM');
    expect(nam.bytes.length).toBe(32 + 300 * 4);
    await mock.send(
      buildNamUploadMetaFrame(
        1,
        nam.archCode,
        nam.weightCount,
        nam.bytes.length,
        computeCrc16(nam.bytes),
      ),
    );
    for (const c of buildUploadChunkFrames(MsgType.NAM_UPLOAD_CHUNK, 2, nam.bytes, 128)) {
      await mock.send(c);
    }
    expect(mock.deviceState.namTransferComplete).toBe(true);
    expect(mock.deviceState.namReceivedBytes).toBe(nam.bytes.length);

    const ir = await prepareWavIrForUpload(makeWav48k(512));
    await mock.send(
      buildIrUploadMetaFrame(10, ir.targetSampleRate, ir.sampleCount, ir.bytes.length),
    );
    for (const c of buildUploadChunkFrames(MsgType.IR_UPLOAD_CHUNK, 11, ir.bytes, 128)) {
      await mock.send(c);
    }
    expect(mock.deviceState.irTransferComplete).toBe(true);
    expect(mock.deviceState.irReceivedBytes).toBe(ir.bytes.length);
  });
});

describe('Protocol CRC & Transport error diagnostics', () => {
  it('emits NACK on corrupted CRC-16 frame and throws on decode', async () => {
    const mock = new MockTransport();
    await mock.connect();
    const responses: Uint8Array[] = [];
    mock.onMessage((f) => responses.push(f));

    const valid = encodeSysExFrame(MsgType.PING, 7);
    const corrupted = new Uint8Array(valid);
    corrupted[corrupted.length - 3] ^= 0x0f; // corrupt CRC byte

    expect(() => decodeSysExFrame(corrupted)).toThrow(/CRC/i);

    await mock.send(corrupted);
    expect(responses).toHaveLength(1);
    expect(decodeSysExFrame(responses[0]).msgType).toBe(MsgType.NACK);
  });

  it('throws when fallbackToMock is disabled on unsupported transport', async () => {
    const manager = new TransportManager({
      mock: new MockTransport(),
      webmidi: new WebMidiTransport(),
      webserial: new WebSerialTransport(),
    });

    await expect(
      manager.connect('webserial', { fallbackToMock: false }),
    ).rejects.toThrow(/not supported/i);
  });
});
