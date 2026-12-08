#!/usr/bin/env python3
"""Conversor offline de modelos .nam (Tone3000 JSON) para .mknam e header C99.

Valida o orcamento de CPU/RAM do SoC AC792N (Lite / Feather / Nano):
  - WaveNet: num_layers <= 16, channels <= 8, kernel_size <= 3,
             max_dilation * (kernel_size - 1) < 256, weights <= 16384
  - LSTM:    num_layers <= 2, hidden_size <= 24, weights <= 16384
"""
import argparse
import json
import math
import struct
import sys
from pathlib import Path
from typing import Dict, List, Tuple

MAX_WEIGHTS = 16384
WN_MAX_LAYERS = 16
WN_MAX_CHANNELS = 8
WN_MAX_KERNEL = 3
WN_RING_LEN = 256
LSTM_MAX_LAYERS = 2
LSTM_MAX_HIDDEN = 24

MKNAM_MAGIC = b"MKNM"
MKNAM_VERSION = 1
ARCH_WAVENET = 1
ARCH_LSTM = 2


def parse_wavenet(data: Dict) -> Tuple[int, int, int, int, List[int], List[float]]:
    cfg = data.get("config", {})
    layers_cfg = cfg.get("layers", [])
    raw_weights = data.get("weights", [])
    if not layers_cfg:
        raise ValueError("WaveNet sem grupos em config.layers")
    if len(layers_cfg) > 1:
        raise ValueError(
            f"Modelo WaveNet com {len(layers_cfg)} grupos excede o perfil Lite/Nano "
            "(suportado: 1 grupo uniforme de camadas dilatadas)."
        )

    grp = layers_cfg[0]
    channels = int(grp.get("channels", 0))
    kernel_size = int(grp.get("kernel_size", 0))
    dilations = [int(d) for d in grp.get("dilations", [])]
    gated = 1 if grp.get("gated", False) else 0
    head_size = int(grp.get("head_size", 1))
    num_layers = len(dilations)

    if num_layers == 0 or num_layers > WN_MAX_LAYERS:
        raise ValueError(f"WaveNet num_layers={num_layers} fora do limite AC792N (1..{WN_MAX_LAYERS})")
    if channels == 0 or channels > WN_MAX_CHANNELS:
        raise ValueError(
            f"WaveNet channels={channels} excede o orcamento Lite/Nano AC792N (max {WN_MAX_CHANNELS}). "
            "Modelos Standard (16+ canais) nao cabem em tempo real no MK-300."
        )
    if kernel_size == 0 or kernel_size > WN_MAX_KERNEL:
        raise ValueError(f"WaveNet kernel_size={kernel_size} excede o limite (max {WN_MAX_KERNEL})")
    if head_size != 1:
        raise ValueError(f"WaveNet head_size={head_size} nao suportado no perfil Lite (esperado 1)")

    for d in dilations:
        if d <= 0 or d * (kernel_size - 1) >= WN_RING_LEN:
            raise ValueError(f"WaveNet dilation={d} excede buffer circular ({WN_RING_LEN})")

    if len(raw_weights) > MAX_WEIGHTS:
        raise ValueError(f"Total de pesos ({len(raw_weights)}) excede limite de 64 KB ({MAX_WEIGHTS} floats)")

    return num_layers, channels, kernel_size, gated, dilations, [float(w) for w in raw_weights]


def parse_lstm(data: Dict) -> Tuple[int, int, List[float]]:
    cfg = data.get("config", {})
    num_layers = int(cfg.get("num_layers", 0))
    hidden_size = int(cfg.get("hidden_size", 0))
    input_size = int(cfg.get("input_size", 1))
    raw_weights = [float(w) for w in data.get("weights", [])]

    if input_size != 1:
        raise ValueError(f"LSTM input_size={input_size} nao suportado (esperado 1)")
    if num_layers == 0 or num_layers > LSTM_MAX_LAYERS:
        raise ValueError(f"LSTM num_layers={num_layers} excede limite AC792N (1..{LSTM_MAX_LAYERS})")
    if hidden_size == 0 or hidden_size > LSTM_MAX_HIDDEN:
        raise ValueError(
            f"LSTM hidden_size={hidden_size} excede orcamento Lite/Nano AC792N (max {LSTM_MAX_HIDDEN})."
        )
    if len(raw_weights) > MAX_WEIGHTS:
        raise ValueError(f"Total de pesos ({len(raw_weights)}) excede limite ({MAX_WEIGHTS} floats)")

    return num_layers, hidden_size, raw_weights


def write_mknam(
    out_path: Path,
    arch: int,
    num_layers: int,
    ch_or_hid: int,
    kernel_size: int,
    gated: int,
    dilations: List[int],
    weights: List[float],
) -> None:
    out_path.parent.mkdir(parents=True, exist_ok=True)
    header = struct.pack(
        "<4sIIIIIII",
        MKNAM_MAGIC,
        MKNAM_VERSION,
        arch,
        48000,
        num_layers,
        ch_or_hid,
        kernel_size,
        len(weights),
    )
    with out_path.open("wb") as f:
        f.write(header)
        if arch == ARCH_WAVENET:
            f.write(struct.pack("<I", gated))
            for d in dilations:
                f.write(struct.pack("<I", d))
        f.write(struct.pack(f"<{len(weights)}f", *weights))


def write_c_header(
    out_path: Path,
    guard: str,
    prefix: str,
    num_layers: int,
    channels: int,
    kernel_size: int,
    gated: int,
    dilations: List[int],
    weights: List[float],
) -> None:
    out_path.parent.mkdir(parents=True, exist_ok=True)
    lines = [
        f"#ifndef {guard}",
        f"#define {guard}",
        "",
        "#include \"dsp_types.h\"",
        "",
        f"#define {prefix}_NUM_LAYERS {num_layers}u",
        f"#define {prefix}_CHANNELS {channels}u",
        f"#define {prefix}_KERNEL_SIZE {kernel_size}u",
        f"#define {prefix}_GATED {gated}u",
        f"#define {prefix}_NUM_WEIGHTS {len(weights)}u",
        "",
        f"static const uint32_t k_dsp_nam_ref_dilations[{num_layers}] = {{",
        "    " + ", ".join(f"{d}u" for d in dilations),
        "};",
        "",
        f"static const float k_dsp_nam_ref_weights[{len(weights)}] = {{",
    ]
    for i in range(0, len(weights), 8):
        chunk = ", ".join(f"{w:.7f}f" for w in weights[i : i + 8])
        comma = "," if i + 8 < len(weights) else ""
        lines.append(f"    {chunk}{comma}")
    lines.extend(["};", "", f"#endif /* {guard} */", ""])
    out_path.write_text("\n".join(lines), encoding="utf-8")


def build_reference_bass_drive() -> Tuple[int, int, int, int, List[int], List[float]]:
    """Gera modelo WaveNet Lite (4 canais, 6 camadas) de preamp/drive de baixo."""
    channels = 4
    kernel_size = 3
    gated = 0
    dilations = [1, 2, 4, 8, 16, 32]
    num_layers = len(dilations)
    weights: List[float] = []

    # Input rechannel (1 -> C): distribui ganho de entrada em 4 canais com polaridades mistas
    weights.extend([0.95, -0.75, 0.55, -0.35])

    for l_idx, _d in enumerate(dilations):
        # Dilated Conv [K x C -> C]: filtro suave + acoplamento entre canais
        for tap in range(kernel_size):
            for oc in range(channels):
                for ic in range(channels):
                    if tap == kernel_size - 1 and oc == ic:
                        w = 0.28 * (1.0 - 0.08 * l_idx)
                    elif tap == kernel_size - 2 and oc == ic:
                        w = 0.14
                    elif oc != ic and tap == kernel_size - 1:
                        w = 0.06 * (1.0 if ((oc + ic + l_idx) % 2 == 0) else -1.0)
                    else:
                        w = 0.02 * math.sin((tap + 1) * (oc + 1) * (ic + 1) + l_idx)
                    weights.append(w)

        # Conv bias = 0.0 (garante zero DC offset em silencio)
        weights.extend([0.0] * channels)

        # Condition 1x1 (1 -> C): injeta sinal direto nas camadas para punch e definicao
        for oc in range(channels):
            weights.append(0.32 * (1.0 if oc % 2 == 0 else -0.85))

        # Residual 1x1 (C -> C)
        for oc in range(channels):
            for ic in range(channels):
                weights.append(0.18 if oc == ic else -0.03)
        weights.extend([0.0] * channels)  # residual bias = 0.0

        # Skip projection (C -> 1): soma harmonicos pares e impares para timbre valvulado
        weights.extend([0.22, -0.18, 0.15, -0.12])
        weights.append(0.0)  # skip bias = 0.0

    # Head scale + bias
    weights.append(0.85)
    weights.append(0.0)
    return num_layers, channels, kernel_size, gated, dilations, weights


def main() -> int:
    parser = argparse.ArgumentParser(description="Conversor .nam (Tone3000) -> .mknam / C99 header")
    parser.add_argument("input", nargs="?", help="Arquivo .nam JSON de entrada")
    parser.add_argument("--out-bin", help="Caminho de saida .mknam")
    parser.add_argument("--out-header", help="Caminho de saida .h")
    parser.add_argument("--generate-ref", action="store_true", help="Gera modelo de referencia bass drive")
    args = parser.parse_args()

    if args.generate_ref:
        nl, ch, ks, gated, dil, w = build_reference_bass_drive()
        hdr_path = Path(args.out_header or "core-dsp/include/dsp_nam_ref_model.h")
        bin_path = Path(args.out_bin or "out/bass_drive_ref.mknam")
        write_c_header(
            hdr_path,
            "DSP_NAM_REF_MODEL_H",
            "DSP_NAM_REF",
            nl,
            ch,
            ks,
            gated,
            dil,
            w,
        )
        write_mknam(bin_path, ARCH_WAVENET, nl, ch, ks, gated, dil, w)
        print(f"Modelo de referencia gerado: {hdr_path} ({len(w)} weights) e {bin_path}")
        return 0

    if not args.input:
        parser.error("Informe o arquivo .nam de entrada ou use --generate-ref")

    in_path = Path(args.input)
    data = json.loads(in_path.read_text(encoding="utf-8"))
    sr = int(data.get("sample_rate", 48000))
    if sr != 48000:
        print(f"ERRO: sample_rate={sr} (esperado 48000 Hz)", file=sys.stderr)
        return 1

    arch_str = data.get("architecture", "")
    try:
        if arch_str == "WaveNet":
            nl, ch, ks, gated, dil, w = parse_wavenet(data)
            arch = ARCH_WAVENET
        elif arch_str == "LSTM":
            nl, ch, w = parse_lstm(data)
            arch = ARCH_LSTM
            ks = 1
            gated = 0
            dil = []
        else:
            raise ValueError(f"Arquitetura '{arch_str}' nao suportada (use WaveNet ou LSTM Lite/Nano)")
    except ValueError as exc:
        print(f"REJEITADO ({in_path.name}): {exc}", file=sys.stderr)
        return 1

    out_bin = Path(args.out_bin) if args.out_bin else in_path.with_suffix(".mknam")
    write_mknam(out_bin, arch, nl, ch, ks, gated, dil, w)
    if args.out_header:
        write_c_header(
            Path(args.out_header),
            "DSP_NAM_CUSTOM_MODEL_H",
            "DSP_NAM_CUSTOM",
            nl,
            ch,
            ks,
            gated,
            dil,
            w,
        )
    print(f"OK: {in_path.name} -> {out_bin} (arch={arch_str}, layers={nl}, ch/hid={ch}, weights={len(w)})")
    return 0


if __name__ == "__main__":
    sys.exit(main())
