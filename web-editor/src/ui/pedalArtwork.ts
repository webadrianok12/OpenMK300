import { BLOCK_DEFINITIONS } from '../model/dspSchema.ts';
import type { SlotState } from '../model/chainState.ts';

interface KnobSpec {
  x: number;
  y: number;
  r: number;
  angleDeg: number;
  amberCap?: boolean;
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
  const x2 = k.x + Math.cos(rad) * (k.r - 1.8);
  const y2 = k.y + Math.sin(rad) * (k.r - 1.8);
  const fillUrl = k.amberCap
    ? 'url(#knobGradAmber)'
    : lightBody
      ? 'url(#knobGradDark)'
      : 'url(#knobGrad)';
  const lineColor = k.amberCap ? '#111318' : accent;
  return `
    <g>
      <circle cx="${k.x}" cy="${k.y}" r="${k.r + 1.4}" fill="rgba(0,0,0,0.55)" />
      <circle cx="${k.x}" cy="${k.y}" r="${k.r}" fill="${fillUrl}" stroke="rgba(255,255,255,0.38)" stroke-width="0.95" />
      <line x1="${k.x}" y1="${k.y}" x2="${x2.toFixed(1)}" y2="${y2.toFixed(1)}" stroke="${lineColor}" stroke-width="1.9" stroke-linecap="round" />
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
      // Approved Gate: dark gunmetal charcoal
      return { top: '#242830', bot: '#13161b', accent: '#38bdf8', border: '#475569', label: 'GATE' };
    case 'comp':
      // Hyper Luminal dark aesthetic
      return { top: '#1f242c', bot: '#101318', accent: '#38bdf8', border: '#475569', label: 'COMP' };
    case 'oc5':
      // Boss OC-5 metallic brown aesthetic
      return { top: '#735138', bot: '#422c1d', accent: '#fbbf24', border: '#a88060', label: 'OC-5' };
    case 'pitch':
      // Drop crimson/burgundy
      return { top: '#7f1625', bot: '#420912', accent: '#fda4af', border: '#dc2626', label: 'PITCH' };
    case 'synth':
      // EHX Bass Micro Synth white chassis
      return { top: '#f2f4f7', bot: '#d4d9e1', accent: '#ef4444', border: '#cbd5e1', label: 'SYNTH', lightChassis: true };
    case 'amp_nam':
      // Markbass-inspired black + yellow-amber faceplate (100% unbranded)
      return { top: '#1b1c20', bot: '#0d0e11', accent: '#eab308', border: '#ca8a04', label: 'AMP NAM' };
    case 'cab_ir':
      // Hartke 410XL-inspired black cab + silver aluminum cones (100% unbranded)
      return { top: '#181a1e', bot: '#0b0c0f', accent: '#e2e8f0', border: '#3f3f46', label: 'CAB IR' };
    case 'tuner':
      // Approved PolyTune 3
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
      return `
        <rect x="20" y="47" width="48" height="14" rx="3" fill="#0b0d11" stroke="rgba(255,255,255,0.12)" stroke-width="0.8" />
        <line x1="25" y1="54" x2="48" y2="54" stroke="${accent}" stroke-width="2.2" stroke-linecap="round" />
        <circle cx="59" cy="54" r="2.2" fill="#34d399" />
      `;
    case 'comp': {
      // Hyper Luminal: center GR LED row + Ratio knob with dot scale below
      const ratios = [1.5, 2, 4, 8, 12];
      const activeLeds = 4;
      const grLeds = Array.from({ length: 8 }, (_, i) => {
        const cx = 19 + i * 7.1;
        const on = i < activeLeds;
        return `<circle cx="${cx.toFixed(1)}" cy="40" r="1.8" fill="${on ? '#38bdf8' : '#26303d'}" />`;
      }).join('');

      const ratioVal = slot.params.ratio ?? 4.5;
      const ratioNorm = (ratioVal - 1.5) / (12 - 1.5);
      const ratioAngle = -135 + Math.max(0, Math.min(1, ratioNorm)) * 270;
      const ratioDots = ratios
        .map((_, i) => {
          const deg = -120 + i * 60;
          const rad = ((deg - 90) * Math.PI) / 180;
          const dx = 44 + Math.cos(rad) * 10.5;
          const dy = 58 + Math.sin(rad) * 10.5;
          return `<circle cx="${dx.toFixed(1)}" cy="${dy.toFixed(1)}" r="1" fill="rgba(255,255,255,0.4)" />`;
        })
        .join('');

      return `
        <rect x="13" y="35.5" width="62" height="9" rx="2.5" fill="#090c10" stroke="rgba(255,255,255,0.1)" stroke-width="0.7" />
        ${grLeds}
        ${ratioDots}
        ${renderKnob({ x: 44, y: 58, r: 6.8, angleDeg: ratioAngle }, '#e2e8f0')}
      `;
    }
    case 'oc5': {
      // Boss OC-5: VINT / POLY slide switch + recessed label band
      const isPoly = (slot.params.mode ?? 0) >= 0.5;
      return `
        <rect x="10" y="42" width="68" height="16" rx="2.5" fill="#23170f" stroke="rgba(255,255,255,0.14)" stroke-width="0.7" />
        <text x="23" y="52.5" text-anchor="middle" fill="#e2e8f0" font-family="monospace" font-size="6" font-weight="700">VINT</text>
        <rect x="36" y="46.5" width="16" height="7" rx="2" fill="#0f0a07" stroke="rgba(255,255,255,0.22)" stroke-width="0.7" />
        <rect x="${isPoly ? 44 : 38}" y="47.5" width="6" height="5" rx="1" fill="${accent}" />
        <text x="65" y="52.5" text-anchor="middle" fill="#e2e8f0" font-family="monospace" font-size="6" font-weight="700">POLY</text>
      `;
    }
    case 'pitch': {
      const st = Math.round(slot.params.semitones ?? 12);
      const txt = st > 0 ? `+${st}` : `${st}`;
      return `
        <rect x="24" y="45" width="40" height="17" rx="3" fill="#140407" stroke="rgba(255,255,255,0.2)" stroke-width="0.8" />
        <text x="44" y="57.5" text-anchor="middle" fill="#f87171" font-family="monospace" font-size="11" font-weight="700">${txt}</text>
      `;
    }
    case 'synth': {
      // EHX Bass Micro Synth: black central faceplate with white vertical sliders + green/black bottom blocks
      const sliderVals = [
        (slot.params.dry_level ?? 20) / 100,
        (slot.params.sub_level ?? 80) / 100,
        (slot.params.saw_level ?? 65) / 100,
        (slot.params.square_level ?? 35) / 100,
        (slot.params.cutoff_hz ?? 320) / 4000,
        (slot.params.resonance ?? 48) / 95,
        (slot.params.env_amount ?? 75) / 100,
      ];
      const sliders = sliderVals
        .map((v, i) => {
          const x = 16 + i * 9.2;
          const clamped = Math.max(0, Math.min(1, v));
          const capY = 53 - clamped * 27;
          return `
            <line x1="${x.toFixed(1)}" y1="24" x2="${x.toFixed(1)}" y2="55" stroke="rgba(255,255,255,0.28)" stroke-width="1.3" stroke-linecap="round" />
            <rect x="${(x - 2.6).toFixed(1)}" y="${capY.toFixed(1)}" width="5.2" height="3.2" rx="0.8" fill="#f8fafc" />
          `;
        })
        .join('');

      return `
        <rect x="10" y="16" width="68" height="46" rx="3" fill="#101216" stroke="#334155" stroke-width="0.9" />
        ${sliders}
        <!-- Green / black blocks strip -->
        <rect x="12" y="65" width="12" height="6" rx="1" fill="#16a34a" />
        <rect x="26" y="65" width="12" height="6" rx="1" fill="#111827" />
        <rect x="40" y="65" width="12" height="6" rx="1" fill="#16a34a" />
        <rect x="54" y="65" width="12" height="6" rx="1" fill="#111827" />
        <rect x="68" y="65" width="8" height="6" rx="1" fill="#16a34a" />
      `;
    }
    case 'amp_nam':
      // Markbass-inspired black + yellow-amber stripes (100% unbranded)
      return `
        <rect x="8" y="13" width="72" height="2.5" rx="1" fill="#eab308" />
        <rect x="8" y="61" width="72" height="2.5" rx="1" fill="#eab308" />
        <rect x="15" y="44" width="58" height="12" rx="2" fill="#090a0c" stroke="rgba(234,179,8,0.35)" stroke-width="0.8" />
        <line x1="20" y1="50" x2="68" y2="50" stroke="#eab308" stroke-width="1.4" opacity="0.7" />
      `;
    case 'cab_ir':
      // Hartke 410XL-inspired 4 silver aluminum speaker cones + corner brackets (100% unbranded)
      return `
        <!-- Corner brackets -->
        <path d="M 5 14 L 5 5 L 14 5 M 74 5 L 83 5 L 83 14 M 5 114 L 5 123 L 14 123 M 74 123 L 83 123 L 83 114" fill="none" stroke="#64748b" stroke-width="2" stroke-linecap="round" />
        <!-- Dark grille + 4 aluminum cones -->
        <rect x="14" y="14" width="60" height="54" rx="4" fill="#090a0d" stroke="rgba(255,255,255,0.16)" stroke-width="0.9" />
        ${[
          { cx: 30, cy: 29 },
          { cx: 58, cy: 29 },
          { cx: 30, cy: 53 },
          { cx: 58, cy: 53 },
        ]
          .map(
            (s) => `
          <circle cx="${s.cx}" cy="${s.cy}" r="10.5" fill="url(#aluCone)" stroke="#334155" stroke-width="0.8" />
          <circle cx="${s.cx}" cy="${s.cy}" r="3.4" fill="#0f172a" />
        `,
          )
          .join('')}
      `;
    case 'tuner': {
      // Approved PolyTune 3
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
  // Tuner, Synth (vertical sliders), CabIR (4x10 grille), Split have no top rotary knobs
  if (
    slot.type === 'tuner' ||
    slot.type === 'synth' ||
    slot.type === 'cab_ir' ||
    slot.type === 'split'
  ) {
    return '';
  }

  if (slot.type === 'comp') {
    // Hyper Luminal: 4 knobs at top (Blend, Time, Output, Comp)
    const angles = computeKnobAngles(slot, 4);
    const coords = [
      { x: 18, y: 23, r: 6 },
      { x: 35.3, y: 23, r: 6 },
      { x: 52.6, y: 23, r: 6 },
      { x: 70, y: 23, r: 6 },
    ];
    return coords.map((c, i) => renderKnob({ ...c, angleDeg: angles[i] }, '#e2e8f0')).join('');
  }

  if (slot.type === 'oc5') {
    // Boss OC-5: 4 top knobs (Direct, +1, -1, -2)
    const angles = computeKnobAngles(slot, 4);
    const coords = [
      { x: 18, y: 25, r: 6 },
      { x: 35.3, y: 25, r: 6 },
      { x: 52.6, y: 25, r: 6 },
      { x: 70, y: 25, r: 6 },
    ];
    return coords.map((c, i) => renderKnob({ ...c, angleDeg: angles[i] }, accent)).join('');
  }

  if (slot.type === 'amp_nam') {
    // Markbass-inspired unbranded: mix of dark knobs and yellow-amber knobs
    const angles = computeKnobAngles(slot, 4);
    const coords = [
      { x: 20, y: 29, r: 6.5, amberCap: true },
      { x: 36, y: 29, r: 6.5, amberCap: false },
      { x: 52, y: 29, r: 6.5, amberCap: false },
      { x: 68, y: 29, r: 6.5, amberCap: true },
    ];
    return coords.map((c, i) => renderKnob({ ...c, angleDeg: angles[i] }, '#eab308')).join('');
  }

  if (slot.type === 'merge') {
    const angles = computeKnobAngles(slot, 1);
    return renderKnob({ x: 44, y: 24, r: 8, angleDeg: angles[0] }, accent, lightChassis);
  }

  const angles = computeKnobAngles(slot, 2);
  return [
    renderKnob({ x: 29, y: 26, r: 7.5, angleDeg: angles[0] }, accent, lightChassis),
    renderKnob({ x: 59, y: 26, r: 7.5, angleDeg: angles[1] }, accent, lightChassis),
  ].join('');
}

function renderFootswitch(slot: SlotState, ledFill: string, ledGlow: string): string {
  if (slot.type === 'oc5') {
    // Boss OC-5 wide rectangular rubberized footswitch pad at bottom
    return `
      ${ledGlow}
      <circle cx="44" cy="65" r="3.2" fill="${ledFill}" stroke="rgba(0,0,0,0.65)" stroke-width="0.8" />
      <rect x="13" y="84" width="62" height="33" rx="5" fill="#181512" stroke="rgba(255,255,255,0.2)" stroke-width="0.9" />
      <rect x="17" y="88" width="54" height="25" rx="3" fill="#221e1a" />
      <line x1="25" y1="96" x2="63" y2="96" stroke="rgba(255,255,255,0.12)" stroke-width="1.2" />
      <line x1="25" y1="101" x2="63" y2="101" stroke="rgba(255,255,255,0.12)" stroke-width="1.2" />
      <line x1="25" y1="106" x2="63" y2="106" stroke="rgba(255,255,255,0.12)" stroke-width="1.2" />
    `;
  }

  return `
    ${ledGlow}
    <circle cx="44" cy="86" r="3.4" fill="${ledFill}" stroke="rgba(0,0,0,0.6)" stroke-width="0.8" />
    <circle cx="44" cy="105" r="11" fill="rgba(0,0,0,0.45)" />
    <circle cx="44" cy="105" r="9.5" fill="url(#stompGrad)" stroke="rgba(255,255,255,0.25)" stroke-width="0.9" />
    <circle cx="44" cy="105" r="5.5" fill="none" stroke="rgba(255,255,255,0.18)" stroke-width="0.7" />
  `;
}

export function renderAmpHeadSvg(slot: SlotState, index: number, inParallel: boolean): string {
  const isActive = !slot.bypassed;
  const ledFill = isActive ? '#eab308' : '#262b33';
  const ledGlow = isActive ? '<circle cx="158" cy="24" r="7" fill="#eab308" opacity="0.32" />' : '';
  const slotTag = inParallel
    ? `${String(index + 1).padStart(2, '0')}·${slot.lane}`
    : String(index + 1).padStart(2, '0');
  const angles = computeKnobAngles(slot, 6);
  const knobSpecs: KnobSpec[] = [
    { x: 34, y: 54, r: 7.5, angleDeg: angles[0], amberCap: true },
    { x: 56, y: 54, r: 7.5, angleDeg: angles[1], amberCap: false },
    { x: 78, y: 54, r: 7.5, angleDeg: angles[2], amberCap: false },
    { x: 100, y: 54, r: 7.5, angleDeg: angles[3], amberCap: false },
    { x: 122, y: 54, r: 7.5, angleDeg: angles[4], amberCap: true },
    { x: 142, y: 54, r: 6.5, angleDeg: angles[5], amberCap: false },
  ];

  return `
    <svg class="pedal-svg pedal-svg-amp" viewBox="0 0 176 84" width="176" height="84" aria-hidden="true">
      <defs>
        <linearGradient id="ampGrad-${slot.id}" x1="0%" y1="0%" x2="0%" y2="100%">
          <stop offset="0%" stop-color="#2c3038" />
          <stop offset="100%" stop-color="#14161b" />
        </linearGradient>
        <linearGradient id="knobGrad" x1="0%" y1="0%" x2="100%" y2="100%">
          <stop offset="0%" stop-color="#5b6472" />
          <stop offset="100%" stop-color="#181c22" />
        </linearGradient>
        <linearGradient id="knobGradAmber" x1="0%" y1="0%" x2="100%" y2="100%">
          <stop offset="0%" stop-color="#fde047" />
          <stop offset="100%" stop-color="#eab308" />
        </linearGradient>
      </defs>

      <!-- Side jacks aligned to vertical center (y=42) -->
      <rect x="0" y="36" width="4" height="12" rx="1" fill="#64748b" />
      <rect x="172" y="36" width="4" height="12" rx="1" fill="#64748b" />

      <!-- Horizontal Amp Head Chassis -->
      <rect x="4" y="4" width="168" height="76" rx="7" fill="url(#ampGrad-${slot.id})" stroke="#eab308" stroke-width="1.4" />
      <rect x="6" y="6" width="164" height="72" rx="5.5" fill="none" stroke="rgba(255,255,255,0.14)" stroke-width="0.8" />

      <!-- Markbass-inspired yellow-amber stripes (100% unbranded) -->
      <rect x="10" y="10.5" width="156" height="3" rx="1.2" fill="#facc15" />
      <rect x="10" y="32.5" width="136" height="2.4" rx="1" fill="#eab308" />

      <!-- Input jack on left -->
      <circle cx="17" cy="54" r="5.2" fill="#090a0c" stroke="#cbd5e1" stroke-width="1.5" />
      <circle cx="17" cy="54" r="2.2" fill="#020304" />

      <!-- Clean unbranded label + slot index -->
      <text x="14" y="26" fill="#ffffff" font-family="Inter, sans-serif" font-size="10" font-weight="800" letter-spacing="0.09em">AMP NAM</text>
      <text x="14" y="74" fill="rgba(255,255,255,0.52)" font-family="monospace" font-size="7.5">${slotTag}</text>

      <!-- 6 Preamp / EQ / Output Knobs -->
      ${knobSpecs.map((k) => renderKnob(k, '#fde047')).join('')}

      <!-- Right Pilot Jewel & Power Rocker Switch (NO footswitch) -->
      ${ledGlow}
      <circle cx="158" cy="24" r="3.6" fill="${ledFill}" stroke="rgba(0,0,0,0.65)" stroke-width="0.8" />
      <rect x="152" y="42" width="12" height="20" rx="2.5" fill="#090a0c" stroke="rgba(255,255,255,0.3)" stroke-width="0.9" />
      <rect x="154" y="${isActive ? 44 : 52}" width="8" height="8" rx="1.5" fill="${isActive ? '#facc15' : '#475569'}" />
    </svg>
  `;
}

export function renderCab410Svg(slot: SlotState, index: number, inParallel: boolean): string {
  const isActive = !slot.bypassed;
  const ledFill = isActive ? '#34d399' : '#262b33';
  const ledGlow = isActive ? '<circle cx="112" cy="12" r="6" fill="#34d399" opacity="0.3" />' : '';
  const slotTag = inParallel
    ? `${String(index + 1).padStart(2, '0')}·${slot.lane}`
    : String(index + 1).padStart(2, '0');

  const speakers = [
    { cx: 38, cy: 38 },
    { cx: 86, cy: 38 },
    { cx: 38, cy: 86 },
    { cx: 86, cy: 86 },
  ];

  return `
    <svg class="pedal-svg pedal-svg-cab" viewBox="0 0 124 124" width="124" height="124" aria-hidden="true">
      <defs>
        <linearGradient id="cabGrad-${slot.id}" x1="0%" y1="0%" x2="0%" y2="100%">
          <stop offset="0%" stop-color="#1b1d22" />
          <stop offset="100%" stop-color="#0c0d10" />
        </linearGradient>
        <radialGradient id="aluConeLarge" cx="40%" cy="35%" r="65%">
          <stop offset="0%" stop-color="#f8fafc" />
          <stop offset="55%" stop-color="#94a3b8" />
          <stop offset="100%" stop-color="#475569" />
        </radialGradient>
      </defs>

      <!-- Side jack connections aligned to vertical center (y=62) -->
      <rect x="0" y="56" width="4" height="12" rx="1" fill="#475569" />
      <rect x="120" y="56" width="4" height="12" rx="1" fill="#475569" />

      <!-- Square 4x10 Cabinet Box -->
      <rect x="4" y="4" width="116" height="116" rx="6" fill="url(#cabGrad-${slot.id})" stroke="#3f3f46" stroke-width="1.4" />

      <!-- Black Corner Protectors -->
      <path d="M 4 16 L 4 4 L 16 4 M 108 4 L 120 4 L 120 16 M 4 108 L 4 120 L 16 120 M 108 120 L 120 120 L 120 108" fill="none" stroke="#52525b" stroke-width="3" stroke-linecap="round" />

      <!-- Dark Perforated Grille -->
      <rect x="12" y="12" width="100" height="100" rx="4" fill="#08090b" stroke="rgba(255,255,255,0.12)" stroke-width="0.9" />

      <!-- 4x10 Metallic Aluminum Cone Speakers (100% unbranded, NO knobs, NO footswitch) -->
      ${speakers
        .map(
          (s) => `
        <circle cx="${s.cx}" cy="${s.cy}" r="20.5" fill="#111318" stroke="#27272a" stroke-width="1" />
        <circle cx="${s.cx}" cy="${s.cy}" r="18" fill="url(#aluConeLarge)" stroke="#334155" stroke-width="0.8" />
        <circle cx="${s.cx}" cy="${s.cy}" r="6.2" fill="#0b0d11" />
      `,
        )
        .join('')}

      <!-- Discrete top-right status LED & bottom-left slot tag -->
      ${ledGlow}
      <circle cx="112" cy="12" r="2.8" fill="${ledFill}" stroke="rgba(0,0,0,0.7)" stroke-width="0.7" />
      <text x="14" y="110" fill="rgba(255,255,255,0.4)" font-family="monospace" font-size="7.5">${slotTag}</text>
    </svg>
  `;
}

export function renderBassSynthSvg(slot: SlotState, index: number, inParallel: boolean): string {
  const isActive = !slot.bypassed;
  const ledFill = isActive ? '#ef4444' : '#262b33';
  const ledGlow = isActive ? '<circle cx="66" cy="83" r="6.5" fill="#ef4444" opacity="0.32" />' : '';
  const slotTag = inParallel
    ? `${String(index + 1).padStart(2, '0')}·${slot.lane}`
    : String(index + 1).padStart(2, '0');

  const sliderVals = [
    (slot.params.dry_level ?? 20) / 100,
    (slot.params.sub_level ?? 80) / 100,
    (slot.params.saw_level ?? 65) / 100,
    (slot.params.square_level ?? 35) / 100,
    (slot.params.cutoff_hz ?? 320) / 4000,
    (slot.params.resonance ?? 48) / 95,
    (slot.params.env_amount ?? 75) / 100,
    (slot.params.env_decay_ms ?? 260) / 1000,
  ];

  const sliders = sliderVals
    .map((v, i) => {
      const x = 19 + i * 13.4;
      const clamped = Math.max(0, Math.min(1, v));
      const capY = 48 - clamped * 26;
      return `
        <line x1="${x.toFixed(1)}" y1="20" x2="${x.toFixed(1)}" y2="50" stroke="rgba(255,255,255,0.28)" stroke-width="1.5" stroke-linecap="round" />
        <rect x="${(x - 3.2).toFixed(1)}" y="${capY.toFixed(1)}" width="6.4" height="3.6" rx="0.9" fill="#f8fafc" />
      `;
    })
    .join('');

  return `
    <svg class="pedal-svg pedal-svg-synth" viewBox="0 0 132 112" width="132" height="112" aria-hidden="true">
      <defs>
        <linearGradient id="synthGrad-${slot.id}" x1="0%" y1="0%" x2="0%" y2="100%">
          <stop offset="0%" stop-color="#ffffff" />
          <stop offset="100%" stop-color="#e2e8f0" />
        </linearGradient>
        <radialGradient id="stompGradSynth" cx="35%" cy="30%" r="70%">
          <stop offset="0%" stop-color="#94a3b8" />
          <stop offset="55%" stop-color="#334155" />
          <stop offset="100%" stop-color="#0f172a" />
        </radialGradient>
      </defs>

      <!-- Side jacks aligned to vertical center (y=56) -->
      <rect x="0" y="50" width="4" height="12" rx="1" fill="#64748b" />
      <rect x="128" y="50" width="4" height="12" rx="1" fill="#64748b" />

      <!-- Wider White EHX Bass Micro Synth Chassis -->
      <rect x="4" y="4" width="124" height="104" rx="9" fill="url(#synthGrad-${slot.id})" stroke="#f8fafc" stroke-width="1.3" />

      <!-- Black Upper Faceplate + Horizontal Row of White Vertical Sliders -->
      <rect x="10" y="10" width="112" height="46" rx="3.5" fill="#090b0f" stroke="#1e293b" stroke-width="1" />
      ${sliders}

      <!-- Green / Black Geometric Blocks Strip -->
      <rect x="12" y="60" width="20" height="7.5" rx="1" fill="#22c55e" />
      <rect x="34" y="60" width="20" height="7.5" rx="1" fill="#090b0f" />
      <rect x="56" y="60" width="20" height="7.5" rx="1" fill="#22c55e" />
      <rect x="78" y="60" width="20" height="7.5" rx="1" fill="#090b0f" />
      <rect x="100" y="60" width="20" height="7.5" rx="1" fill="#22c55e" />

      <text x="66" y="77" text-anchor="middle" fill="#0f172a" font-family="Inter, sans-serif" font-size="8.5" font-weight="800" letter-spacing="0.06em">BASS SYNTH</text>
      <text x="14" y="101" fill="rgba(15,23,42,0.6)" font-family="monospace" font-size="7.5">${slotTag}</text>

      <!-- Red LED & Central Footswitch -->
      ${ledGlow}
      <circle cx="66" cy="84" r="3.2" fill="${ledFill}" stroke="rgba(0,0,0,0.6)" stroke-width="0.8" />
      <circle cx="66" cy="96" r="9.5" fill="rgba(0,0,0,0.42)" />
      <circle cx="66" cy="96" r="8" fill="url(#stompGradSynth)" stroke="rgba(255,255,255,0.25)" stroke-width="0.9" />
    </svg>
  `;
}

export function renderPedalSvg(
  slot: SlotState,
  index: number,
  inParallel: boolean,
): string {
  if (slot.type === 'amp_nam') return renderAmpHeadSvg(slot, index, inParallel);
  if (slot.type === 'cab_ir') return renderCab410Svg(slot, index, inParallel);
  if (slot.type === 'synth') return renderBassSynthSvg(slot, index, inParallel);
  const pal = getPalette(slot);
  const gradId = `chassis-${slot.id}-${index}`;
  const isActive = !slot.bypassed;
  const ledFill = isActive ? pal.accent : '#262b33';
  const ledY = slot.type === 'oc5' ? 65 : 86;
  const ledGlow = isActive
    ? `<circle cx="44" cy="${ledY}" r="7" fill="${pal.accent}" opacity="0.28" />`
    : '';
  const slotTag = inParallel
    ? `${String(index + 1).padStart(2, '0')}·${slot.lane}`
    : String(index + 1).padStart(2, '0');

  const labelFill = pal.lightChassis ? '#1e293b' : '#f1f5f9';
  const idxFill = pal.lightChassis ? 'rgba(15,23,42,0.45)' : 'rgba(255,255,255,0.36)';
  const labelY = 77;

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
        <linearGradient id="knobGradAmber" x1="0%" y1="0%" x2="100%" y2="100%">
          <stop offset="0%" stop-color="#facc15" />
          <stop offset="100%" stop-color="#ca8a04" />
        </linearGradient>
        <radialGradient id="aluCone" cx="40%" cy="35%" r="65%">
          <stop offset="0%" stop-color="#f8fafc" />
          <stop offset="55%" stop-color="#94a3b8" />
          <stop offset="100%" stop-color="#475569" />
        </radialGradient>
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
          : `<text x="44" y="${labelY}" text-anchor="middle" fill="${labelFill}" font-family="Inter, sans-serif" font-size="9" font-weight="700" letter-spacing="0.06em">${pal.label}</text>`
      }
      <text x="14" y="117" fill="${idxFill}" font-family="monospace" font-size="7.5">${slotTag}</text>

      <!-- Status LED & Footswitch -->
      ${renderFootswitch(slot, ledFill, ledGlow)}
    </svg>
  `;
}
