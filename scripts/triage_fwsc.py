#!/usr/bin/env python3
"""Read-only firmware triage script for M-VAVE MK-300 .fwsc files (stdlib only)."""

from __future__ import annotations

import argparse
from collections import Counter
import hashlib
import math
from pathlib import Path
import re
import shutil
import subprocess
import sys


BLOCK_SIZE = 4096
REGION_SIZE = 128 * 1024

KEYWORDS = [
    # JieLi / vendor / RTOS
    "AC79",
    "WL82",
    "JLUFW",
    "JLUB",
    "JL_",
    "JL",
    "Jieli",
    "pi32",
    "FreeRTOS",
    "uC/OS",
    "sdk",
    "M-VAVE",
    "MK-300",
    "MK300",
    "Cuvave",
    "Sinco",
    # Hardware / Boot / OTA
    "SDRAM",
    "LZ4",
    "OTA",
    "LOADER",
    "USB",
    "FLASH",
    # ARM / other SoCs
    "STM32",
    "Cortex",
    "NXP",
    "ESP32",
    "SHARC",
    "DSP",
    "ARM",
    "RISC",
    # Effects / UI / audio
    "NAM",
    "OCTAVE",
    "COMP",
    "GATE",
    "REVERB",
    "DELAY",
    "AMP",
    "CAB",
    "MOD",
    "WAH",
    "DIST",
    "OVERDRIVE",
    "CHORUS",
    "FLANGER",
    "PHASER",
    "TREMOLO",
    "PRESET",
    "TUNER",
    "BYPASS",
    "PITCH",
    "BASS",
    "GUITAR",
    "MENU",
    "MIDI",
]

MAGIC_SIGNATURES: list[tuple[str, bytes]] = [
    ("ELF", b"\x7fELF"),
    ("gzip (deflate)", b"\x1f\x8b\x08"),
    ("gzip (2-byte)", b"\x1f\x8b"),
    ("ZIP (PK\\x03\\x04)", b"PK\x03\x04"),
    ("LZMA (5d 00 00 80 00)", b"\x5d\x00\x00\x80\x00"),
    ("LZMA (3-byte 5d 00 00)", b"\x5d\x00\x00"),
    ("XZ", b"\xfd\x37\x7a\x58\x5a\x00"),
    ("Zstd", b"\x28\xb5\x2f\xfd"),
    ("bzip2", b"BZh"),
    ("SquashFS LE (hsqs)", b"hsqs"),
    ("SquashFS BE (sqsh)", b"sqsh"),
    ("JieLi JLUFW", b"JLUFW"),
    ("JieLi JLUB", b"JLUB"),
    ("JieLi SDFILE", b"SDFILE"),
    ("JieLi UFW", b"UFW"),
]


def discover_fwsc(explicit_path: str | None) -> Path:
    if explicit_path:
        p = Path(explicit_path)
        if not p.is_file():
            raise FileNotFoundError(f"Arquivo nao encontrado: {p}")
        return p

    dump_dir = Path("firmware_dump")
    if not dump_dir.is_dir():
        raise FileNotFoundError("Diretorio firmware_dump/ nao encontrado.")

    candidates = sorted(
        p
        for p in dump_dir.iterdir()
        if p.is_file()
        and p.name != ".gitkeep"
        and ":Zone.Identifier" not in p.name
        and p.suffix.lower() == ".fwsc"
    )
    if not candidates:
        raise FileNotFoundError("Nenhum arquivo *.fwsc encontrado em firmware_dump/.")
    return candidates[0]


def format_hexdump(data: bytes, base_offset: int) -> list[str]:
    lines: list[str] = []
    for rel in range(0, len(data), 16):
        chunk = data[rel : rel + 16]
        hex_left = " ".join(f"{b:02x}" for b in chunk[:8])
        hex_right = " ".join(f"{b:02x}" for b in chunk[8:])
        hex_part = f"{hex_left:<23}  {hex_right:<23}"
        ascii_part = "".join(chr(b) if 0x20 <= b <= 0x7E else "." for b in chunk)
        lines.append(f"{base_offset + rel:08x}: {hex_part}  |{ascii_part}|")
    return lines


def shannon_entropy(chunk: bytes) -> float:
    if not chunk:
        return 0.0
    n = len(chunk)
    counts = Counter(chunk)
    ent = 0.0
    for c in counts.values():
        p = c / n
        ent -= p * math.log2(p)
    return ent


def analyze_entropy(data: bytes) -> dict:
    blocks = []
    for off in range(0, len(data), BLOCK_SIZE):
        chunk = data[off : off + BLOCK_SIZE]
        blocks.append((off, len(chunk), shannon_entropy(chunk)))

    full_blocks = [b for b in blocks if b[1] == BLOCK_SIZE]
    partial_blocks = [b for b in blocks if b[1] != BLOCK_SIZE]
    entropies = [b[2] for b in blocks]

    min_block = min(blocks, key=lambda b: b[2])
    max_block = max(blocks, key=lambda b: b[2])
    below_70 = [b for b in blocks if b[2] < 7.0]
    mid_70_78 = [b for b in blocks if 7.0 <= b[2] <= 7.8]
    above_78 = [b for b in blocks if b[2] > 7.8]

    regions = []
    for reg_start in range(0, len(data), REGION_SIZE):
        reg_end = min(reg_start + REGION_SIZE, len(data)) - 1
        reg_blocks = [b for b in blocks if reg_start <= b[0] <= reg_end]
        reg_ents = [b[2] for b in reg_blocks]
        regions.append(
            {
                "start": reg_start,
                "end": reg_end,
                "count": len(reg_blocks),
                "min": min(reg_ents),
                "avg": sum(reg_ents) / len(reg_ents),
                "max": max(reg_ents),
            }
        )

    return {
        "total_blocks": len(blocks),
        "full_blocks": len(full_blocks),
        "partial_blocks": partial_blocks,
        "min": min_block,
        "avg": sum(entropies) / len(entropies),
        "max": max_block,
        "below_70": below_70,
        "mid_70_78_count": len(mid_70_78),
        "above_78_count": len(above_78),
        "regions": regions,
    }


def extract_ascii_strings(data: bytes, min_len: int = 5) -> list[tuple[int, str]]:
    pattern = re.compile(rb"[\x20-\x7e]{" + str(min_len).encode() + rb",}")
    return [(m.start(), m.group().decode("ascii")) for m in pattern.finditer(data)]


def extract_utf16le_strings(data: bytes, min_len: int = 5) -> list[tuple[int, str]]:
    pattern = re.compile(rb"(?:[\x20-\x7e]\x00){" + str(min_len).encode() + rb",}")
    results: list[tuple[int, str]] = []
    for m in pattern.finditer(data):
        text = m.group().decode("utf-16le", errors="ignore")
        results.append((m.start(), text))
    return results


def search_keywords(
    ascii_strs: list[tuple[int, str]], utf16_strs: list[tuple[int, str]]
) -> dict[str, list[tuple[str, int, str]]]:
    matches: dict[str, list[tuple[str, int, str]]] = {kw: [] for kw in KEYWORDS}
    for enc, items in (("ASCII", ascii_strs), ("UTF-16LE", utf16_strs)):
        for off, text in items:
            low = text.lower()
            for kw in KEYWORDS:
                if kw.lower() in low:
                    matches[kw].append((enc, off, text))
    return matches


def find_magic_bytes(data: bytes) -> list[dict]:
    results = []
    for name, sig in MAGIC_SIGNATURES:
        offsets: list[int] = []
        pos = 0
        while True:
            idx = data.find(sig, pos)
            if idx == -1:
                break
            offsets.append(idx)
            pos = idx + 1
        results.append({"name": name, "sig_hex": sig.hex(" "), "offsets": offsets})
    return results


def find_header_repeats(header: bytes, min_len: int = 16) -> list[dict]:
    seen: dict[bytes, list[int]] = {}
    n = len(header)
    for i in range(0, max(0, n - min_len + 1)):
        seq = header[i : i + min_len]
        seen.setdefault(seq, []).append(i)
    repeats = []
    reported: set[bytes] = set()
    for seq, offs in seen.items():
        if len(offs) >= 2 and seq not in reported:
            # Skip slices that are strictly shifted +1 from an already captured repeat
            if any(seq in prev for prev in reported):
                continue
            # Expand to maximal repeated length between the first two offsets
            o0, o1 = offs[0], offs[1]
            ext = min_len
            while o1 + ext < n and header[o0 + ext] == header[o1 + ext]:
                ext += 1
            full_seq = header[o0 : o0 + ext]
            full_offs: list[int] = []
            pos = 0
            while True:
                idx = header.find(full_seq, pos)
                if idx == -1:
                    break
                full_offs.append(idx)
                pos = idx + 1
            reported.add(full_seq)
            repeats.append(
                {
                    "length": ext,
                    "offsets": full_offs,
                    "hex": full_seq.hex(" "),
                }
            )
    return repeats


def rank_informative_strings(
    ascii_strs: list[tuple[int, str]],
    utf16_strs: list[tuple[int, str]],
    file_size: int,
    limit: int = 25,
) -> list[dict]:
    entries: list[dict] = []
    kw_lower = [k.lower() for k in KEYWORDS]
    for enc, items in (("ASCII", ascii_strs), ("UTF-16LE", utf16_strs)):
        for off, text in items:
            matched_kws = [KEYWORDS[i] for i, kl in enumerate(kw_lower) if kl in text.lower()]
            in_header = off < 512
            in_trailer = off >= max(0, file_size - 128)
            clean_chars = sum(ch.isalnum() or ch in " _-./:\\[]" for ch in text)
            clean_ratio = clean_chars / len(text)
            weird_chars = sum(ch in "`{}~$^|<>;" for ch in text)
            score = len(text) * 2.0 + clean_ratio * 10.0 - weird_chars * 12.0
            if in_trailer or in_header:
                score += 100.0
            if matched_kws:
                # Longer keyword matches (e.g., JLUFW, AC79, SDRAM, Jieli) are far less likely to be random
                max_kw = max(len(k) for k in matched_kws)
                score += (max_kw * 8.0) if max_kw >= 3 else 5.0
            if enc == "UTF-16LE":
                score += 20.0
            entries.append(
                {
                    "score": score,
                    "offset": off,
                    "encoding": enc,
                    "length": len(text),
                    "text": text,
                    "keywords": matched_kws,
                    "region": "trailer" if in_trailer else ("header" if in_header else "body"),
                }
            )
    entries.sort(key=lambda e: (-e["score"], -e["length"], e["offset"]))
    return entries[:limit]


def run_binwalk(path: Path) -> str | None:
    binwalk_bin = shutil.which("binwalk")
    if not binwalk_bin:
        return None
    try:
        proc = subprocess.run(
            [binwalk_bin, str(path)],
            capture_output=True,
            text=True,
            timeout=30,
            check=False,
        )
        out = proc.stdout.strip()
        err = proc.stderr.strip()
        return f"exit={proc.returncode}\n{out}\n{err}".strip()
    except Exception as exc:  # pragma: no cover
        return f"Erro ao executar binwalk: {exc}"


def main() -> int:
    parser = argparse.ArgumentParser(description="Triagem read-only de firmware .fwsc")
    parser.add_argument("fw_path", nargs="?", help="Caminho para o arquivo .fwsc")
    args = parser.parse_args()

    try:
        fw_path = discover_fwsc(args.fw_path)
    except FileNotFoundError as exc:
        print(f"ERRO: {exc}", file=sys.stderr)
        return 1

    data = fw_path.read_bytes()
    size = len(data)
    sha256 = hashlib.sha256(data).hexdigest()

    print("=== TRIAGEM READ-ONLY .FWSC ===")
    print(f"Arquivo: {fw_path}")
    print(f"Tamanho: {size} bytes ({size / 1024:.2f} KiB / {size / (1024 * 1024):.4f} MiB)")
    print(f"SHA-256: {sha256}")
    print(f"Primeiros 64 bytes (hex): {data[:64].hex(' ')}")
    print()

    print("=== HEXDUMP: PRIMEIROS 512 BYTES (0x00000000 - 0x000001ff) ===")
    for line in format_hexdump(data[:512], 0):
        print(line)
    print()

    tail_start = max(0, size - 128)
    print(f"=== HEXDUMP: ULTIMOS 128 BYTES (0x{tail_start:08x} - 0x{size - 1:08x}) ===")
    for line in format_hexdump(data[tail_start:], tail_start):
        print(line)
    print()

    ent = analyze_entropy(data)
    print("=== ENTROPIA DE SHANNON (BLOCOS DE 4096 BYTES) ===")
    partial_desc = ", ".join(
        f"0x{off:08x} ({ln} bytes, H={h:.4f})" for off, ln, h in ent["partial_blocks"]
    )
    print(
        f"Total de blocos: {ent['total_blocks']} "
        f"({ent['full_blocks']} completos de 4096 B"
        + (f"; parcial: {partial_desc}" if partial_desc else "")
        + ")"
    )
    print(
        f"Minima: {ent['min'][2]:.6f} bits/byte em 0x{ent['min'][0]:08x} ({ent['min'][1]} B)"
    )
    print(f"Media:  {ent['avg']:.6f} bits/byte")
    print(
        f"Maxima: {ent['max'][2]:.6f} bits/byte em 0x{ent['max'][0]:08x} ({ent['max'][1]} B)"
    )
    print(f"Blocos < 7.0:      {len(ent['below_70'])}")
    print(f"Blocos 7.0 .. 7.8: {ent['mid_70_78_count']}")
    print(f"Blocos > 7.8:      {ent['above_78_count']}")
    print("Blocos individuais com entropia < 7.0:")
    if ent["below_70"]:
        for off, ln, h in ent["below_70"]:
            print(f"  - 0x{off:08x}..0x{off + ln - 1:08x} ({ln} B): H={h:.6f}")
    else:
        print("  (nenhum)")
    print("Tabela por regioes de 128 KiB:")
    for reg in ent["regions"]:
        print(
            f"  0x{reg['start']:08x}..0x{reg['end']:08x} "
            f"({reg['count']:2d} blocos): min={reg['min']:.4f} avg={reg['avg']:.4f} max={reg['max']:.4f}"
        )
    print()

    ascii_strs = extract_ascii_strings(data, min_len=5)
    utf16_strs = extract_utf16le_strings(data, min_len=5)
    print("=== STRINGS ASCII E UTF-16LE ===")
    print(
        f"ASCII: >=5 chars: {len(ascii_strs)} | "
        f">=8 chars: {sum(1 for _, s in ascii_strs if len(s) >= 8)} | "
        f">=12 chars: {sum(1 for _, s in ascii_strs if len(s) >= 12)}"
    )
    print(
        f"UTF-16LE: >=5 chars: {len(utf16_strs)} | "
        f">=8 chars: {sum(1 for _, s in utf16_strs if len(s) >= 8)} | "
        f">=12 chars: {sum(1 for _, s in utf16_strs if len(s) >= 12)}"
    )

    kw_matches = search_keywords(ascii_strs, utf16_strs)
    print("Matches por palavras-chave:")
    any_kw = False
    for kw, hits in kw_matches.items():
        if hits:
            any_kw = True
            sample = ", ".join(f"{enc}@0x{off:08x}: {txt!r}" for enc, off, txt in hits[:5])
            extra = f" (+{len(hits) - 5} mais)" if len(hits) > 5 else ""
            print(f"  [{kw}] ({len(hits)}x): {sample}{extra}")
    if not any_kw:
        print("  (nenhum match)")

    print("Top 25 strings mais informativas (score estrutural/comprimento):")
    for idx, item in enumerate(rank_informative_strings(ascii_strs, utf16_strs, size, limit=25), 1):
        kws = f" kws={item['keywords']}" if item["keywords"] else ""
        print(
            f"  {idx:2d}. [{item['encoding']:8s}] 0x{item['offset']:08x} "
            f"(len={item['length']:2d}, {item['region']}): {item['text']!r}{kws}"
        )
    print()

    print("=== MAGIC BYTES CONHECIDOS ===")
    for item in find_magic_bytes(data):
        offs = item["offsets"]
        first_hex = ", ".join(f"0x{o:08x}" for o in offs[:6])
        more = f" (+{len(offs) - 6} mais)" if len(offs) > 6 else ""
        print(
            f"  {item['name']:24s} ({item['sig_hex']:18s}): "
            f"{len(offs):4d} ocorrencia(s)"
            + (f" -> {first_hex}{more}" if offs else "")
        )

    print("Repeticoes >=16 bytes nos primeiros 512 bytes:")
    repeats = find_header_repeats(data[:512], min_len=16)
    if repeats:
        for rep in repeats:
            offs_hex = ", ".join(f"0x{o:04x}" for o in rep["offsets"])
            print(f"  len={rep['length']} B em [{offs_hex}]: {rep['hex']}")
    else:
        print("  (nenhuma)")
    print()

    print("=== BINWALK ===")
    bw = run_binwalk(fw_path)
    if bw is None:
        print("binwalk nao instalado no sistema.")
    else:
        print(bw)

    return 0


if __name__ == "__main__":
    raise SystemExit(main())
