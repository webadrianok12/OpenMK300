import { execFileSync } from 'node:child_process';
import fs from 'node:fs';
import path from 'node:path';
import { describe, expect, it } from 'vitest';

import { createDefaultChain } from '../src/model/chainState.ts';
import { prepareNamForUpload } from '../src/model/tone3000Validators.ts';
import { computeCrc16 } from '../src/protocol/crc16.ts';
import {
  buildChainSyncFrame,
  buildIrUploadMetaFrame,
  buildNamUploadMetaFrame,
  buildParamSetLiveFrame,
  buildPresetDumpReqFrame,
  buildSceneSelectFrame,
  buildUploadChunkFrames,
  MsgType,
} from '../src/protocol/messages.ts';
import { decodeSysExFrame, encodeSysExFrame } from '../src/protocol/sysex7bit.ts';

function packSysExToUsbMidiPackets(frame: Uint8Array, cable = 0): Uint8Array[] {
  const pkts: Uint8Array[] = [];
  for (let i = 0; i < frame.length; ) {
    const rem = frame.length - i;
    const pkt = new Uint8Array(4);
    if (rem > 3) {
      pkt[0] = ((cable & 0x0f) << 4) | 0x04;
      pkt[1] = frame[i];
      pkt[2] = frame[i + 1];
      pkt[3] = frame[i + 2];
      i += 3;
    } else if (rem === 3) {
      pkt[0] = ((cable & 0x0f) << 4) | 0x07;
      pkt[1] = frame[i];
      pkt[2] = frame[i + 1];
      pkt[3] = frame[i + 2];
      i += 3;
    } else if (rem === 2) {
      pkt[0] = ((cable & 0x0f) << 4) | 0x06;
      pkt[1] = frame[i];
      pkt[2] = frame[i + 1];
      pkt[3] = 0x00;
      i += 2;
    } else {
      pkt[0] = ((cable & 0x0f) << 4) | 0x05;
      pkt[1] = frame[i];
      pkt[2] = 0x00;
      pkt[3] = 0x00;
      i += 1;
    }
    pkts.push(pkt);
  }
  return pkts;
}

function unpackUsbMidiStream(hexLines: string[]): Uint8Array[] {
  const stream: number[] = [];
  for (const line of hexLines) {
    const trimmed = line.trim();
    if (trimmed.length !== 8) continue;
    const b0 = Number.parseInt(trimmed.slice(0, 2), 16);
    const b1 = Number.parseInt(trimmed.slice(2, 4), 16);
    const b2 = Number.parseInt(trimmed.slice(4, 6), 16);
    const b3 = Number.parseInt(trimmed.slice(6, 8), 16);
    const cin = b0 & 0x0f;
    if (cin === 0x04 || cin === 0x07) {
      stream.push(b1, b2, b3);
    } else if (cin === 0x06) {
      stream.push(b1, b2);
    } else if (cin === 0x05) {
      stream.push(b1);
    }
  }

  const frames: Uint8Array[] = [];
  let cur: number[] = [];
  let inFrame = false;
  for (const byte of stream) {
    if (byte === 0xf0) {
      cur = [byte];
      inFrame = true;
    } else if (inFrame) {
      cur.push(byte);
      if (byte === 0xf7) {
        frames.push(new Uint8Array(cur));
        cur = [];
        inFrame = false;
      }
    }
  }
  return frames;
}

function packetsToHexLines(frames: Uint8Array[]): string {
  const lines: string[] = [];
  for (const frame of frames) {
    for (const pkt of packSysExToUsbMidiPackets(frame)) {
      lines.push(
        Array.from(pkt)
          .map((b) => b.toString(16).padStart(2, '0'))
          .join(''),
      );
    }
  }
  return lines.join('\n');
}

const fwPipeBin = path.resolve(process.cwd(), '../out/test_fw_usb_midi');

describe.runIf(fs.existsSync(fwPipeBin))('FW-09 web-editor <-> fw-mk300 USB-MIDI integration', () => {
  it('exchanges PING/PONG, PARAM_SET_LIVE, CHAIN_SYNC, 4 scenes, PRESET_DUMP, .mknam, IR and TUNER_TELEMETRY over 4-byte USB-MIDI packets', () => {
    const slots = createDefaultChain();
    // Garante que existe slot AmpNAM e CabIR na cadeia
    const namJson = JSON.stringify({
      version: '0.5.2',
      architecture: 'LSTM',
      sample_rate: 48000,
      config: { input_size: 1, hidden_size: 4, num_layers: 1 },
      weights: [0.1, -0.1, 0.2, -0.2, 0.05, 0.03, -0.04, 0.02],
    });
    const preparedNam = prepareNamForUpload(namJson, 'bass_test.nam');

    // IR de 32 amostras float32 @ 48 kHz
    const irBytes = new Uint8Array(32 * 4);
    new DataView(irBytes.buffer).setFloat32(0, 0.75, true);

    const namCrc = computeCrc16(preparedNam.bytes);
    const txFrames: Uint8Array[] = [
      encodeSysExFrame(MsgType.PING, 1),
      buildParamSetLiveFrame(2, 0, 0, -45.0),
      buildChainSyncFrame(3, 1, slots),
      buildSceneSelectFrame(4, 3),
      buildPresetDumpReqFrame(5),
      buildNamUploadMetaFrame(
        6,
        preparedNam.archCode,
        preparedNam.weightCount,
        preparedNam.bytes.length,
        namCrc,
      ),
      ...buildUploadChunkFrames(MsgType.NAM_UPLOAD_CHUNK, 7, preparedNam.bytes, 128),
      buildIrUploadMetaFrame(20, 48000, 32, irBytes.length),
      ...buildUploadChunkFrames(MsgType.IR_UPLOAD_CHUNK, 21, irBytes, 128),
    ];

    const stdinPayload = `${packetsToHexLines(txFrames)}\nFLUSH_TUNER\n`;
    const stdout = execFileSync(fwPipeBin, ['--usb-midi-pipe'], {
      input: stdinPayload,
      encoding: 'utf8',
    });

    const rxFrames = unpackUsbMidiStream(stdout.split('\n'));
    const decoded = rxFrames.map((f) => decodeSysExFrame(f));

    expect(decoded.some((m) => m.msgType === MsgType.PONG && m.seq === 1)).toBe(true);
    expect(
      decoded.some(
        (m) => m.msgType === MsgType.ACK && m.seq === 2 && m.payload[0] === MsgType.PARAM_SET_LIVE,
      ),
    ).toBe(true);
    expect(
      decoded.some(
        (m) => m.msgType === MsgType.ACK && m.seq === 3 && m.payload[0] === MsgType.CHAIN_SYNC,
      ),
    ).toBe(true);
    expect(
      decoded.some(
        (m) => m.msgType === MsgType.ACK && m.seq === 4 && m.payload[0] === MsgType.SCENE_SELECT,
      ),
    ).toBe(true);

    const dump = decoded.find((m) => m.msgType === MsgType.PRESET_DUMP_DATA && m.seq === 5);
    expect(dump).toBeDefined();
    expect(dump!.payload[0]).toBe(3); // cena ativa 3
    expect(dump!.payload[1]).toBe(16); // 16 slots

    expect(
      decoded.some(
        (m) => m.msgType === MsgType.ACK && m.payload[0] === MsgType.NAM_UPLOAD_CHUNK,
      ),
    ).toBe(true);
    expect(
      decoded.some(
        (m) => m.msgType === MsgType.ACK && m.payload[0] === MsgType.IR_UPLOAD_CHUNK,
      ),
    ).toBe(true);

    const tuner = decoded.find((m) => m.msgType === MsgType.TUNER_TELEMETRY);
    expect(tuner).toBeDefined();
    expect(tuner!.payload.length).toBe(17);
  });
});
