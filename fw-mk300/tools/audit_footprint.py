#!/usr/bin/env python3
"""Static memory footprint auditor for mk300_fw.elf and app.bin (FW-02)."""

from __future__ import annotations

import argparse
from pathlib import Path
import re
import subprocess
import sys

PRCT_MAX_APP_BYTES = 0x00144000 - 0x00006120  # 1,302,240 B
SDRAM_AVAIL_BYTES = (8 * 1024 * 1024) - 0x120  # 8,388,320 B


def parse_sections(objdump: str, elf_path: Path) -> dict[str, int]:
    out = subprocess.check_output([objdump, "-h", str(elf_path)], text=True)
    sections: dict[str, int] = {}
    for line in out.splitlines():
        m = re.match(r"^\s*\d+\s+(\.\S+)\s+([0-9a-fA-F]+)\s+[0-9a-fA-F]+", line)
        if m:
            sections[m.group(1)] = int(m.group(2), 16)
    return sections


def top_bss_symbols(nm: str, elf_path: Path) -> list[tuple[str, int, str]]:
    out = subprocess.check_output([nm, "-n", str(elf_path)], text=True)
    syms: list[tuple[int, str, str]] = []
    for line in out.splitlines():
        m = re.match(r"^([0-9a-fA-F]+)\s+([bBdDrRtT])\s+(\S+)$", line.strip())
        if m:
            syms.append((int(m.group(1), 16), m.group(2), m.group(3)))
    sizes: list[tuple[str, int, str]] = []
    for i in range(len(syms) - 1):
        addr, stype, name = syms[i]
        next_addr = syms[i + 1][0]
        if stype in ("b", "B", "d", "D") and next_addr > addr and not name.startswith("__"):
            sizes.append((name, next_addr - addr, stype))
    sizes.sort(key=lambda x: x[1], reverse=True)
    return sizes[:10]


def main() -> int:
    parser = argparse.ArgumentParser(description="Audit AC792N ELF/app.bin memory footprint")
    parser.add_argument("elf", help="Path to mk300_fw.elf")
    parser.add_argument("app_bin", help="Path to app.bin")
    parser.add_argument("--objdump", default="../tools/jieli-toolchain/jieli-linux-toolchains-20260730.1/common/bin/objdump")
    parser.add_argument("--nm", default="../tools/jieli-toolchain/jieli-linux-toolchains-20260730.1/pi32v2/bin/nm")
    args = parser.parse_args()

    elf_path = Path(args.elf)
    bin_path = Path(args.app_bin)

    secs = parse_sections(args.objdump, elf_path)
    text_sz = secs.get(".text", 0)
    rodata_sz = secs.get(".rodata", 0)
    data_sz = secs.get(".data", 0)
    bss_sz = secs.get(".bss", 0)

    flash_payload_sz = bin_path.stat().st_size
    sdram_total_sz = text_sz + rodata_sz + data_sz + bss_sz

    print(
        f"[FOOTPRINT] .text={text_sz}B .rodata={rodata_sz}B .data={data_sz}B .bss={bss_sz}B | "
        f"app.bin={flash_payload_sz}B / {PRCT_MAX_APP_BYTES}B ({100.0 * flash_payload_sz / PRCT_MAX_APP_BYTES:.2f}%) | "
        f"SDRAM={sdram_total_sz}B / {SDRAM_AVAIL_BYTES}B ({100.0 * sdram_total_sz / SDRAM_AVAIL_BYTES:.2f}%)"
    )

    for name, sz, stype in top_bss_symbols(args.nm, elf_path)[:5]:
        print(f"  sym({stype}) {name}: ~{sz} B ({sz / 1024.0:.1f} KiB)")

    if flash_payload_sz > PRCT_MAX_APP_BYTES:
        print(f"FAIL: app.bin ({flash_payload_sz} B) excede limite PRCT ({PRCT_MAX_APP_BYTES} B)", file=sys.stderr)
        return 1
    if sdram_total_sz > SDRAM_AVAIL_BYTES:
        print(f"FAIL: SDRAM total ({sdram_total_sz} B) excede 8 MiB ({SDRAM_AVAIL_BYTES} B)", file=sys.stderr)
        return 1
    return 0


if __name__ == "__main__":
    raise SystemExit(main())
