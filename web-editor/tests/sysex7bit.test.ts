import { describe, expect, it } from 'vitest';
import { computeCrc16, verifyCrc16 } from '../src/protocol/crc16.ts';
import {
  buildParamSetLiveFrame,
  MsgType,
  parseParamSetLivePayload,
} from '../src/protocol/messages.ts';
import {
  decodeSysExFrame,
  encodeSysExFrame,
  pack7Bit,
  unpack7Bit,
} from '../src/protocol/sysex7bit.ts';

describe('CRC-16/CCITT-FALSE', () => {
  it('matches standard vector "123456789" -> 0x29B1', () => {
    const data = new TextEncoder().encode('123456789');
    expect(computeCrc16(data)).toBe(0x29b1);
  });

  it('detects single-bit corruption', () => {
    const payload = new Uint8Array([0x10, 0x03, 0x42, 0xaa]);
    const crc = computeCrc16(payload);
    const withCrc = new Uint8Array([...payload, (crc >> 8) & 0xff, crc & 0xff]);
    expect(verifyCrc16(withCrc)).toBe(true);
    withCrc[2] ^= 0x01;
    expect(verifyCrc16(withCrc)).toBe(false);
  });
});

describe('7-bit SysEx framing', () => {
  it('packs and unpacks all byte values 0x00..0xFF with all packed bytes < 0x80', () => {
    const allBytes = new Uint8Array(256);
    for (let i = 0; i < 256; i++) allBytes[i] = i;

    const packed = pack7Bit(allBytes);
    for (let i = 0; i < packed.length; i++) {
      expect(packed[i]).toBeLessThan(0x80);
    }

    const unpacked = unpack7Bit(packed);
    expect(unpacked).toEqual(allBytes);
  });

  it('handles edge lengths 0, 1, 7, 8, 15', () => {
    for (const len of [0, 1, 7, 8, 15]) {
      const src = new Uint8Array(len);
      for (let i = 0; i < len; i++) src[i] = (i * 37 + 129) & 0xff;
      expect(unpack7Bit(pack7Bit(src))).toEqual(src);
    }
  });

  it('roundtrips PARAM_SET_LIVE frame with float32 payload', () => {
    const frame = buildParamSetLiveFrame(42, 7, 2, -3.5);
    expect(frame[0]).toBe(0xf0);
    expect(frame[frame.length - 1]).toBe(0xf7);
    for (let i = 1; i < frame.length - 1; i++) {
      expect(frame[i]).toBeLessThan(0x80);
    }

    const decoded = decodeSysExFrame(frame);
    expect(decoded.msgType).toBe(MsgType.PARAM_SET_LIVE);
    expect(decoded.seq).toBe(42);
    const parsed = parseParamSetLivePayload(decoded.payload);
    expect(parsed.slotIndex).toBe(7);
    expect(parsed.paramIndex).toBe(2);
    expect(parsed.value).toBeCloseTo(-3.5, 5);
  });

  it('rejects SysEx frame with corrupted CRC', () => {
    const frame = encodeSysExFrame(MsgType.PING, 1, new Uint8Array([0xaa, 0x55]));
    const corrupted = new Uint8Array(frame);
    corrupted[corrupted.length - 3] ^= 0x04;
    expect(() => decodeSysExFrame(corrupted)).toThrow(/CRC-16 mismatch/);
  });
});
