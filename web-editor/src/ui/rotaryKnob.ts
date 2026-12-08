export interface RotaryKnobOptions {
  id: string;
  label: string;
  unit: string;
  min: number;
  max: number;
  step: number;
  value: number;
  defaultValue: number;
  accent: string;
  onChange: (nextValue: number) => void;
}

function snapToStep(raw: number, min: number, max: number, step: number): number {
  const clamped = Math.max(min, Math.min(max, raw));
  const steps = Math.round((clamped - min) / step);
  const snapped = min + steps * step;
  const decimals = (String(step).split('.')[1] ?? '').length;
  return Number(Math.max(min, Math.min(max, snapped)).toFixed(decimals));
}

export function formatKnobValue(val: number, unit: string): string {
  const rounded = Number.isInteger(val) ? String(val) : val.toFixed(1);
  return unit ? `${rounded} ${unit}` : rounded;
}

/**
 * Interactive SVG rotary knob with luminous arc ring, pointer drag (vertical/horizontal),
 * mouse wheel, double-click reset, and full ARIA slider keyboard support.
 */
export function createRotaryKnob(opts: RotaryKnobOptions): HTMLElement {
  const wrap = document.createElement('div');
  wrap.className = 'knob-cell';

  const labelEl = document.createElement('span');
  labelEl.className = 'knob-label';
  labelEl.id = `${opts.id}-lbl`;
  labelEl.textContent = opts.label;

  const dial = document.createElement('div');
  dial.className = 'knob-dial';
  dial.id = opts.id;
  dial.tabIndex = 0;
  dial.setAttribute('role', 'slider');
  dial.setAttribute('aria-labelledby', labelEl.id);
  dial.setAttribute('aria-valuemin', String(opts.min));
  dial.setAttribute('aria-valuemax', String(opts.max));

  const radius = 24;
  const circumference = 2 * Math.PI * radius;
  const arcLen = circumference * 0.75; // 270 degrees

  dial.innerHTML = `
    <svg class="knob-svg" viewBox="0 0 64 64" width="60" height="60" aria-hidden="true">
      <defs>
        <radialGradient id="${opts.id}-cap" cx="35%" cy="30%" r="70%">
          <stop offset="0%" stop-color="#3a414d" />
          <stop offset="65%" stop-color="#191d24" />
          <stop offset="100%" stop-color="#0d0f13" />
        </radialGradient>
      </defs>
      <!-- 270° background track (rotated so gap is at bottom) -->
      <circle
        cx="32" cy="32" r="${radius}"
        fill="none"
        stroke="rgba(255,255,255,0.09)"
        stroke-width="3"
        stroke-linecap="round"
        stroke-dasharray="${arcLen.toFixed(2)} ${circumference.toFixed(2)}"
        transform="rotate(135 32 32)"
      />
      <!-- Luminous active arc -->
      <circle
        class="knob-arc"
        cx="32" cy="32" r="${radius}"
        fill="none"
        stroke="${opts.accent}"
        stroke-width="3"
        stroke-linecap="round"
        stroke-dasharray="${arcLen.toFixed(2)} ${circumference.toFixed(2)}"
        stroke-dashoffset="${arcLen.toFixed(2)}"
        transform="rotate(135 32 32)"
      />
      <!-- Metallic knob body -->
      <circle cx="32" cy="32" r="17.5" fill="rgba(0,0,0,0.55)" />
      <circle cx="32" cy="32" r="16.5" fill="url(#${opts.id}-cap)" stroke="rgba(255,255,255,0.16)" stroke-width="1" />
      <!-- Rotating pointer group -->
      <g class="knob-pointer" transform="rotate(0 32 32)">
        <line x1="32" y1="32" x2="32" y2="18.5" stroke="${opts.accent}" stroke-width="2.2" stroke-linecap="round" />
      </g>
    </svg>
  `;

  const valueEl = document.createElement('span');
  valueEl.className = 'knob-value';

  const arcEl = dial.querySelector('.knob-arc') as SVGCircleElement;
  const pointerEl = dial.querySelector('.knob-pointer') as SVGGElement;

  let current = opts.value;

  const syncVisuals = (val: number): void => {
    const norm = (val - opts.min) / Math.max(1e-6, opts.max - opts.min);
    const clampedNorm = Math.max(0, Math.min(1, norm));
    const offset = arcLen * (1 - clampedNorm);
    const angle = -135 + clampedNorm * 270;

    arcEl.style.strokeDashoffset = offset.toFixed(2);
    pointerEl.setAttribute('transform', `rotate(${angle.toFixed(1)} 32 32)`);
    const formatted = formatKnobValue(val, opts.unit);
    valueEl.textContent = formatted;
    dial.setAttribute('aria-valuenow', String(val));
    dial.setAttribute('aria-valuetext', formatted);
  };

  const commitValue = (nextRaw: number): void => {
    const next = snapToStep(nextRaw, opts.min, opts.max, opts.step);
    if (next === current) return;
    current = next;
    syncVisuals(current);
    opts.onChange(current);
  };

  syncVisuals(current);

  // Pointer drag (vertical up or horizontal right increases value)
  let dragging = false;
  let startX = 0;
  let startY = 0;
  let startVal = current;

  dial.addEventListener('pointerdown', (e) => {
    dragging = true;
    startX = e.clientX;
    startY = e.clientY;
    startVal = current;
    dial.setPointerCapture(e.pointerId);
    e.preventDefault();
  });

  dial.addEventListener('pointermove', (e) => {
    if (!dragging) return;
    const dx = e.clientX - startX;
    const dy = startY - e.clientY; // up is positive
    const deltaPx = Math.abs(dy) >= Math.abs(dx) ? dy : dx;
    const sensitivity = e.shiftKey ? 450 : 150;
    const range = opts.max - opts.min;
    commitValue(startVal + (deltaPx / sensitivity) * range);
  });

  const endDrag = (e: PointerEvent): void => {
    if (!dragging) return;
    dragging = false;
    if (dial.hasPointerCapture(e.pointerId)) {
      dial.releasePointerCapture(e.pointerId);
    }
  };
  dial.addEventListener('pointerup', endDrag);
  dial.addEventListener('pointercancel', endDrag);

  // Mouse wheel
  dial.addEventListener(
    'wheel',
    (e) => {
      e.preventDefault();
      const dir = e.deltaY < 0 ? 1 : -1;
      const mult = e.shiftKey ? 5 : 1;
      commitValue(current + dir * opts.step * mult);
    },
    { passive: false },
  );

  // Double-click reset to default
  dial.addEventListener('dblclick', () => {
    commitValue(opts.defaultValue);
  });

  // Keyboard support
  dial.addEventListener('keydown', (e) => {
    const bigStep = (opts.max - opts.min) / 10;
    if (e.key === 'ArrowUp' || e.key === 'ArrowRight') {
      e.preventDefault();
      commitValue(current + opts.step);
    } else if (e.key === 'ArrowDown' || e.key === 'ArrowLeft') {
      e.preventDefault();
      commitValue(current - opts.step);
    } else if (e.key === 'PageUp') {
      e.preventDefault();
      commitValue(current + bigStep);
    } else if (e.key === 'PageDown') {
      e.preventDefault();
      commitValue(current - bigStep);
    } else if (e.key === 'Home') {
      e.preventDefault();
      commitValue(opts.min);
    } else if (e.key === 'End') {
      e.preventDefault();
      commitValue(opts.max);
    }
  });

  wrap.append(labelEl, dial, valueEl);
  return wrap;
}

/**
 * Dedicated enlarged PolyTune 3 LED matrix display for the Inspector console.
 */
export function createPolyTuneDisplay(a4Hz: number, muted: boolean): HTMLElement {
  const box = document.createElement('div');
  box.className = 'polytune-console';

  const ledDots = [
    { x: 24, y: 40, c: '#ef4444', on: false },
    { x: 35, y: 31, c: '#ef4444', on: false },
    { x: 47, y: 24, c: '#f97316', on: false },
    { x: 60, y: 19, c: '#f59e0b', on: false },
    { x: 74, y: 16, c: '#84cc16', on: true },
    { x: 88, y: 14, c: '#22c55e', on: true },
    { x: 102, y: 13, c: '#4ade80', on: true },
    { x: 116, y: 14, c: '#22c55e', on: true },
    { x: 130, y: 16, c: '#84cc16', on: true },
    { x: 144, y: 19, c: '#f59e0b', on: false },
    { x: 157, y: 24, c: '#f97316', on: false },
    { x: 169, y: 31, c: '#ef4444', on: false },
    { x: 180, y: 40, c: '#ef4444', on: false },
  ]
    .map(
      (d) =>
        `<circle cx="${d.x}" cy="${d.y}" r="${d.on ? 3.2 : 2.5}" fill="${d.c}" opacity="${d.on ? 1 : 0.25}" />`,
    )
    .join('');

  box.innerHTML = `
    <div class="polytune-matrix">
      <svg viewBox="0 0 204 82" width="204" height="82" aria-label="PolyTune LED Matrix">
        <rect x="2" y="2" width="200" height="78" rx="8" fill="#06080b" stroke="rgba(255,255,255,0.12)" stroke-width="1" />
        ${ledDots}
        <text x="102" y="54" text-anchor="middle" fill="#4ade80" font-family="monospace" font-size="24" font-weight="700" letter-spacing="0.08em">A1</text>
        <text x="102" y="71" text-anchor="middle" font-family="Inter, sans-serif" font-size="9" font-weight="700">
          <tspan fill="#009FE3">poly</tspan><tspan fill="#94a3b8">tune 3</tspan>
        </text>
      </svg>
    </div>
    <div class="polytune-telemetry">
      <div class="polytune-metric">
        <span class="knob-label">Frequency</span>
        <span class="polytune-num">55.00 Hz</span>
      </div>
      <div class="polytune-metric">
        <span class="knob-label">Deviation</span>
        <span class="polytune-num">0.0 cents</span>
      </div>
      <div class="polytune-metric">
        <span class="knob-label">Calibration</span>
        <span class="polytune-num">A4 = ${a4Hz} Hz</span>
      </div>
      <span class="badge ${muted ? 'ok' : 'warn'}">${muted ? 'Output Muted' : 'Thru Active'}</span>
    </div>
  `;
  return box;
}
