/**
 * Rate-limited / debounced dispatcher for PARAM_SET_LIVE updates.
 * Prevents saturating WebMIDI / WebSerial while dragging sliders,
 * while guaranteeing the final value is always flushed on trailing edge.
 */
export class LiveParamScheduler {
  private readonly minIntervalMs: number;
  private readonly dispatchFn: (slotIndex: number, paramIndex: number, value: number) => void;
  private lastSentAt = new Map<string, number>();
  private pending = new Map<
    string,
    { slotIndex: number; paramIndex: number; value: number; timer: ReturnType<typeof setTimeout> }
  >();

  constructor(
    minIntervalMs: number,
    dispatchFn: (slotIndex: number, paramIndex: number, value: number) => void,
  ) {
    this.minIntervalMs = minIntervalMs;
    this.dispatchFn = dispatchFn;
  }

  schedule(slotIndex: number, paramIndex: number, value: number): void {
    const key = `${slotIndex}:${paramIndex}`;
    const now = Date.now();
    const last = this.lastSentAt.get(key) ?? 0;
    const elapsed = now - last;

    const existing = this.pending.get(key);
    if (existing) {
      clearTimeout(existing.timer);
      this.pending.delete(key);
    }

    if (elapsed >= this.minIntervalMs) {
      this.lastSentAt.set(key, now);
      this.dispatchFn(slotIndex, paramIndex, value);
      return;
    }

    const delay = this.minIntervalMs - elapsed;
    const timer = setTimeout(() => {
      this.pending.delete(key);
      this.lastSentAt.set(key, Date.now());
      this.dispatchFn(slotIndex, paramIndex, value);
    }, delay);

    this.pending.set(key, { slotIndex, paramIndex, value, timer });
  }

  flushAll(): void {
    for (const [key, item] of this.pending.entries()) {
      clearTimeout(item.timer);
      this.lastSentAt.set(key, Date.now());
      this.dispatchFn(item.slotIndex, item.paramIndex, item.value);
    }
    this.pending.clear();
  }

  clear(): void {
    for (const item of this.pending.values()) {
      clearTimeout(item.timer);
    }
    this.pending.clear();
  }
}
