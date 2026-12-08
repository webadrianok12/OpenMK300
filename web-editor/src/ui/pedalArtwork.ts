import { BLOCK_DEFINITIONS } from '../model/dspSchema.ts';
import type { SlotState } from '../model/chainState.ts';

interface KnobSpec {
  x: number;
  y: number;
  r: number;
  angleDeg: number;
  label?: string;
}

function computeKnobAngles(slot: SlotState, maxKnobs: number): number[] {
  const def = BLOCK_DEFINITIONS[slot.type];
  const rangeParams = def.params.filter((p) => p.kind === 'range').slice(0, maxKnobs);
  const angles: number[] = [];
  for (let i = 0; i < maxKnobs; i++) {
    const p = rangeParams[i];
    if (!p) {
      angles.push(-35 + i * 35);
    } else {
      const val = slot.params[p.key] ?? p.defaultValue;
      const norm = (val - p.min) / Math.max(1e-6, p.max - p.min);
      angles.push(-135 + Math.max(0, Math.min(1, norm)) * 270);
    }
  }
  return angles;
}

function renderKnob(k: KnobSpec, accent: string): string {
  const rad = ((k.angleDeg - 90) * Math.PI) / 180;
  const x2 = k.x + Math.cos(rad) * (k.r - 2);
  const y2 = k.y + Math.sin(rad) * (k.r - 2);
  return `
    <g>
      <circle cx="${k.x}" cy="${k.y}" r="${k.r + 1.5}" fill="rgba(0,0,0,0.45)" />
      <circle cx="${k.x}" cy="${k.y}" r="${k.r}" fill="url(#knobGrad)" stroke="rgba(255,255,255,0.22)" stroke-width="0.9" />
      <line x1="${k.x}" y1="${k.y}" x2="${x2.toFixed(1)}" y2="${y2.toFixed(1)}" stroke="${accent}" stroke-width="1.8" stroke-linecap="round" />
    </g>
  `;
}

function getPalette(slot: SlotState): {
  top: string;
  bot: string;
  accent: string;
  border: string;
  label: string;
} {
  switch (slot.type) {
    case 'gate':
      return { top: '#252b34', bot: '#14181e', accent: '#38bdf8', border: '#475569', label: 'GATE' };
    case 'comp':
      return { top: '#2f3742', bot: '#1a1f26', accent: '#22d3ee', border: '#64748b', label: 'COMP' };
    case 'oc5':
      return { top: '#172c4d', bot: '#0c172a', accent: '#60a5fa', border: '#3b82f6', label: 'OC-5' };
    case 'pitch':
      return { top: '#291845', bot: '#150c24', accent: '#c084fc', border: '#8b5cf6', label: 'PITCH' };
    case 'synth':
      return { top: '#36162c', bot: '#1b0b16', accent: '#f472b6', border: '#db2777', label: 'SYNTH' };
    case 'amp_nam':
      return { top: '#331e12', bot: '#190e08', accent: '#f59e0b', border: '#d97706', label: 'AMP NAM' };
    case 'cab_ir':
      return { top: '#222428', bot: '#111215', accent: '#fbbf24', border: '#52525b', label: 'CAB IR' };
    case 'tuner':
      return { top: '#f4f6f8', bot: '#d7dce3', accent: '#009FE3', border: '#cbd5e1', label: 'POLYTUNE' };
    case 'split':
      return { top: '#14263a', bot: '#0b1521', accent: '#60a5fa', border: '#3b82f6', label: 'SPLIT' };
    case 'merge':
      return { top: '#14263a', bot: '#0b1521', accent: '#60a5fa', border: '#3b82f6', label: 'MERGE' };
    default:
      return { top: '#232830', bot: '#14171c', accent: '#94a3b8', border: '#475569', label: 'GAIN/EQ' };
  }
}

function renderCustomGraphic(slot: SlotState, accent: string): string {
  switch (slot.type) {
    case 'comp':
      // Mini analog VU meter window
      return `
        <rect x="21" y="47" width="46" height="16" rx="3" fill="#090c10" stroke="rgba(255,255,255,0.14)" stroke-width="0.8" />
        <path d="M 27 59 Q 44 49 61 59" fill="none" stroke="rgba(255,255,255,0.2)" stroke-width="1" />
        <line x1="44" y1="61" x2="52" y2="51" stroke="${accent}" stroke-width="1.3" stroke-linecap="round" />
      `;
    case 'oc5':
      // Vintage/Clean toggle switch + octave badge
      return `
        <rect x="38" y="48" width="12" height="7" rx="3.5" fill="#0b1018" stroke="rgba(255,255,255,0.2)" stroke-width="0.7" />
        <circle cx="${(slot.params.mode ?? 0) >= 0.5 ? 46 : 42}" cy="51.5" r="2.2" fill="${accent}" />
      `;
    case 'pitch': {
      const st = Math.round(slot.params.semitones ?? 12);
      const txt = st > 0 ? `+${st}` : `${st}`;
      return `
        <rect x="26" y="46" width="36" height="16" rx="3" fill="#090612" stroke="rgba(192,132,252,0.3)" stroke-width="0.8" />
        <text x="44" y="57.5" text-anchor="middle" fill="${accent}" font-family="monospace" font-size="10" font-weight="700">${txt}</text>
      `;
    }
    case 'synth':
      // Saw + Ladder filter resonance curve
      return `
        <rect x="20" y="47" width="48" height="15" rx="3" fill="#10060e" stroke="rgba(244,114,182,0.25)" stroke-width="0.8" />
        <path d="M 25 58 L 32 50 L 32 58 L 39 50 L 39 58 L 46 58 Q 52 58 55 50 Q 58 56 63 58" fill="none" stroke="${accent}" stroke-width="1.3" stroke-linejoin="round" />
      `;
    case 'amp_nam':
      // Neural amp grille stripes
      return `
        <rect x="16" y="49" width="56" height="14" rx="2.5" fill="#0d0805" stroke="rgba(245,158,11,0.25)" stroke-width="0.8" />
        <line x1="20" y1="53" x2="68" y2="53" stroke="rgba(245,158,11,0.3)" stroke-width="1" />
        <line x1="20" y1="56" x2="68" y2="56" stroke="rgba(245,158,11,0.45)" stroke-width="1" />
        <line x1="20" y1="59" x2="68" y2="59" stroke="rgba(245,158,11,0.3)" stroke-width="1" />
      `;
    case 'cab_ir':
      // 4x10 speaker cones silhouette
      return `
        <g opacity="0.55">
          <circle cx="33" cy="52" r="7" fill="#0b0c0e" stroke="rgba(255,255,255,0.16)" stroke-width="0.8" />
          <circle cx="33" cy="52" r="2.5" fill="#1f2329" />
          <circle cx="55" cy="52" r="7" fill="#0b0c0e" stroke="rgba(255,255,255,0.16)" stroke-width="0.8" />
          <circle cx="55" cy="52" r="2.5" fill="#1f2329" />
        </g>
      `;
    case 'tuner': {
      // PolyTune 3 black LED matrix display: curved LED arc (red/orange edges -> green center) + dot-matrix note
      const dots = [
        { cx: 23, cy: 36, c: '#ef4444', on: false },
        { cx: 28, cy: 30, c: '#f97316', on: false },
        { cx: 35, cy: 26, c: '#22c55e', on: true },
        { cx: 44, cy: 25, c: '#4ade80', on: true },
        { cx: 53, cy: 26, c: '#22c55e', on: true },
        { cx: 60, cy: 30, c: '#f97316', on: false },
        { cx: 65, cy: 36, c: '#ef4444', on: false },
      ];
      const arcDots = dots
        .map(
          (d) =>
            `<circle cx="${d.cx}" cy="${d.cy}" r="${d.on ? 2.1 : 1.7}" fill="${d.c}" opacity="${d.on ? 1 : 0.32}" />`,
        )
        .join('');
      return `
        <rect x="13" y="15" width="62" height="45" rx="4.5" fill="#07090c" stroke="#334155" stroke-width="1" />
        ${arcDots}
        <text x="44" y="49" text-anchor="middle" fill="#4ade80" font-family="monospace" font-size="14" font-weight="700" letter-spacing="0.08em">A1</text>
        <text x="44" y="72" text-anchor="middle" font-family="Inter, sans-serif" font-size="9.5" font-weight="800" letter-spacing="0.02em">
          <tspan fill="#009FE3">poly</tspan><tspan fill="#1e293b">tune</tspan>
        </text>
      `;
    }
    case 'split':
      return `
        <path d="M 20 50 L 38 50 L 52 38 L 68 38 M 38 50 L 52 62 L 68 62" fill="none" stroke="${accent}" stroke-width="2" stroke-linecap="round" stroke-linejoin="round" />
        <circle cx="38" cy="50" r="3" fill="${accent}" />
      `;
    case 'merge':
      return `
        <path d="M 20 38 L 36 38 L 50 50 L 68 50 M 20 62 L 36 62 L 50 50" fill="none" stroke="${accent}" stroke-width="2" stroke-linecap="round" stroke-linejoin="round" />
        <circle cx="50" cy="50" r="3" fill="${accent}" />
      `;
    default:
      return `
        <path d="M 22 57 Q 33 48 44 54 T 66 52" fill="none" stroke="${accent}" stroke-width="1.4" opacity="0.7" />
      `;
  }
}

function renderKnobsForPedal(slot: SlotState, accent: string): string {
  if (slot.type === 'tuner' || slot.type === 'split') return '';

  if (slot.type === 'merge') {
    const angles = computeKnobAngles(slot, 1);
    return renderKnob({ x: 44, y: 24, r: 8, angleDeg: angles[0] }, accent);
  }

  if (slot.type === 'amp_nam' || slot.type === 'synth') {
    const angles = computeKnobAngles(slot, 4);
    const coords = [
      { x: 20, y: 24, r: 6.5 },
      { x: 36, y: 24, r: 6.5 },
      { x: 52, y: 24, r: 6.5 },
      { x: 68, y: 24, r: 6.5 },
    ];
    return coords.map((c, i) => renderKnob({ ...c, angleDeg: angles[i] }, accent)).join('');
  }

  if (slot.type === 'comp' || slot.type === 'oc5') {
    const angles = computeKnobAngles(slot, 3);
    const coords = [
      { x: 22, y: 26, r: 7 },
      { x: 44, y: 22, r: 7 },
      { x: 66, y: 26, r: 7 },
    ];
    return coords.map((c, i) => renderKnob({ ...c, angleDeg: angles[i] }, accent)).join('');
  }

  const angles = computeKnobAngles(slot, 2);
  return [
    renderKnob({ x: 29, y: 26, r: 7.5, angleDeg: angles[0] }, accent),
    renderKnob({ x: 59, y: 26, r: 7.5, angleDeg: angles[1] }, accent),
  ].join('');
}

export function renderPedalSvg(
  slot: SlotState,
  index: number,
  inParallel: boolean,
): string {
  const pal = getPalette(slot);
  const gradId = `chassis-${slot.id}-${index}`;
  const isActive = !slot.bypassed;
  const ledFill = isActive ? pal.accent : '#262b33';
  const ledGlow = isActive
    ? `<circle cx="44" cy="86" r="7" fill="${pal.accent}" opacity="0.28" />`
    : '';
  const slotTag = inParallel
    ? `${String(index + 1).padStart(2, '0')}·${slot.lane}`
    : String(index + 1).padStart(2, '0');

  return `
    <svg class="pedal-svg" viewBox="0 0 88 128" width="88" height="128" aria-hidden="true">
      <defs>
        <linearGradient id="${gradId}" x1="0%" y1="0%" x2="0%" y2="100%">
          <stop offset="0%" stop-color="${pal.top}" />
          <stop offset="100%" stop-color="${pal.bot}" />
        </linearGradient>
        <linearGradient id="knobGrad" x1="0%" y1="0%" x2="100%" y2="100%">
          <stop offset="0%" stop-color="#4b5563" />
          <stop offset="100%" stop-color="#111318" />
        </linearGradient>
        <radialGradient id="stompGrad" cx="35%" cy="30%" r="70%">
          <stop offset="0%" stop-color="#94a3b8" />
          <stop offset="55%" stop-color="#334155" />
          <stop offset="100%" stop-color="#0f172a" />
        </radialGradient>
      </defs>

      <!-- Side input/output jack nuts -->
      <rect x="0" y="58" width="4" height="12" rx="1" fill="#475569" />
      <rect x="84" y="58" width="4" height="12" rx="1" fill="#475569" />

      <!-- Pedal Chassis -->
      <rect x="4" y="4" width="80" height="120" rx="11" fill="url(#${gradId})" stroke="${pal.border}" stroke-width="1.2" />
      <rect x="6" y="6" width="76" height="116" rx="9" fill="none" stroke="rgba(255,255,255,0.08)" stroke-width="0.8" />

      <!-- Corner screws -->
      <circle cx="11" cy="11" r="1.4" fill="rgba(255,255,255,0.22)" />
      <circle cx="77" cy="11" r="1.4" fill="rgba(255,255,255,0.22)" />
      <circle cx="11" cy="117" r="1.4" fill="rgba(255,255,255,0.18)" />
      <circle cx="77" cy="117" r="1.4" fill="rgba(255,255,255,0.18)" />

      <!-- Knobs & Custom Effect Graphic -->
      ${renderKnobsForPedal(slot, pal.accent)}
      ${renderCustomGraphic(slot, pal.accent)}

      <!-- Pedal Nameplate -->
      ${
        slot.type === 'tuner'
          ? ''
          : `<text x="44" y="75" text-anchor="middle" fill="#f1f5f9" font-family="Inter, sans-serif" font-size="9.5" font-weight="700" letter-spacing="0.06em">${pal.label}</text>`
      }
      <text x="14" y="117" fill="${slot.type === 'tuner' ? 'rgba(15,23,42,0.45)' : 'rgba(255,255,255,0.36)'}" font-family="monospace" font-size="7.5">${slotTag}</text>

      <!-- Status LED Jewel -->
      ${ledGlow}
      <circle cx="44" cy="86" r="3.4" fill="${ledFill}" stroke="rgba(0,0,0,0.6)" stroke-width="0.8" />

      <!-- Metallic Stomp Footswitch -->
      <circle cx="44" cy="105" r="11" fill="rgba(0,0,0,0.45)" />
      <circle cx="44" cy="105" r="9.5" fill="url(#stompGrad)" stroke="rgba(255,255,255,0.25)" stroke-width="0.9" />
      <circle cx="44" cy="105" r="5.5" fill="none" stroke="rgba(255,255,255,0.18)" stroke-width="0.7" />
    </svg>
  `;
}
