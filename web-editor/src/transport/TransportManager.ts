import type {
  TransportAdapter,
  TransportKind,
  TransportMessageListener,
  TransportStatus,
  TransportStatusListener,
} from './TransportAdapter.ts';

export interface TransportSwitchResult {
  activeKind: TransportKind;
  fellBackToMock: boolean;
  reason?: string;
}

/**
 * Coordinates transport selection, clean disconnect/reconnect,
 * and automatic/explicit fallback to MockTransport when WebMIDI/WebSerial
 * is unsupported or no hardware device is attached.
 */
export class TransportManager {
  private readonly adapters: Record<TransportKind, TransportAdapter>;
  private activeKind: TransportKind = 'mock';
  private unsubMsg: (() => void) | null = null;
  private unsubStatus: (() => void) | null = null;
  private msgListeners = new Set<TransportMessageListener>();
  private statusListeners = new Set<TransportStatusListener>();

  constructor(adapters: Record<TransportKind, TransportAdapter>) {
    this.adapters = adapters;
  }

  getActiveKind(): TransportKind {
    return this.activeKind;
  }

  getActiveAdapter(): TransportAdapter {
    return this.adapters[this.activeKind];
  }

  getStatus(): TransportStatus {
    return this.adapters[this.activeKind].getStatus();
  }

  isSupported(kind: TransportKind): boolean {
    return this.adapters[kind].isSupported();
  }

  async connect(
    kind: TransportKind,
    options: { fallbackToMock?: boolean } = { fallbackToMock: true },
  ): Promise<TransportSwitchResult> {
    await this.detachCurrent();

    const target = this.adapters[kind];
    if (kind !== 'mock' && !target.isSupported()) {
      const reason = `${target.label} not supported by this browser`;
      if (options.fallbackToMock !== false) {
        await this.attachAndConnect('mock', `${reason} -> Mock active`);
        return { activeKind: 'mock', fellBackToMock: true, reason };
      }
      this.emitStatus('error', reason);
      throw new Error(reason);
    }

    try {
      await this.attachAndConnect(kind);
      return { activeKind: kind, fellBackToMock: false };
    } catch (err) {
      const reason = err instanceof Error ? err.message : 'Connection failed';
      if (kind !== 'mock' && options.fallbackToMock !== false) {
        await this.detachCurrent();
        await this.attachAndConnect('mock', `${reason} -> Mock active`);
        return { activeKind: 'mock', fellBackToMock: true, reason };
      }
      throw err;
    }
  }

  async reconnect(): Promise<TransportSwitchResult> {
    return this.connect(this.activeKind, { fallbackToMock: true });
  }

  async send(frame: Uint8Array): Promise<void> {
    return this.adapters[this.activeKind].send(frame);
  }

  onMessage(listener: TransportMessageListener): () => void {
    this.msgListeners.add(listener);
    return () => this.msgListeners.delete(listener);
  }

  onStatus(listener: TransportStatusListener): () => void {
    this.statusListeners.add(listener);
    return () => this.statusListeners.delete(listener);
  }

  private async attachAndConnect(kind: TransportKind, overrideDetail?: string): Promise<void> {
    this.activeKind = kind;
    const adapter = this.adapters[kind];

    this.unsubMsg = adapter.onMessage((frame) => {
      for (const cb of this.msgListeners) cb(frame);
    });
    this.unsubStatus = adapter.onStatus((status, detail) => {
      this.emitStatus(status, overrideDetail && status === 'connected' ? overrideDetail : detail);
    });

    await adapter.connect();
  }

  private async detachCurrent(): Promise<void> {
    this.unsubMsg?.();
    this.unsubStatus?.();
    this.unsubMsg = null;
    this.unsubStatus = null;
    const current = this.adapters[this.activeKind];
    if (current.getStatus() === 'connected') {
      await current.disconnect();
    }
  }

  private emitStatus(status: TransportStatus, detail?: string): void {
    for (const cb of this.statusListeners) {
      cb(status, detail);
    }
  }
}
