#!/usr/bin/env python3
"""Validacao final OFFLINE de .fwsc/.ufw do MK-300 custom (FW-05).

Somente leitura de arquivos locais: nenhuma E/S USB, serial ou SPI.
Saida: relatorio texto + JSON opcional. Exit 0 se a ESTRUTURA da imagem e valida.
O veredito de PRONTIDAO PARA GRAVACAO e reportado a parte (readiness) e nao
altera o exit code: gravar exige aprovacao humana (ver docs/FW_FLASH_PLAN.md).
"""
from __future__ import annotations

import argparse
import hashlib
import json
import struct
import sys
from pathlib import Path

sys.path.insert(0, str(Path(__file__).resolve().parent))
import pack_fwsc as pk  # noqa: E402  (reutiliza apenas primitivas: CRC/LFSR/wrapper)

SDRAM_BASE = 0x18000000
APP_ENTRY = 0x18000120
BOOT_AREA_END = pk.APP_AREA_HEAD_OFF  # 0x6000: regiao de uboot/isd_config no PRCT oficial


def parse_container(fwsc: bytes, is_wrapped: bool):
    ufw = pk.strip_fwsc_wrapper(fwsc) if is_wrapped else fwsc
    s80 = pk.jl_lfsr(0xFFFF, 80)
    h0 = bytes(a ^ b for a, b in zip(ufw[:64], s80[:64]))
    crc, ver, flen, fcnt, unk1, align = struct.unpack_from("<HHIHHI", h0, 0)
    errs = []
    if crc != pk.crc16_xmodem(h0[2:64]):
        errs.append("header CRC invalido")
    if flen != len(ufw):
        errs.append(f"tamanho do header ({flen}) != arquivo ({len(ufw)})")
    chip = h0[16:32].split(b"\x00", 1)[0].decode("ascii", "replace")
    if chip != "AC792N":
        errs.append(f"chip inesperado: {chip!r}")
    entries = []
    for i in range(fcnt):
        off = 64 + i * 80
        ent = bytes(a ^ b for a, b in zip(ufw[off:off + 80], s80))
        etype, eid, ecrc, eaddr, elen, ealign, _, enc = struct.unpack_from("<HHIIIIII", ent, 0)
        name = ent[64:80].split(b"\x00", 1)[0].decode("ascii", "replace")
        entries.append(dict(name=name, type=etype, id=eid, crc=ecrc, addr=eaddr, len=elen,
                            aligned=ealign, enc=enc))
    return ufw, dict(ver=ver, flen=flen, fcnt=fcnt, align=align, chip=chip), entries, errs


def entry_payload(ufw: bytes, e: dict) -> bytes:
    raw = ufw[e["addr"]:e["addr"] + e["len"]]
    return pk.xor_jl_addr(raw, e["addr"]) if e["enc"] else raw


def main() -> int:
    ap = argparse.ArgumentParser()
    ap.add_argument("--fwsc", required=True)
    ap.add_argument("--ufw", required=True)
    ap.add_argument("--app-bin", required=True)
    ap.add_argument("--elf", required=True)
    ap.add_argument("--official", default="firmware_dump/MK300.fwsc")
    ap.add_argument("--json", default="")
    a = ap.parse_args()

    fwsc = Path(a.fwsc).read_bytes()
    ufw_file = Path(a.ufw).read_bytes()
    app = Path(a.app_bin).read_bytes()
    elf = Path(a.elf).read_bytes()
    fails: list[str] = []
    notes: list[str] = []

    def check(cond: bool, ok: str, bad: str) -> None:
        print(("[OK]   " if cond else "[FAIL] ") + (ok if cond else bad))
        if not cond:
            fails.append(bad)

    # 1. .fwsc <-> .ufw
    ufw, hdr, ents, errs = parse_container(fwsc, True)
    check(ufw == ufw_file, ".fwsc sem wrapper == .ufw byte a byte", ".fwsc/.ufw divergem")
    check(len(fwsc) == len(ufw) + 20, "wrapper de 20 bytes", "wrapper com tamanho incorreto")
    check(all(fwsc[47 + 48 * k] == pk.FWSC_WRAPPER_BYTES[k] for k in range(20)),
          "bytes do wrapper nos offsets 47+48k", "bytes do wrapper divergem")
    check(not errs, f"header JLUFW: chip={hdr['chip']} ver=0x{hdr['ver']:04x} files={hdr['fcnt']} crc ok",
          "; ".join(errs) or "header")
    # 2. Entradas
    spans = []
    for e in ents:
        pay = entry_payload(ufw, e)
        check(len(pay) == e["len"] and e["addr"] + e["aligned"] <= len(ufw) and e["addr"] % 512 == 0,
              f"entrada {e['name']}: addr=0x{e['addr']:x} len={e['len']} alinhada/dentro do arquivo",
              f"entrada {e['name']} fora dos limites/desalinhada")
        check(pk.crc16_xmodem(pay) == e["crc"],
              f"entrada {e['name']}: CRC-16/XMODEM 0x{e['crc']:04x} confere",
              f"entrada {e['name']}: CRC divergente")
        spans.append((e["addr"], e["addr"] + e["aligned"], e["name"]))
    spans.sort()
    check(all(spans[i][1] <= spans[i + 1][0] for i in range(len(spans) - 1)),
          "entradas sem sobreposicao", "entradas sobrepostas")
    # 3. flash.bin / app.bin
    flash = next((entry_payload(ufw, e) for e in ents if e["name"] == "flash.bin"), None)
    check(flash is not None, "flash.bin presente", "flash.bin ausente")
    app_info = {}
    if flash is not None:
        check(len(flash) <= pk.PRCT_PART_SIZE, f"flash.bin {len(flash)} B <= PRCT {pk.PRCT_PART_SIZE} B",
              "flash.bin excede a particao PRCT")
        s1 = pk.jl_lfsr(((0x20 >> 2) & 0xFFFF) ^ 0x980F, 32)
        s0 = pk.jl_lfsr(((0x00 >> 2) & 0xFFFF) ^ 0x980F, 32)
        base = pk.APP_AREA_HEAD_OFF
        head = bytes(x ^ y for x, y in zip(flash[base:base + 32], s0))
        appe = bytes(x ^ y for x, y in zip(flash[base + 32:base + 64], s1))
        for nm, ent in (("app_area_head", head), ("app.bin", appe)):
            check(pk.crc16_xmodem(ent[:30]) == struct.unpack_from("<H", ent, 30)[0],
                  f"SYD '{nm}': hcrc ok", f"SYD '{nm}': hcrc invalido")
        _, alen, _, adcrc = struct.unpack_from("<IIIH", appe, 16)
        dec = pk.xor_jl_addr(flash[pk.APP_BIN_FLASH_OFF:pk.APP_BIN_FLASH_OFF + alen], 0x120)
        check(dec == app, f"app.bin dentro de flash.bin == out/app.bin ({alen} B, crc 0x{adcrc:04x})",
              "app.bin embutido difere do app.bin compilado")
        check(alen <= pk.APP_MAX_BIN_BYTES, f"app.bin <= {pk.APP_MAX_BIN_BYTES} B (PRCT livre)",
              "app.bin excede PRCT")
        app_info = dict(len=alen, crc=f"0x{adcrc:04x}", sha256=hashlib.sha256(app).hexdigest())
        boot_nonff = sum(1 for b in flash[32:BOOT_AREA_END] if b != 0xFF)
        boot_present = boot_nonff > 0
    else:
        boot_present = False
    # 4. ELF
    check(elf[:4] == b"\x7fELF", "ELF valido", "ELF invalido")
    e_entry = struct.unpack_from("<I", elf, 24)[0]
    check(e_entry == APP_ENTRY, f"entry ELF = 0x{e_entry:08x} (SDRAM, evidencia ENTRY=0x18000120)",
          f"entry ELF 0x{e_entry:08x} != 0x{APP_ENTRY:08x}")
    check(SDRAM_BASE <= APP_ENTRY < SDRAM_BASE + 8 * 1024 * 1024 and len(app) < 8 * 1024 * 1024,
          "app cabe na janela SDRAM de 8 MiB", "app fora da janela SDRAM")
    # 5. Comparacao e verificacao de boot preservado com imagem oficial (somente leitura)
    official_names: list[str] = []
    official_boot: bytes | None = None
    op = Path(a.official)
    if op.exists():
        _, _, oents, oerr = parse_container(op.read_bytes(), True)
        official_names = [e["name"] for e in oents]
        official_boot = pk.extract_official_boot_prefix(op)
        print(f"[INFO] imagem oficial: {len(oents)} entradas: {', '.join(official_names)}"
              + (f" (avisos: {oerr})" if oerr else ""))
        if flash is not None:
            check(flash[:BOOT_AREA_END] == official_boot,
                  "regiao boot/config oficial (0x000000-0x005FFF) preservada byte a byte",
                  "regiao boot/config oficial (0x000000-0x005FFF) difere do .fwsc oficial")

    # 6. Reprodutibilidade
    again = pk.add_fwsc_wrapper(pk.pack_ufw(app, boot_prefix=official_boot))
    check(again == fwsc, "empacotamento deterministico (re-pack == .fwsc)", ".fwsc nao reproduzivel")

    custom_names = [e["name"] for e in ents]
    missing = [n for n in official_names if n not in custom_names]

    # 7. Prontidao para gravacao (NAO altera exit code)
    blockers = []
    if not boot_present or (official_boot is not None and flash is not None and flash[:BOOT_AREA_END] != official_boot):
        blockers.append("regiao boot/config oficial (0x000000-0x005FFF) ausente ou divergente")
    if missing:
        blockers.append("entradas do .fwsc oficial ausentes: " + ", ".join(missing))
    blockers.append("drivers fisicos pendentes (FW-08/FW-09: clock/SDRAM/audio/USB-MIDI e bitfields SFC)")
    print("\n=== READINESS (gravacao fisica) ===")
    print("NO-GO" if blockers else "GO")
    for b in blockers:
        print(" - " + b)
    print(f"\nsha256(.fwsc)={hashlib.sha256(fwsc).hexdigest()}")
    print(f"sha256(.ufw) ={hashlib.sha256(ufw_file).hexdigest()}")
    print(f"sha256(app)  ={hashlib.sha256(app).hexdigest()}")

    if a.json:
        Path(a.json).parent.mkdir(parents=True, exist_ok=True)
        Path(a.json).write_text(json.dumps(dict(
            structural_ok=not fails, failures=fails, header=hdr, entries=ents, app=app_info,
            readiness="NO-GO" if blockers else "GO", blockers=blockers,
            sha256=dict(fwsc=hashlib.sha256(fwsc).hexdigest(), ufw=hashlib.sha256(ufw_file).hexdigest()),
        ), indent=2))
    if fails:
        print(f"\nFAIL: {len(fails)} verificacao(oes) estrutural(is)", file=sys.stderr)
        return 1
    print("\nPASS (estrutural): imagem coerente offline. Nenhuma gravacao realizada.")
    return 0


if __name__ == "__main__":
    raise SystemExit(main())
