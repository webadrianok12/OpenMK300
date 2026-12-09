import { BLOCK_DEFINITIONS } from '../model/dspSchema.ts';
import type { SceneSnapshot, SlotState } from '../model/chainState.ts';
import { encodeSysExFrame } from './sysex7bit.ts';

export enum MsgType {
  PING = 0x01,
  PONG = 0x02,
  PARAM_SET_LIVE = 0x10,
  SLOT_BYPASS = 0x11,
  SLOT_REORDER = 0x12,
  SLOT_SET_TYPE = 0x13,
  SCENE_SELECT = 0x20,
  CHAIN_SYNC = 0x21,
  PRESET_DUMP_REQ = 0x22,
  PRESET_DUMP_DATA = 0x23,
  NAM_UPLOAD_META = 0x30,
  IR_UPLOAD_META = 0x31,
  NAM_UPLOAD_CHUNK = 0x32,
  IR_UPLOAD_CHUNK = 0x33,
  TUNER_TELEMETRY = 0x40,
  ACK = 0x7e,
  NACK = 0x7f,
}

export function msgTypeName(msgType: number): string {
  return MsgType[msgType] ?? `0x${msgType.toString(16).padStart(2, '0')}`;
}

export function buildParamSetLiveFrame(
  seq: number,
  slotIndex: number,
  paramIndex: number,
  value: number,
): Uint8Array {
  const payload = new Uint8Array(6);
  payload[0] = slotIndex & 0xff;
  payload[1] = paramIndex & 0xff;
  const view = new DataView(payload.buffer);
  view.setFloat32(2, value, true);
  return encodeSysExFrame(MsgType.PARAM_SET_LIVE, seq, payload);
}

export function parseParamSetLivePayload(payload: Uint8Array): {
  slotIndex: number;
  paramIndex: number;
  value: number;
} {
  if (payload.length < 6) {
    throw new Error('PARAM_SET_LIVE payload too short');
  }
  const view = new DataView(payload.buffer, payload.byteOffset, payload.byteLength);
  return {
    slotIndex: payload[0],
    paramIndex: payload[1],
    value: view.getFloat32(2, true),
  };
}

export function buildSlotBypassFrame(
  seq: number,
  slotIndex: number,
  bypassed: boolean,
): Uint8Array {
  return encodeSysExFrame(
    MsgType.SLOT_BYPASS,
    seq,
    new Uint8Array([slotIndex & 0xff, bypassed ? 1 : 0]),
  );
}

export function buildSlotReorderFrame(
  seq: number,
  fromIndex: number,
  toIndex: number,
): Uint8Array {
  return encodeSysExFrame(
    MsgType.SLOT_REORDER,
    seq,
    new Uint8Array([fromIndex & 0xff, toIndex & 0xff]),
  );
}

export function buildSlotSetTypeFrame(
  seq: number,
  slotIndex: number,
  blockTypeId: number,
): Uint8Array {
  return encodeSysExFrame(
    MsgType.SLOT_SET_TYPE,
    seq,
    new Uint8Array([slotIndex & 0xff, blockTypeId & 0xff]),
  );
}

export function buildSceneSelectFrame(seq: number, sceneIndex: number): Uint8Array {
  return encodeSysExFrame(
    MsgType.SCENE_SELECT,
    seq,
    new Uint8Array([sceneIndex & 0xff]),
  );
}

/**
 * Serializes active scene index + all 16 slots (typeId, lane, bypassed, params)
 * into a compact binary CHAIN_SYNC SysEx frame.
 */
export function buildChainSyncFrame(
  seq: number,
  activeScene: number,
  slots: SlotState[],
): Uint8Array {
  const bytes: number[] = [activeScene & 0xff, slots.length & 0xff];

  for (const slot of slots) {
    const def = BLOCK_DEFINITIONS[slot.type];
    const laneCode = slot.lane === 'A' ? 1 : slot.lane === 'B' ? 2 : 0;
    bytes.push(def.typeId & 0xff, laneCode, slot.bypassed ? 1 : 0, def.params.length & 0xff);
    for (const p of def.params) {
      const val = slot.params[p.key] ?? p.defaultValue;
      const tmp = new ArrayBuffer(4);
      new DataView(tmp).setFloat32(0, val, true);
      const b = new Uint8Array(tmp);
      bytes.push(b[0], b[1], b[2], b[3]);
    }
  }

  return encodeSysExFrame(MsgType.CHAIN_SYNC, seq, new Uint8Array(bytes));
}

export function parseChainSyncPayload(payload: Uint8Array): {
  activeScene: number;
  slotCount: number;
} {
  if (payload.length < 2) {
    throw new Error('CHAIN_SYNC payload too short');
  }
  return {
    activeScene: payload[0],
    slotCount: payload[1],
  };
}

export function buildNamUploadMetaFrame(
  seq: number,
  archCode: number,
  weightCount: number,
  totalBytes: number,
  crc16?: number,
): Uint8Array {
  const hasCrc = typeof crc16 === 'number';
  const payload = new Uint8Array(hasCrc ? 11 : 9);
  const view = new DataView(payload.buffer);
  payload[0] = archCode & 0xff; // 1 = WaveNet, 2 = LSTM
  view.setUint32(1, weightCount, true);
  view.setUint32(5, totalBytes, true);
  if (hasCrc) {
    view.setUint16(9, crc16 & 0xffff, true);
  }
  return encodeSysExFrame(MsgType.NAM_UPLOAD_META, seq, payload);
}

export function buildIrUploadMetaFrame(
  seq: number,
  sampleRate: number,
  sampleCount: number,
  totalBytes: number,
): Uint8Array {
  const payload = new Uint8Array(12);
  const view = new DataView(payload.buffer);
  view.setUint32(0, sampleRate, true);
  view.setUint32(4, sampleCount, true);
  view.setUint32(8, totalBytes, true);
  return encodeSysExFrame(MsgType.IR_UPLOAD_META, seq, payload);
}

export function buildUploadChunkFrames(
  msgType: MsgType.NAM_UPLOAD_CHUNK | MsgType.IR_UPLOAD_CHUNK,
  startSeq: number,
  data: Uint8Array,
  chunkSize = 128,
): Uint8Array[] {
  const frames: Uint8Array[] = [];
  let seq = startSeq & 0xff;
  let chunkIndex = 0;

  for (let offset = 0; offset < data.length; offset += chunkSize) {
    const slice = data.subarray(offset, Math.min(data.length, offset + chunkSize));
    const payload = new Uint8Array(2 + slice.length);
    new DataView(payload.buffer).setUint16(0, chunkIndex, true);
    payload.set(slice, 2);
    frames.push(encodeSysExFrame(msgType, seq, payload));
    seq = (seq + 1) & 0xff;
    chunkIndex += 1;
  }

  return frames;
}

export function buildPresetDumpReqFrame(seq: number): Uint8Array {
  return encodeSysExFrame(MsgType.PRESET_DUMP_REQ, seq);
}

export function buildPresetDumpDataFrame(
  seq: number,
  presetName: string,
  activeScene: number,
  slots: SlotState[],
  scenes: SceneSnapshot[],
): Uint8Array {
  const json = JSON.stringify({
    schemaVersion: 1,
    name: presetName,
    activeScene,
    slots,
    scenes,
  });
  const payload = new TextEncoder().encode(json);
  return encodeSysExFrame(MsgType.PRESET_DUMP_DATA, seq, payload);
}

export function parsePresetDumpDataPayload(payload: Uint8Array): string {
  if (payload.length === 0) {
    throw new Error('PRESET_DUMP_DATA payload is empty');
  }
  return new TextDecoder().decode(payload);
}
