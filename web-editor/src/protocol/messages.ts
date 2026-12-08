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
  NAM_UPLOAD_META = 0x30,
  IR_UPLOAD_META = 0x31,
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
