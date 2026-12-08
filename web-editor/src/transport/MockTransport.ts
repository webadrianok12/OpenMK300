import {
  MsgType,
  parseChainSyncPayload,
  parseParamSetLivePayload,
} from '../protocol/messages.ts';
import { decodeSysExFrame, encodeSysExFrame } from '../protocol/sysex7bit.ts';
import type {
  TransportAdapter,
  TransportMessageListener,
  TransportStatus,
  TransportStatusListener,
} from './TransportAdapter.ts';

export interface MockDeviceState {
  activeScene: number;
  syncedSlots: number;
  namChunksReceived: number;
  irChunksReceived: number;
  lastParamUpdate: { slotIndex: number; paramIndex: number; value: number } | null;
  rxCount: number;
}

/**
 * Offline MK-300 simulator transport.
 * Allows full UI, chain, scene, and protocol testing in the browser without hardware.
 */
export class MockTransport implements TransportAdapter {
  readonly kind = 'mock' as const;
  readonly label = 'Mock MK-300 (Offline)';

  private status: TransportStatus = 'disconnected';
  private msgListeners = new Set<TransportMessageListener>();
  private statusListeners = new Set<TransportStatusListener>();
  readonly deviceState: MockDeviceState = {
    activeScene: 0,
    syncedSlots: 0,
    namChunksReceived: 0,
    irChunksReceived: 0,
    lastParamUpdate: null,
    rxCount: 0,
  };

  isSupported(): boolean {
    return true;
  }

  getStatus(): TransportStatus {
    return this.status;
  }

  async connect(): Promise<void> {
    this.setStatus('connecting', 'Starting virtual MK-300...');
    this.setStatus('connected', 'Virtual MK-300 ready (48 kHz / 64 smp)');
  }

  async disconnect(): Promise<void> {
    this.setStatus('disconnected', 'Mock disconnected');
  }

  async send(frame: Uint8Array): Promise<void> {
    if (this.status !== 'connected') {
      throw new Error('MockTransport is not connected');
    }

    try {
      const decoded = decodeSysExFrame(frame);
      this.deviceState.rxCount += 1;

      switch (decoded.msgType) {
        case MsgType.PING: {
          const pong = encodeSysExFrame(
            MsgType.PONG,
            decoded.seq,
            new Uint8Array([0x01, 0x00]),
          );
          this.emitMessage(pong);
          break;
        }
        case MsgType.PARAM_SET_LIVE: {
          this.deviceState.lastParamUpdate = parseParamSetLivePayload(decoded.payload);
          this.emitMessage(
            encodeSysExFrame(MsgType.ACK, decoded.seq, new Uint8Array([decoded.msgType])),
          );
          break;
        }
        case MsgType.SCENE_SELECT: {
          if (decoded.payload.length >= 1) {
            this.deviceState.activeScene = decoded.payload[0];
          }
          this.emitMessage(
            encodeSysExFrame(MsgType.ACK, decoded.seq, new Uint8Array([decoded.msgType])),
          );
          break;
        }
        case MsgType.CHAIN_SYNC: {
          const sync = parseChainSyncPayload(decoded.payload);
          this.deviceState.activeScene = sync.activeScene;
          this.deviceState.syncedSlots = sync.slotCount;
          this.emitMessage(
            encodeSysExFrame(MsgType.ACK, decoded.seq, new Uint8Array([decoded.msgType])),
          );
          break;
        }
        case MsgType.NAM_UPLOAD_META: {
          this.deviceState.namChunksReceived = 0;
          this.emitMessage(
            encodeSysExFrame(MsgType.ACK, decoded.seq, new Uint8Array([decoded.msgType])),
          );
          break;
        }
        case MsgType.NAM_UPLOAD_CHUNK: {
          this.deviceState.namChunksReceived += 1;
          this.emitMessage(
            encodeSysExFrame(MsgType.ACK, decoded.seq, new Uint8Array([decoded.msgType])),
          );
          break;
        }
        case MsgType.IR_UPLOAD_META: {
          this.deviceState.irChunksReceived = 0;
          this.emitMessage(
            encodeSysExFrame(MsgType.ACK, decoded.seq, new Uint8Array([decoded.msgType])),
          );
          break;
        }
        case MsgType.IR_UPLOAD_CHUNK: {
          this.deviceState.irChunksReceived += 1;
          this.emitMessage(
            encodeSysExFrame(MsgType.ACK, decoded.seq, new Uint8Array([decoded.msgType])),
          );
          break;
        }
        default: {
          this.emitMessage(
            encodeSysExFrame(MsgType.ACK, decoded.seq, new Uint8Array([decoded.msgType])),
          );
          break;
        }
      }
    } catch {
      const nack = encodeSysExFrame(MsgType.NACK, 0, new Uint8Array([0x01]));
      this.emitMessage(nack);
    }
  }

  onMessage(listener: TransportMessageListener): () => void {
    this.msgListeners.add(listener);
    return () => this.msgListeners.delete(listener);
  }

  onStatus(listener: TransportStatusListener): () => void {
    this.statusListeners.add(listener);
    return () => this.statusListeners.delete(listener);
  }

  private emitMessage(frame: Uint8Array): void {
    for (const cb of this.msgListeners) {
      cb(frame);
    }
  }

  private setStatus(status: TransportStatus, detail?: string): void {
    this.status = status;
    for (const cb of this.statusListeners) {
      cb(status, detail);
    }
  }
}
