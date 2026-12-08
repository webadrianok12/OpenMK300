import { BLOCK_DEFINITIONS } from '../model/dspSchema.ts';
import type { SlotState } from '../model/chainState.ts';

interface KnobSpec {
  x: number;
  y: number;
  r: number;
  angleDeg: number;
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

function renderKnob(k: KnobSpec, accent: string, lightBody = false): string {
  const rad = ((k.angleDeg - 90) * Math.PI) / 180;
  const x2 = k.x + Math.cos(rad) * (k.r - 2);
  const y2 = k.y + Math.sin(rad) * (k.r - 2);
  const fillUrl = lightBody ? 'url(#knobGradDark)' : 'url(#knobGrad)';
  return `
    <g>
      <circle cx="${k.x}" cy="${k.y}" r="${k.r + 1.5}" fill="rgba(0,0,0,0.42)" />
      <circle cx="${k.x}" cy="${k.y}" r="${k.r}" fill="${fillUrl}" stroke="rgba(255,255,255,0.22)" stroke-width="0.9" />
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
  lightChassis?: boolean;
} {
  switch (slot.type) {
    case 'gate':
      // Studio/pedal noise gate: dark gunmetal charcoal
      return { top: '#242830', bot: '#13161b', accent: '#38bdf8', border: '#475569', label: 'GATE' };
    case 'comp':
      // Bass compressor: brushed steel / slate-blue
      return { top: '#2a384a', bot: '#151d28', accent: '#38bdf8', border: '#64748b', label: 'COMP' };
    case 'oc5':
      // Octave pedal: pearl off-white chassis
      return { top: '#eef1f5', bot: '#cfd6e0', accent: '#2563eb', border: '#94a3b8', label: 'OC-5', lightChassis: true };
    case 'pitch':
      // Drop/pitch shifter: deep crimson / burgundy
      return { top: '#7f1625', bot: '#420912', accent: '#fda4af', border: '#dc2626', label: 'PITCH' };
    case 'synth':
      // Bass synth: electric purple / blue-violet
      return { top: '#311a63', bot: '#170b33', accent: '#38bdf8', border: '#7c3aed', label: 'SYNTH' };
    case 'amp_nam':
      // Generic unbranded bass preamp/amp module
      return { top: '#26221e', bot: '#141210', accent: '#f59e0b', border: '#78716c', label: 'AMP NAM' };
    case 'cab_ir':
      // Generic unbranded cabinet/IR module
      return { top: '#1d1f23', bot: '#101114', accent: '#fbbf24', border: '#52525b', label: 'CAB IR' };
    case 'tuner':
      // TC Electronic PolyTune 3 inspired pearl-white tuner (kept intact)
      return { top: '#f4f6f8', bot: '#d7dce3', accent: '#009FE3', border: '#cbd5e1', label: 'POLYTUNE', lightChassis: true };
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
    case 'gate':
      // Gate threshold & open/closed indicator bar
      return `
        <rect x="20" y="47" width="48" height="14" rx="3" fill="#0b0d11" stroke="rgba(255,255,255,0.12)" stroke-width="0.8" />
        <line x1="25" y1="54" x2="48" y2="54" stroke="${accent}" stroke-width="2.2" stroke-linecap="round" />
        <circle cx="59" cy="54" r="2.2" fill="#34d399" />
      `;
    case 'comp':
      // 5-LED Gain Reduction meter bar (bass compressor style)
      return `
        <rect x="19" y="47" width="50" height="14" rx="3" fill="#090d14" stroke="rgba(255,255,255,0.14)" stroke-width="0.8" />
        <circle cx="27" cy="54" r="2.2" fill="#34d399" />
        <circle cx="35.5" cy="54" r="2.2" fill="#34d399" />
        <circle cx="44" cy="54" r="2.2" fill="#fbbf24" />
        <circle cx="52.5" cy="54" r="2.2" fill="#f97316" opacity="0.35" />
        <circle cx="61" cy="54" r="2.2" fill="#ef4444" opacity="0.25" />
      `;
    case 'oc5':
      // Recessed dark control band + Vintage/Clean mode switch
      return `
        <rect x="8" y="45" width="72" height="16" rx="3" fill="#1e293b" />
        <text x="24" y="55.5" text-anchor="middle" fill="#94a3b8" font-family="monospace" font-size="6.5" font-weight="700">VINT</text>
        <rect x="38" y="49.5" width="12" height="7" rx="3.5" fill="#0f172a" stroke="rgba(255,255,255,0.25)" stroke-width="0.7" />
        <circle cx="${(slot.params.mode ?? 0) >= 0.5 ? 46 : 42}" cy="53" r="2.2" fill="${accent}" />
        <text x="64" y="55.5" text-anchor="middle" fill="#94a3b8" font-family="monospace" font-size="6.5" font-weight="700">POLY</text>
      `;
    case 'pitch': {
      // Compact semitone 7-segment style window on crimson Drop-inspired chassis
      const st = Math.round(slot.params.semitones ?? 12);
      const txt = st > 0 ? `+${st}` : `${st}`;
      return `
        <rect x="24" y="45" width="40" height="17" rx="3" fill="#140407" stroke="rgba(255,255,255,0.2)" stroke-width="0.8" />
        <text x="44" y="57.5" text-anchor="middle" fill="#f87171" font-family="monospace" font-size="11" font-weight="700">${txt}</text>
      `;
    }
    case 'synth':
      // Saw + resonant Ladder filter sweep on electric purple synth chassis
      return `
        <rect x="18" y="46" width="52" height="15" rx="3" fill="#0d071c" stroke="rgba(56,189,248,0.3)" stroke-width="0.8" />
        <path d="M 23 57 L 30 49 L 30 57 L 37 49 L 37 57 L 44 57 Q 51 57 54 49 Q 57 55 65 57" fill="none" stroke="${accent}" stroke-width="1.4" stroke-linejoin="round" />
      `;
    case 'amp_nam':
      // Generic unbranded preamp faceplate indicator
      return `
        <rect x="15" y="48" width="58" height="13" rx="2.5" fill="#0e0c0a" stroke="rgba(245,158,11,0.25)" stroke-width="0.8" />
        <line x1="20" y1="54.5" x2="68" y2="54.5" stroke="${accent}" stroke-width="1.2" opacity="0.55" stroke-dasharray="3 2" />
      `;
    case 'cab_ir':
      // Generic unbranded minimalist acoustic grille mesh
      return `
        <rect x="16" y="42" width="56" height="22" rx="3" fill="#0b0c0e" stroke="rgba(255,255,255,0.14)" stroke-width="0.8" />
        <line x1="18" y1="47" x2="70" y2="47" stroke="rgba(255,255,255,0.12)" stroke-width="1" />
        <line x1="18" y1="51" x2="70" y2="51" stroke="rgba(255,255,255,0.12)" stroke-width="1" />
        <line x1="18" y1="55" x2="70" y2="55" stroke="rgba(255,255,255,0.12)" stroke-width="1" />
        <line x1="18" y1="59" x2="70" y2="59" stroke="rgba(255,255,255,0.12)" stroke-width="1" />
      `;
    case 'tuner': {
      // PolyTune 3 black LED matrix display (kept intact)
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

function renderKnobsForPedal(slot: SlotState, accent: string, lightChassis = false): string {
  if (slot.type === 'tuner' || slot.type === 'split') return '';

  if (slot.type === 'merge') {
    const angles = computeKnobAngles(slot, 1);
    return renderKnob({ x: 44, y: 24, r: 8, angleDeg: angles[0] }, accent, lightChassis);
  }

  if (slot.type === 'amp_nam' || slot.type === 'synth') {
    const angles = computeKnobAngles(slot, 4);
    const coords = [
      { x: 20, y: 24, r: 6.5 },
      { x: 36, y: 24, r: 6.5 },
      { x: 52, y: 24, r: 6.5 },
      { x: 68, y: 24, r: 6.5 },
    ];
    return coords
      .map((c, i) => renderKnob({ ...c, angleDeg: angles[i] }, accent, lightChassis))
      .join('');
  }

  if (slot.type === 'comp' || slot.type === 'oc5') {
    const angles = computeKnobAngles(slot, 3);
    const coords = [
      { x: 22, y: 26, r: 7 },
      { x: 44, y: 22, r: 7 },
      { x: 66, y: 26, r: 7 },
    ];
    return coords
      .map((c, i) => renderKnob({ ...c, angleDeg: angles[i] }, accent, lightChassis))
      .join('');
  }

  const angles = computeKnobAngles(slot, 2);
  return [
    renderKnob({ x: 29, y: 26, r: 7.5, angleDeg: angles[0] }, accent, lightChassis),
    renderKnob({ x: 59, y: 26, r: 7.5, angleDeg: angles[1] }, accent, lightChassis),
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

  const labelFill = pal.lightChassis ? '#1e293b' : '#f1f5f9';
  const idxFill = pal.lightChassis ? 'rgba(15,23,42,0.45)' : 'rgba(255,255,255,0.36)';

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
        <linearGradient id="knobGradDark" x1="0%" y1="0%" x2="100%" y2="100%">
          <stop offset="0%" stop-color="#334155" />
          <stop offset="100%" stop-color="#0f172a" />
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
      ${renderKnobsForPedal(slot, pal.accent, pal.lightChassis)}
      ${renderCustomGraphic(slot, pal.accent)}

      <!-- Pedal Nameplate -->
      ${
        slot.type === 'tuner'
          ? ''
          : `<text x="44" y="75" text-anchor="middle" fill="${labelFill}" font-family="Inter, sans-serif" font-size="9.5" font-weight="700" letter-spacing="0.06em">${pal.label}</text>`
      }
      <text x="14" y="117" fill="${idxFill}" font-family="monospace" font-size="7.5">${slotTag}</text>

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
