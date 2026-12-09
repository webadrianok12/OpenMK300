import type {
  TransportAdapter,
  TransportMessageListener,
  TransportStatus,
  TransportStatusListener,
} from './TransportAdapter.ts';

export interface MidiPortInfo {
  id: string;
  name: string;
  direction: 'input' | 'output';
}

/**
 * WebMIDI SysEx transport for USB-MIDI (Sinco-Midi) and BLE MIDI.
 * Includes device hot-plug detection (onstatechange), port selection, and clean SysEx assembly.
 */
export class WebMidiTransport implements TransportAdapter {
  readonly kind = 'webmidi' as const;
  readonly label = 'WebMIDI (USB / BLE)';

  private status: TransportStatus = 'disconnected';
  private access: MIDIAccess | null = null;
  private input: MIDIInput | null = null;
  private output: MIDIOutput | null = null;
  private preferredOutputId: string | null = null;
  private preferredInputId: string | null = null;
  private rxSysExBuffer: number[] = [];
  private inSysEx = false;
  private msgListeners = new Set<TransportMessageListener>();
  private statusListeners = new Set<TransportStatusListener>();

  isSupported(): boolean {
    return typeof navigator !== 'undefined' && typeof navigator.requestMIDIAccess === 'function';
  }

  getStatus(): TransportStatus {
    return this.status;
  }

  listPorts(): { inputs: MidiPortInfo[]; outputs: MidiPortInfo[] } {
    if (!this.access) {
      return { inputs: [], outputs: [] };
    }
    const inputs = Array.from(this.access.inputs.values())
      .filter((p) => p.state === 'connected')
      .map((p) => ({ id: p.id, name: p.name ?? 'MIDI In', direction: 'input' as const }));
    const outputs = Array.from(this.access.outputs.values())
      .filter((p) => p.state === 'connected')
      .map((p) => ({ id: p.id, name: p.name ?? 'MIDI Out', direction: 'output' as const }));
    return { inputs, outputs };
  }

  selectPorts(outputId: string | null, inputId: string | null = null): void {
    this.preferredOutputId = outputId;
    this.preferredInputId = inputId;
    if (this.access) {
      this.bindMatchingPorts();
    }
  }

  async connect(): Promise<void> {
    if (!this.isSupported()) {
      this.setStatus('error', 'WebMIDI not supported in this browser');
      throw new Error('WebMIDI not supported');
    }

    this.setStatus('connecting', 'Requesting MIDI SysEx access...');
    try {
      this.access = await navigator.requestMIDIAccess({ sysex: true });
      this.access.onstatechange = () => this.handleStateChange();
      this.bindMatchingPorts();
    } catch (err) {
      const msg = err instanceof Error ? err.message : 'WebMIDI connection failed';
      this.setStatus('error', msg);
      throw err;
    }
  }

  private bindMatchingPorts(): void {
    if (!this.access) return;
    const outputs = Array.from(this.access.outputs.values()).filter(
      (p) => p.state === 'connected',
    );
    const inputs = Array.from(this.access.inputs.values()).filter(
      (p) => p.state === 'connected',
    );

    const matchPort = <T extends MIDIPort>(ports: T[], preferredId: string | null): T | null => {
      if (preferredId) {
        const exact = ports.find((p) => p.id === preferredId);
        if (exact) return exact;
      }
      return ports.find((p) => /sinco|mk-?300|jieli/i.test(p.name ?? '')) ?? ports[0] ?? null;
    };

    if (this.input) {
      this.input.onmidimessage = null;
    }
    this.rxSysExBuffer = [];
    this.inSysEx = false;

    this.output = matchPort(outputs, this.preferredOutputId);
    this.input = matchPort(inputs, this.preferredInputId);

    if (!this.output) {
      this.setStatus('error', 'No MIDI output device found');
      throw new Error('No MIDI output device found');
    }

    if (this.input) {
      this.input.onmidimessage = (ev: MIDIMessageEvent) => {
        if (!ev.data || ev.data.length === 0) return;
        this.handleMidiBytes(ev.data);
      };
    }

    this.setStatus('connected', `Connected: ${this.output.name ?? 'MIDI Port'}`);
  }

  private handleMidiBytes(data: Uint8Array): void {
    if (data[0] === 0xf0 && data[data.length - 1] === 0xf7) {
      const frame = new Uint8Array(data);
      for (const cb of this.msgListeners) {
        cb(frame);
      }
      this.rxSysExBuffer = [];
      this.inSysEx = false;
      return;
    }

    for (const byte of data) {
      if (byte === 0xf0) {
        this.rxSysExBuffer = [byte];
        this.inSysEx = true;
      } else if (this.inSysEx) {
        this.rxSysExBuffer.push(byte);
        if (byte === 0xf7) {
          this.inSysEx = false;
          const frame = new Uint8Array(this.rxSysExBuffer);
          this.rxSysExBuffer = [];
          for (const cb of this.msgListeners) {
            cb(frame);
          }
        }
      }
    }
  }

  private handleStateChange(): void {
    if (!this.access) return;
    try {
      const stillConnected =
        this.output &&
        this.output.state === 'connected' &&
        Array.from(this.access.outputs.values()).some((o) => o.id === this.output?.id);

      if (!stillConnected) {
        this.bindMatchingPorts();
      }
    } catch {
      this.setStatus('error', 'MIDI device disconnected');
    }
  }

  async disconnect(): Promise<void> {
    if (this.input) {
      this.input.onmidimessage = null;
    }
    if (this.access) {
      this.access.onstatechange = null;
    }
    this.input = null;
    this.output = null;
    this.access = null;
    this.setStatus('disconnected', 'WebMIDI disconnected');
  }

  async send(frame: Uint8Array): Promise<void> {
    if (this.status !== 'connected' || !this.output) {
      throw new Error('WebMIDI is not connected');
    }
    this.output.send(frame);
  }

  onMessage(listener: TransportMessageListener): () => void {
    this.msgListeners.add(listener);
    return () => this.msgListeners.delete(listener);
  }

  onStatus(listener: TransportStatusListener): () => void {
    this.statusListeners.add(listener);
    return () => this.statusListeners.delete(listener);
  }

  private setStatus(status: TransportStatus, detail?: string): void {
    this.status = status;
    for (const cb of this.statusListeners) {
      cb(status, detail);
    }
  }
}
