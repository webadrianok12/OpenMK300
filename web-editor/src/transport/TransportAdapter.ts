export type TransportKind = 'mock' | 'webmidi' | 'webserial';
export type TransportStatus = 'disconnected' | 'connecting' | 'connected' | 'error';

export type TransportMessageListener = (frame: Uint8Array) => void;
export type TransportStatusListener = (status: TransportStatus, detail?: string) => void;

export interface TransportAdapter {
  readonly kind: TransportKind;
  readonly label: string;
  isSupported(): boolean;
  getStatus(): TransportStatus;
  connect(): Promise<void>;
  disconnect(): Promise<void>;
  send(frame: Uint8Array): Promise<void>;
  onMessage(listener: TransportMessageListener): () => void;
  onStatus(listener: TransportStatusListener): () => void;
}
