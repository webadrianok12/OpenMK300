import type {
  TransportAdapter,
  TransportMessageListener,
  TransportStatus,
  TransportStatusListener,
} from './TransportAdapter.ts';

interface SerialPortLike {
  open(options: { baudRate: number }): Promise<void>;
  close(): Promise<void>;
  readable: ReadableStream<Uint8Array> | null;
  writable: WritableStream<Uint8Array> | null;
}

interface NavigatorSerialLike {
  serial?: {
    requestPort(): Promise<SerialPortLike>;
  };
}

/**
 * Optional WebSerial CDC transport for high-speed debug / IR / NAM transfers.
 */
export class WebSerialTransport implements TransportAdapter {
  readonly kind = 'webserial' as const;
  readonly label = 'WebSerial (USB CDC)';

  private status: TransportStatus = 'disconnected';
  private port: SerialPortLike | null = null;
  private writer: WritableStreamDefaultWriter<Uint8Array> | null = null;
  private reader: ReadableStreamDefaultReader<Uint8Array> | null = null;
  private msgListeners = new Set<TransportMessageListener>();
  private statusListeners = new Set<TransportStatusListener>();

  isSupported(): boolean {
    return typeof navigator !== 'undefined' && 'serial' in navigator;
  }

  getStatus(): TransportStatus {
    return this.status;
  }

  async connect(): Promise<void> {
    const nav = navigator as unknown as NavigatorSerialLike;
    if (!nav.serial) {
      this.setStatus('error', 'WebSerial not supported in this browser');
      throw new Error('WebSerial not supported');
    }

    this.setStatus('connecting', 'Select USB Serial port...');
    try {
      this.port = await nav.serial.requestPort();
      await this.port.open({ baudRate: 115200 });
      this.writer = this.port.writable?.getWriter() ?? null;
      this.reader = this.port.readable?.getReader() ?? null;
      this.setStatus('connected', 'Serial port open (115200 baud)');
      void this.readLoop();
    } catch (err) {
      const msg = err instanceof Error ? err.message : 'WebSerial connection failed';
      this.setStatus('error', msg);
      throw err;
    }
  }

  async disconnect(): Promise<void> {
    try {
      await this.reader?.cancel();
      this.reader?.releaseLock();
      this.writer?.releaseLock();
      await this.port?.close();
    } catch {
      // Ignore close cleanup errors
    }
    this.reader = null;
    this.writer = null;
    this.port = null;
    this.setStatus('disconnected', 'WebSerial disconnected');
  }

  async send(frame: Uint8Array): Promise<void> {
    if (this.status !== 'connected' || !this.writer) {
      throw new Error('WebSerial is not connected');
    }
    await this.writer.write(frame);
  }

  onMessage(listener: TransportMessageListener): () => void {
    this.msgListeners.add(listener);
    return () => this.msgListeners.delete(listener);
  }

  onStatus(listener: TransportStatusListener): () => void {
    this.statusListeners.add(listener);
    return () => this.statusListeners.delete(listener);
  }

  private async readLoop(): Promise<void> {
    if (!this.reader) return;
    const buf: number[] = [];
    let inFrame = false;
    try {
      while (true) {
        const { value, done } = await this.reader.read();
        if (done || !value) break;
        for (const byte of value) {
          if (byte === 0xf0) {
            buf.length = 0;
            buf.push(byte);
            inFrame = true;
          } else if (inFrame) {
            buf.push(byte);
            if (byte === 0xf7) {
              inFrame = false;
              const frame = new Uint8Array(buf);
              for (const cb of this.msgListeners) {
                cb(frame);
              }
              buf.length = 0;
            }
          }
        }
      }
    } catch {
      // Stream closed
    }
  }

  private setStatus(status: TransportStatus, detail?: string): void {
    this.status = status;
    for (const cb of this.statusListeners) {
      cb(status, detail);
    }
  }
}
