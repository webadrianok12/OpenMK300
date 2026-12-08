#!/usr/bin/env python3
"""Read-only static inspector for deobfuscated app.bin and usb_hid_ota.bin (stdlib only)."""

from __future__ import annotations

import argparse
import json
from pathlib import Path
import re
import struct
import sys


PI32V2_IMM32_REGS = {
    0xFFC0: "r0",
    0xFFC1: "r1",
    0xFFC2: "r2",
    0xFFC3: "r3",
    0xFFC4: "r4",
    0xFFC5: "r5",
    0xFFC6: "r6",
    0xFFC7: "r7",
    0xFFC8: "r8",
    0xFFC9: "r9",
    0xFFCA: "r10",
    0xFFCB: "r11",
    0xFFCC: "r12",
    0xFFCD: "r13",
    0xFFCE: "r14",
    0xFFCF: "r15",
    0xFFE0: "r0(alt)",
    0xFFED: "ssp",
    0xFFEE: "usp",
    0xFFEF: "pc/spr",
}

CPU_ISA_PATTERNS = [
    ("pi32v2", r"pi32"),
    ("q32s", r"q32s"),
    ("riscv", r"riscv"),
    ("arm", r"\barm\b"),
    ("llvm", r"llvm"),
    ("gcc", r"gcc"),
    ("dv17", r"dv17"),
    ("wl82", r"wl82"),
    ("wl83", r"wl83"),
    ("ac792", r"ac792"),
    ("cpu0", r"cpu0"),
    ("cpu1", r"cpu1"),
    ("core0", r"core0"),
    ("core1", r"core1"),
    ("smp", r"\bsmp\b"),
    ("fpu", r"\bfpu\b|fpu_"),
    ("simd", r"simd"),
    ("fft", r"\bfft\b|dbg_fft"),
    ("dsp", r"\bdsp\b"),
    ("spr_regs", r"\breti\b|\brets\b|\bssp\b|\busp\b"),
    ("cache_mmu", r"l1[id] ram|l2[id] ram|icache|rocache|sfc[01]? mmu"),
    ("sdk_tag", r"-\$[0-9a-f]{6,}|setup_arch|branch \[wifi_video"),
]

AUDIO_PATTERNS = [
    ("es8388", r"es8388"),
    ("es8311", r"es8311"),
    ("ak4x", r"ak4[0-9]"),
    ("cs42x", r"cs42[0-9]"),
    ("wm89x", r"wm89[0-9]"),
    ("tlv320", r"tlv320"),
    ("pcm", r"\bpcm[0-9]*\b"),
    ("iis", r"\biis\b"),
    ("i2s", r"\bi2s\b"),
    ("alink_alnk", r"alink|alnk"),
    ("tdm", r"\btdm\b|dbg_tdm"),
    ("plnk", r"plnk"),
    ("audio_dac", r"audio_dac"),
    ("audio_adc", r"audio_adc"),
    ("hadc", r"hadc"),
    ("anc", r"dbg_anc|\banc\b"),
    ("eq_src", r"dbg_eq|dbg_src"),
    ("usb_audio", r"usb_audio"),
    ("sbc_decoder", r"sbc_dec"),
    ("44100_str", r"44100"),
    ("48000_str", r"48000"),
    ("sample_rate", r"sample.?rate"),
]

LCD_PATTERNS = [
    ("ili9x", r"ili9"),
    ("st77x", r"st77"),
    ("gc9x", r"gc9"),
    ("rm6x", r"rm6"),
    ("nt35x", r"nt35"),
    ("hx83x", r"hx83"),
    ("lcd", r"\blcd\b"),
    ("spi_lcd", r"spi_lcd"),
    ("rgb", r"\brgb\b"),
    ("mipi", r"mipi"),
    ("lvgl", r"lvgl"),
    ("jlvg", r"jlvg"),
    ("imd_imb", r"tzasc_im[bd]|dbg_imb"),
    ("pap", r"\bpap\b|dbg_pap"),
    ("dma2d", r"dma2d"),
    ("gpu", r"\bgpu\b|gpu_clk|gpu sem"),
    ("resolution", r"480x320|320x240|320x480|240x320"),
]

CTRL_PATTERNS = [
    ("uart", r"uart[0-4]?"),
    ("midi", r"\bmidi\b|midi_route|sinco-midi"),
    ("bt_ble", r"btstack|btctrler|dbg_bt|dbg_ble"),
    ("gpadc", r"gpadc"),
    ("key", r"\bkey\b|key:%x"),
    ("led_ledc", r"\bled\b|ledc"),
    ("pwm", r"\bpwm\b"),
    ("ws2812", r"ws2812"),
    ("rotary_enc", r"rotary|encoder"),
    ("pedal", r"\bpedal"),
    ("norflash", r"norflash|dbg_flash_spi"),
    ("spi", r"dbg_spi[0-3]"),
    ("iic", r"dbg_iic[12]"),
    ("sdram", r"\bsdram\b"),
    ("nam_a2lite", r"\[nam\]|a2-lite|amp_nam"),
    ("ir", r"\bir\b|impulse"),
]


def extract_ascii(data: bytes, min_len: int = 4) -> list[tuple[int, str]]:
    rx = re.compile(rb"[\x20-\x7e]{" + str(min_len).encode() + rb",}")
    return [(m.start(), m.group().decode("ascii")) for m in rx.finditer(data)]


def scan_pi32v2_imm32(buf: bytes, limit: int = 4096) -> list[dict]:
    head = buf[:limit]
    hits: list[dict] = []
    for i in range(0, len(head) - 6, 2):
        op = head[i] | (head[i + 1] << 8)
        if 0xFFC0 <= op <= 0xFFEF:
            imm32 = struct.unpack_from("<I", head, i + 2)[0]
            hits.append(
                {
                    "offset": f"0x{i:04x}",
                    "opcode": f"0x{op:04x}",
                    "reg": PI32V2_IMM32_REGS.get(op, f"0x{op:04x}"),
                    "imm32": f"0x{imm32:08x}",
                }
            )
    return hits


def scan_patterns(
    strs: list[tuple[int, str]], patterns: list[tuple[str, str]]
) -> dict[str, list[dict]]:
    out: dict[str, list[dict]] = {}
    for label, pat in patterns:
        rx = re.compile(pat, re.IGNORECASE)
        out[label] = [
            {"offset": f"0x{off:06x}", "text": text}
            for off, text in strs
            if rx.search(text)
        ]
    return out


def extract_source_paths(strs: list[tuple[int, str]]) -> list[dict]:
    paths: list[dict] = []
    for off, text in strs:
        if re.search(r"\.[ch](?:\b|[^a-zA-Z0-9_])", text) and (
            "/" in text or "\\" in text or re.search(r"[a-zA-Z0-9_]+\.[ch]$", text)
        ):
            paths.append({"offset": f"0x{off:06x}", "path": text})
    return paths


def scan_u32_constants(data: bytes, value: int) -> list[dict]:
    pat = struct.pack("<I", value)
    hits: list[dict] = []
    pos = 0
    while True:
        idx = data.find(pat, pos)
        if idx == -1:
            break
        prev_op = None
        if idx >= 2:
            w = data[idx - 2] | (data[idx - 1] << 8)
            if 0xFFC0 <= w <= 0xFFEF:
                prev_op = f"0x{w:04x} ({PI32V2_IMM32_REGS.get(w, 'imm32')})"
        hits.append(
            {
                "offset": f"0x{idx:06x}",
                "pi32v2_imm32_prefix": prev_op,
                "context_hex": data[max(0, idx - 8) : idx + 12].hex(" "),
            }
        )
        pos = idx + 1
    return hits


def extract_dbg_table(data: bytes, start: int = 0x108DDC, end: int = 0x109240) -> list[dict]:
    if len(data) < start:
        return []
    chunk = data[start : min(len(data), end)]
    return [
        {"offset": f"0x{start + m.start():06x}", "symbol": m.group().decode("ascii")}
        for m in re.finditer(rb"(?:DBG|TZASC)_[A-Z0-9_]+", chunk)
    ]


def scan_pins_and_ports(strs: list[tuple[int, str]]) -> dict:
    io_ports = [
        {"offset": f"0x{o:06x}", "text": s}
        for o, s in strs
        if re.search(r"IO_PORT[A-H]", s, re.IGNORECASE)
    ]
    short_pins = [
        {"offset": f"0x{o:06x}", "text": s}
        for o, s in strs
        if re.search(r"\bP[A-H][0-9]{1,2}\b", s)
    ]
    uart_misc = [
        {"offset": f"0x{o:06x}", "text": s}
        for o, s in strs
        if re.search(r"soff_port_sel|uart_user|uart[0-4]|\buart\b", s, re.IGNORECASE)
    ]
    return {
        "io_port_macros": io_ports,
        "port_pin_tokens": short_pins,
        "uart_and_port_sel": uart_misc,
    }


def main() -> int:
    parser = argparse.ArgumentParser(
        description="Read-only static inspector for app.bin and usb_hid_ota.bin"
    )
    parser.add_argument(
        "--app",
        default="out/hw01b_unpacked/flash/app.bin",
        help="Path to deobfuscated app.bin",
    )
    parser.add_argument(
        "--ota",
        default="out/hw01b_unpacked/usb_hid_ota.bin",
        help="Path to decompressed usb_hid_ota.bin",
    )
    parser.add_argument(
        "--json-out",
        default="out/hw01b_unpacked/appbin_clues.json",
        help="Path for JSON summary output",
    )
    args = parser.parse_args()

    app_path = Path(args.app)
    ota_path = Path(args.ota)
    if not app_path.is_file() or not ota_path.is_file():
        print("ERRO: app.bin ou usb_hid_ota.bin nao encontrado.", file=sys.stderr)
        return 1

    app = app_path.read_bytes()
    ota = ota_path.read_bytes()

    app_strs = extract_ascii(app, min_len=4)
    ota_strs = extract_ascii(ota, min_len=4)

    app_imm32 = scan_pi32v2_imm32(app, 4096)
    ota_imm32 = scan_pi32v2_imm32(ota, 4096)

    cpu_hits = scan_patterns(app_strs, CPU_ISA_PATTERNS)
    audio_hits = scan_patterns(app_strs, AUDIO_PATTERNS)
    lcd_hits = scan_patterns(app_strs, LCD_PATTERNS)
    ctrl_hits = scan_patterns(app_strs, CTRL_PATTERNS)

    app_sources = extract_source_paths(app_strs)
    ota_sources = extract_source_paths(ota_strs)
    tasks = [
        {"offset": f"0x{o:06x}", "text": s}
        for o, s in app_strs
        if "task" in s.lower()
    ]

    rate_48k = scan_u32_constants(app, 48000)
    rate_44k = scan_u32_constants(app, 44100)
    dbg_table = extract_dbg_table(app)
    pins = scan_pins_and_ports(app_strs)

    report = {
        "inputs": {
            "app_bin": {"path": str(app_path), "size": len(app), "head64_hex": app[:64].hex(" ")},
            "usb_hid_ota_bin": {"path": str(ota_path), "size": len(ota), "head64_hex": ota[:64].hex(" ")},
        },
        "isa_pi32v2": {
            "app_imm32_4kb_count": len(app_imm32),
            "app_imm32_first12": app_imm32[:12],
            "ota_imm32_4kb_count": len(ota_imm32),
            "ota_imm32_first12": ota_imm32[:12],
            "cpu_isa_hits": cpu_hits,
        },
        "drivers": {
            "audio": audio_hits,
            "lcd": lcd_hits,
            "controls": ctrl_hits,
            "u32_48000_hits": rate_48k,
            "u32_44100_hits": rate_44k,
            "wl83_dbg_table": dbg_table,
        },
        "sources_and_tasks": {
            "app_source_paths": app_sources,
            "ota_source_paths": ota_sources,
            "rtos_tasks": tasks,
        },
        "pins_and_board": pins,
    }

    json_out = Path(args.json_out)
    json_out.parent.mkdir(parents=True, exist_ok=True)
    json_out.write_text(json.dumps(report, indent=2, ensure_ascii=False) + "\n", encoding="utf-8")

    print("=== INSPECT APPBIN & OTA REPORT ===")
    print(f"app.bin: {len(app)} B | head64: {app[:64].hex(' ')}")
    print(f"usb_hid_ota.bin: {len(ota)} B | head64: {ota[:64].hex(' ')}")
    print(f"pi32v2 48-bit imm32 loads in first 4KB: app.bin={len(app_imm32)}, usb_hid_ota.bin={len(ota_imm32)}")
    print("  app.bin first 6 imm32:", app_imm32[:6])
    print("  ota.bin first 6 imm32:", ota_imm32[:6])

    print("\n--- CPU / ISA / Dual-Core / FPU Hits ---")
    for k, items in cpu_hits.items():
        if items:
            sample = ", ".join(f"{it['offset']}:{it['text']!r}" for it in items[:4])
            print(f"  {k:12s} ({len(items):2d}x): {sample}")

    print("\n--- Audio / Codec / Sample Rate ---")
    for k, items in audio_hits.items():
        if items:
            sample = ", ".join(f"{it['offset']}:{it['text']!r}" for it in items[:4])
            print(f"  {k:12s} ({len(items):2d}x): {sample}")
    print(f"  u32(48000) binary hits ({len(rate_48k)}x): {[h['offset'] for h in rate_48k]}")
    print(f"  u32(44100) binary hits ({len(rate_44k)}x): {[h['offset'] for h in rate_44k]}")

    print("\n--- LCD / Display / GPU ---")
    for k, items in lcd_hits.items():
        if items:
            sample = ", ".join(f"{it['offset']}:{it['text']!r}" for it in items[:4])
            print(f"  {k:12s} ({len(items):2d}x): {sample}")

    print("\n--- Source Paths & Tasks ---")
    print(f"  app.bin *.c/*.h paths: {len(app_sources)} | ota.bin *.c/*.h paths: {len(ota_sources)} | RTOS task strings: {len(tasks)}")
    print(f"  WL83 DBG_/TZASC_ table symbols: {len(dbg_table)}")
    print(f"  Pins/Ports: IO_PORT*={len(pins['io_port_macros'])}, P[A-H]n={len(pins['port_pin_tokens'])}, uart/port_sel={len(pins['uart_and_port_sel'])}")
    print(f"JSON summary written to: {json_out}")
    return 0


if __name__ == "__main__":
    raise SystemExit(main())
