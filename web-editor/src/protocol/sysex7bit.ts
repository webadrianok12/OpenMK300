import { computeCrc16, verifyCrc16 } from './crc16.ts';

export const SYSEX_START = 0xf0;
export const SYSEX_END = 0xf7;
/** Non-commercial SysEx manufacturer ID (0x7D) + "MK" device tag */
export const SYSEX_HEADER = new Uint8Array([SYSEX_START, 0x7d, 0x4d, 0x4b]);

/**
 * Packs arbitrary 8-bit bytes into 7-bit MIDI-safe bytes (0x00..0x7F).
 * Every group of up to 7 bytes is preceded by 1 header byte containing the MSBs.
 */
export function pack7Bit(input: Uint8Array): Uint8Array {
  if (input.length === 0) return new Uint8Array(0);
  const fullGroups = Math.floor(input.length / 7);
  const rem = input.length % 7;
  const outLen = fullGroups * 8 + (rem > 0 ? rem + 1 : 0);
  const out = new Uint8Array(outLen);

  let inIdx = 0;
  let outIdx = 0;
  while (inIdx < input.length) {
    const groupLen = Math.min(7, input.length - inIdx);
    let msbByte = 0;
    const msbPos = outIdx++;
    for (let i = 0; i < groupLen; i++) {
      const b = input[inIdx++];
      if ((b & 0x80) !== 0) {
        msbByte |= 1 << i;
      }
      out[outIdx++] = b & 0x7f;
    }
    out[msbPos] = msbByte;
  }
  return out;
}

/**
 * Unpacks 7-bit MIDI-safe bytes back into original 8-bit bytes.
 */
export function unpack7Bit(packed: Uint8Array): Uint8Array {
  if (packed.length === 0) return new Uint8Array(0);
  for (let i = 0; i < packed.length; i++) {
    if (packed[i] >= 0x80) {
      throw new Error(`Invalid 7-bit byte at index ${i}: 0x${packed[i].toString(16)}`);
    }
  }

  const out: number[] = [];
  let idx = 0;
  while (idx < packed.length) {
    const msbByte = packed[idx++];
    const remaining = packed.length - idx;
    if (remaining === 0) {
      throw new Error('Truncated 7-bit SysEx group: missing data bytes');
    }
    const groupLen = Math.min(7, remaining);
    for (let i = 0; i < groupLen; i++) {
      const low7 = packed[idx++];
      const msb = (msbByte & (1 << i)) !== 0 ? 0x80 : 0x00;
      out.push(low7 | msb);
    }
  }
  return new Uint8Array(out);
}

export interface DecodedSysExFrame {
  msgType: number;
  seq: number;
  payload: Uint8Array;
}

/**
 * Encodes [msgType, seq, ...payload, crcHi, crcLo] into a 7-bit SysEx frame:
 * F0 7D 4D 4B <7-bit packed> F7
 */
export function encodeSysExFrame(
  msgType: number,
  seq: number,
  payload: Uint8Array = new Uint8Array(0),
): Uint8Array {
  const raw = new Uint8Array(2 + payload.length + 2);
  raw[0] = msgType & 0xff;
  raw[1] = seq & 0xff;
  raw.set(payload, 2);

  const crc = computeCrc16(raw.subarray(0, 2 + payload.length));
  raw[2 + payload.length] = (crc >> 8) & 0xff;
  raw[3 + payload.length] = crc & 0xff;

  const packed = pack7Bit(raw);
  const frame = new Uint8Array(SYSEX_HEADER.length + packed.length + 1);
  frame.set(SYSEX_HEADER, 0);
  frame.set(packed, SYSEX_HEADER.length);
  frame[frame.length - 1] = SYSEX_END;
  return frame;
}

/**
 * Decodes and CRC-verifies a SysEx frame.
 */
export function decodeSysExFrame(frame: Uint8Array): DecodedSysExFrame {
  if (frame.length < SYSEX_HEADER.length + 3) {
    throw new Error('SysEx frame too short');
  }
  for (let i = 0; i < SYSEX_HEADER.length; i++) {
    if (frame[i] !== SYSEX_HEADER[i]) {
      throw new Error('Invalid MK-300 SysEx header');
    }
  }
  if (frame[frame.length - 1] !== SYSEX_END) {
    throw new Error('Missing SysEx end byte 0xF7');
  }

  const packed = frame.subarray(SYSEX_HEADER.length, frame.length - 1);
  const raw = unpack7Bit(packed);
  if (raw.length < 4) {
    throw new Error('Decoded SysEx payload too short');
  }
  if (!verifyCrc16(raw)) {
    throw new Error('SysEx CRC-16 mismatch');
  }

  return {
    msgType: raw[0],
    seq: raw[1],
    payload: raw.subarray(2, raw.length - 2),
  };
}
