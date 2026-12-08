#!/usr/bin/env python3
"""Read-only structural analyzer and unpacker for MK300.fwsc (JLUFW container)."""

from __future__ import annotations

import argparse
from collections import Counter
import hashlib
import json
import math
from pathlib import Path
import re
import struct
import sys


AUDIT_KEYWORDS = [
    "CRC",
    "AES",
    "RSA",
    "SHA",
    "SIGN",
    "VERIFY",
    "AUTH",
    "EFUSE",
    "KEY",
    "ECC",
    "ECDSA",
    "MD5",
    "HASH",
    "CERT",
    "PUBKEY",
    "LZ4",
    "SYD",
    "USER_API",
    "FLASH",
    "UPDATE",
    "OTA",
    "VID",
    "PID",
]

EFFECT_KEYWORDS = [
    "MK300",
    "SINCO",
    "AC792",
    "UCOS",
    "FREERTOS",
    "AMP",
    "CAB",
    "REVERB",
    "DELAY",
    "CHORUS",
    "COMP",
    "GATE",
    "OCTAVE",
    "PITCH",
    "WHAMMY",
    "TUNER",
    "LOOPER",
    "DRUM",
    "MIDI",
    "NAM",
    "SDRAM",
]


def crc16_xmodem(buf: bytes, init: int = 0x0000) -> int:
    crc = init & 0xFFFF
    for b in buf:
        crc ^= b << 8
        for _ in range(8):
            if crc & 0x8000:
                crc = ((crc << 1) ^ 0x1021) & 0xFFFF
            else:
                crc = (crc << 1) & 0xFFFF
    return crc


def jl_lfsr(seed: int, length: int, poly: int = 0x1021) -> bytes:
    r = seed & 0xFFFF
    out = bytearray(length)
    for i in range(length):
        out[i] = r & 0xFF
        r = ((r << 1) ^ (poly if (r & 0x8000) else 0)) & 0xFFFF
    return bytes(out)


def dec_jl_addr(buf: bytes, start_addr: int, key: int = 0x980F) -> bytes:
    out = bytearray(len(buf))
    for off in range(0, len(buf), 32):
        seed = (((start_addr + off) >> 2) & 0xFFFF) ^ key
        st = jl_lfsr(seed, min(32, len(buf) - off))
        for j, b in enumerate(st):
            out[off + j] = buf[off + j] ^ b
    return bytes(out)


def lz4_decompress_into(src: bytes, out: bytearray) -> None:
    i = 0
    n = len(src)
    while i < n:
        token = src[i]
        i += 1
        lit_len = token >> 4
        if lit_len == 15:
            while i < n:
                b = src[i]
                i += 1
                lit_len += b
                if b != 255:
                    break
        out.extend(src[i : i + lit_len])
        i += lit_len
        if i >= n:
            break
        if i + 2 > n:
            raise ValueError("Truncated LZ4 match offset")
        match_off = src[i] | (src[i + 1] << 8)
        i += 2
        if match_off == 0 or match_off > len(out):
            raise ValueError(f"Invalid LZ4 match_off={match_off} at out_len={len(out)}")
        match_len = (token & 0x0F) + 4
        if (token & 0x0F) == 15:
            while i < n:
                b = src[i]
                i += 1
                match_len += b
                if b != 255:
                    break
        start = len(out) - match_off
        for k in range(match_len):
            out.append(out[start + k])


def shannon_entropy(data: bytes) -> float:
    if not data:
        return 0.0
    n = len(data)
    counts = Counter(data)
    return -sum((c / n) * math.log2(c / n) for c in counts.values())


def sha256_hex(data: bytes) -> str:
    return hashlib.sha256(data).hexdigest()


def strip_fwsc_wrapper(raw: bytes) -> tuple[bytes, bytes, list[int]]:
    """Strip the 20 wrapper bytes inserted at raw offsets 47 + 48*k (k=0..19)."""
    inserted_offsets = [47 + 48 * k for k in range(20)]
    inserted = bytes(raw[off] for off in inserted_offsets)
    ufw = bytearray()
    for k in range(20):
        ufw.extend(raw[48 * k : 48 * k + 47])
    ufw.extend(raw[960:])
    return bytes(ufw), inserted, inserted_offsets


def ufw_to_raw_offset(ufw_off: int) -> int:
    if ufw_off < 20 * 47:
        return ufw_off + (ufw_off // 47)
    return ufw_off + 20


def parse_binary_isd_config(buf: bytes, base_flash_off: int) -> dict:
    prefix = buf[:34]
    pos = 34
    items: list[dict] = []
    while pos < len(buf):
        val_len = buf[pos]
        if val_len == 0xFF:
            break
        key_end = buf.find(b"\x00", pos + 1)
        if key_end == -1:
            break
        key = buf[pos + 1 : key_end].decode("ascii", errors="replace")
        val_start = key_end + 1
        val_bytes = buf[val_start : val_start + val_len]
        if all(0x20 <= b <= 0x7E for b in val_bytes):
            decoded: int | str = val_bytes.decode("ascii")
        elif val_len == 4:
            decoded = int.from_bytes(val_bytes, "little")
        elif val_len == 1:
            decoded = val_bytes[0]
        else:
            decoded = val_bytes.hex()
        items.append(
            {
                "flash_offset": f"0x{base_flash_off + pos:06x}",
                "fwsc_offset": f"0x{ufw_to_raw_offset(0x400 + base_flash_off + pos):06x}",
                "key": key,
                "val_len": val_len,
                "val_hex": val_bytes.hex(),
                "decoded": decoded,
            }
        )
        pos = val_start + val_len
    return {
        "prefix_hex": prefix.hex(),
        "items": items,
        "padding_start_flash_offset": f"0x{base_flash_off + pos:06x}",
    }


def parse_syd_entry(raw_entry: bytes) -> dict:
    hcrc, dcrc, addr, length, attr, res, index = struct.unpack_from("<HHIIBBH", raw_entry, 0)
    calc_hcrc = crc16_xmodem(raw_entry[2:32])
    name_raw = raw_entry[16:32]
    name = name_raw.split(b"\x00", 1)[0].decode("ascii", errors="replace")
    return {
        "hcrc_stored": f"0x{hcrc:04x}",
        "hcrc_calc": f"0x{calc_hcrc:04x}",
        "hcrc_match": hcrc == calc_hcrc,
        "dcrc_stored": f"0x{dcrc:04x}",
        "addr": addr,
        "addr_hex": f"0x{addr:08x}",
        "length": length,
        "length_hex": f"0x{length:08x}",
        "attr": f"0x{attr:02x}",
        "res": f"0x{res:02x}",
        "index": index,
        "name": name,
    }


def audit_strings(buf: bytes, keywords: list[str]) -> dict:
    ascii_strs = [
        (m.start(), m.group().decode("ascii"))
        for m in re.finditer(rb"[\x20-\x7e]{4,}", buf)
    ]
    utf16_strs = [
        (m.start(), m.group().decode("utf-16le", errors="ignore"))
        for m in re.finditer(rb"(?:[\x20-\x7e]\x00){4,}", buf)
    ]
    kw_hits: dict[str, list[dict]] = {}
    for kw in keywords:
        hits = []
        for off, s in ascii_strs:
            if kw in s.upper():
                hits.append({"offset": f"0x{off:06x}", "enc": "ASCII", "text": s})
        for off, s in utf16_strs:
            if kw in s.upper():
                hits.append({"offset": f"0x{off:06x}", "enc": "UTF-16LE", "text": s})
        kw_hits[kw] = hits
    return {
        "ascii_count": len(ascii_strs),
        "utf16_count": len(utf16_strs),
        "utf16_all": [
            {"offset": f"0x{off:06x}", "text": s} for off, s in utf16_strs
        ],
        "keywords": kw_hits,
    }


def main() -> int:
    parser = argparse.ArgumentParser(
        description="Read-only unpacker/analyzer for MK300.fwsc (JLUFW)"
    )
    parser.add_argument(
        "fw_path",
        nargs="?",
        default="firmware_dump/MK300.fwsc",
        help="Path to MK300.fwsc",
    )
    parser.add_argument(
        "--out",
        default="out/hw01b_unpacked",
        help="Output directory for unpacked artifacts",
    )
    args = parser.parse_args()

    fw_path = Path(args.fw_path)
    if not fw_path.is_file():
        print(f"ERRO: arquivo nao encontrado: {fw_path}", file=sys.stderr)
        return 1

    out_dir = Path(args.out)
    flash_out_dir = out_dir / "flash"
    out_dir.mkdir(parents=True, exist_ok=True)
    flash_out_dir.mkdir(parents=True, exist_ok=True)

    raw = fw_path.read_bytes()
    ufw, inserted, inserted_offsets = strip_fwsc_wrapper(raw)
    (out_dir / "stripped.ufw").write_bytes(ufw)

    # 1. Decode JLUFW 64-byte header
    s80 = jl_lfsr(0xFFFF, 80)
    h0 = bytes(a ^ b for a, b in zip(ufw[:64], s80[:64]))
    hdr_crc, hdr_ver, hdr_flen, hdr_fcnt, hdr_unk1, hdr_unk2 = struct.unpack_from(
        "<HHIHHI", h0, 0
    )
    hdr_crc_calc = crc16_xmodem(h0[2:64])
    chip_name = h0[16:32].split(b"\x00", 1)[0].decode("ascii", errors="replace")

    if len(ufw) != hdr_flen:
        print(
            f"ERRO: tamanho do UFW ({len(ufw)}) != file_len ({hdr_flen})",
            file=sys.stderr,
        )
        return 1

    # 2. Decode and extract all 10 JLUFW container entries
    jlufw_entries: list[dict] = []
    for idx in range(hdr_fcnt):
        ent_off = 64 + idx * 80
        ent = bytes(a ^ b for a, b in zip(ufw[ent_off : ent_off + 80], s80))
        etype, eid, ecrc, eaddr, elen, ealign_len, eunk1, eenc_len = struct.unpack_from(
            "<HHIIIIII", ent, 0
        )
        name = ent[64:80].split(b"\x00", 1)[0].decode("ascii", errors="replace")
        raw_payload = ufw[eaddr : eaddr + elen]
        if eenc_len > 0:
            dec_payload = dec_jl_addr(raw_payload, eaddr, key=0x980F)
            payload_for_crc = dec_payload
        else:
            dec_payload = raw_payload
            payload_for_crc = raw_payload

        calc_crc = crc16_xmodem(payload_for_crc)
        crc_ok = calc_crc == ecrc

        safe_name = re.sub(r"[^A-Za-z0-9._-]", "_", name) or f"entry_{idx}"
        out_file = out_dir / f"{idx:02d}_{safe_name}"
        out_file.write_bytes(dec_payload)
        if eenc_len > 0:
            (out_dir / f"{idx:02d}_{safe_name}.enc").write_bytes(raw_payload)

        jlufw_entries.append(
            {
                "index": idx,
                "name": name,
                "type": f"0x{etype:04x}",
                "id": eid,
                "ufw_offset": f"0x{eaddr:06x}",
                "fwsc_offset": f"0x{ufw_to_raw_offset(eaddr):06x}",
                "length": elen,
                "aligned_length": ealign_len,
                "enc_len": eenc_len,
                "encrypted": eenc_len > 0,
                "crc_stored": f"0x{ecrc:04x}",
                "crc_calc": f"0x{calc_crc:04x}",
                "crc_match": crc_ok,
                "entropy_raw": round(shannon_entropy(raw_payload), 4),
                "entropy_decoded": round(shannon_entropy(dec_payload), 4),
                "sha256_decoded": sha256_hex(dec_payload),
                "extracted_file": str(out_file),
            }
        )

    # 3. Parse flash.bin internal SYD directory and app_area_head
    flash_bin = ufw[0x000400:0x144400]
    flash_header = {
        "prefix_hex": flash_bin[:16].hex(),
        "pid": flash_bin[16:32].rstrip(b"\xff\x00").decode("ascii", errors="replace"),
    }
    s32 = jl_lfsr(0xFFFF, 32)
    syd_root: list[dict] = []
    for off in range(0x20, 0xA0, 32):
        dec_ent = bytes(a ^ b for a, b in zip(flash_bin[off : off + 32], s32))
        parsed = parse_syd_entry(dec_ent)
        parsed["flash_offset"] = f"0x{off:04x}"
        syd_root.append(parsed)

    # Extract uboot.boot (raw, variable per-block seed) and isd_config.ini (clear)
    uboot_raw = flash_bin[0x0000A0 : 0x0000A0 + 0x005C00]
    (flash_out_dir / "uboot.boot.raw").write_bytes(uboot_raw)

    isd_cfg_bin = flash_bin[0x005CA0 : 0x005CA0 + 0x0002B0]
    (flash_out_dir / "isd_config.bin").write_bytes(isd_cfg_bin)
    isd_cfg_crc = crc16_xmodem(isd_cfg_bin)
    parsed_isd_cfg = parse_binary_isd_config(isd_cfg_bin, 0x005CA0)

    # Parse app_area_head at flash.bin+0x6000
    app_area_table: list[dict] = []
    for off in range(0x6000, 0x6120, 32):
        seed = (((off - 0x6000) >> 2) & 0xFFFF) ^ 0x980F
        dec_ent = bytes(
            a ^ b for a, b in zip(flash_bin[off : off + 32], jl_lfsr(seed, 32))
        )
        parsed = parse_syd_entry(dec_ent)
        parsed["flash_offset"] = f"0x{off:06x}"
        parsed["lfsr_seed"] = f"0x{seed:04x}"
        app_area_table.append(parsed)

    # Deobfuscate app.bin (rel 0x120 -> flash+0x6120, len 0x13d140) and cfg_tool.bin (rel 0x13d260, len 0x17f)
    app_raw = flash_bin[0x6120 : 0x6120 + 0x13D140]
    app_dec = dec_jl_addr(app_raw, 0x120, key=0x980F)
    (flash_out_dir / "app.bin").write_bytes(app_dec)
    app_crc_calc = crc16_xmodem(app_dec)

    cfg_raw = flash_bin[0x143260 : 0x143260 + 0x17F]
    cfg_dec = dec_jl_addr(cfg_raw, 0x13D260, key=0x980F)
    (flash_out_dir / "cfg_tool.bin").write_bytes(cfg_dec)
    cfg_crc_calc = crc16_xmodem(cfg_dec)

    # 4. Decompress ota.bin -> usb_hid_ota.bin
    ota_bin = ufw[0x1450A0 : 0x1450A0 + 0x6D4E]
    ota_unpacked_expected = struct.unpack_from("<I", ota_bin, 0x24)[0]
    ota_load_addr = struct.unpack_from("<I", ota_bin, 0x28)[0]
    ota_chunks: list[dict] = []
    ota_dec = bytearray()
    pos = 0x40
    while pos + 8 <= len(ota_bin):
        clen, ulen = struct.unpack_from("<II", ota_bin, pos)
        if clen == 0 or pos + 8 + clen > len(ota_bin):
            break
        before = len(ota_dec)
        lz4_decompress_into(ota_bin[pos + 8 : pos + 8 + clen], ota_dec)
        ota_chunks.append(
            {
                "chunk_index": len(ota_chunks),
                "ota_offset": f"0x{pos:04x}",
                "comp_len": clen,
                "uncomp_len_hdr": ulen,
                "uncomp_len_actual": len(ota_dec) - before,
            }
        )
        pos += 8 + clen
    ota_dec_bytes = bytes(ota_dec)
    (out_dir / "usb_hid_ota.bin").write_bytes(ota_dec_bytes)

    # 5. Tail analysis and security/effect string audit
    tail_bin = ufw[0x14BEE0:0x14BF20]
    ota_audit = audit_strings(ota_dec_bytes, AUDIT_KEYWORDS)
    app_sec_audit = audit_strings(app_dec, AUDIT_KEYWORDS)
    app_fx_audit = audit_strings(app_dec, EFFECT_KEYWORDS)

    manifest = {
        "source_file": str(fw_path),
        "raw_size": len(raw),
        "raw_sha256": sha256_hex(raw),
        "wrapper": {
            "inserted_count": len(inserted),
            "inserted_offsets_hex": [f"0x{o:04x}" for o in inserted_offsets],
            "inserted_bytes_hex": inserted.hex(" "),
            "stripped_size": len(ufw),
            "stripped_sha256": sha256_hex(ufw),
        },
        "jlufw_header": {
            "crc_stored": f"0x{hdr_crc:04x}",
            "crc_calc": f"0x{hdr_crc_calc:04x}",
            "crc_match": hdr_crc == hdr_crc_calc,
            "version": f"0x{hdr_ver:04x}",
            "file_len": hdr_flen,
            "file_count": hdr_fcnt,
            "unk1": f"0x{hdr_unk1:04x}",
            "unk2": f"0x{hdr_unk2:08x}",
            "chip_name": chip_name,
        },
        "jlufw_entries": jlufw_entries,
        "flash_internal": {
            "header": flash_header,
            "syd_root": syd_root,
            "app_area_head": app_area_table,
            "isd_config_ini": {
                "crc_calc": f"0x{isd_cfg_crc:04x}",
                "parsed": parsed_isd_cfg,
            },
            "app_bin": {
                "length": len(app_dec),
                "crc_calc": f"0x{app_crc_calc:04x}",
                "crc_match": app_crc_calc == 0x5C05,
                "entropy_raw": round(shannon_entropy(app_raw), 4),
                "entropy_decoded": round(shannon_entropy(app_dec), 4),
                "sha256_decoded": sha256_hex(app_dec),
            },
            "cfg_tool_bin": {
                "length": len(cfg_dec),
                "crc_calc": f"0x{cfg_crc_calc:04x}",
                "crc_match": cfg_crc_calc == 0x2E75,
                "sha256_decoded": sha256_hex(cfg_dec),
            },
            "uboot_boot_raw": {
                "length": len(uboot_raw),
                "entropy": round(shannon_entropy(uboot_raw), 4),
                "sha256": sha256_hex(uboot_raw),
            },
        },
        "ota_unpacked": {
            "load_addr": f"0x{ota_load_addr:08x}",
            "expected_size": ota_unpacked_expected,
            "actual_size": len(ota_dec_bytes),
            "consumed_bytes": pos,
            "total_ota_bytes": len(ota_bin),
            "chunks": ota_chunks,
            "entropy": round(shannon_entropy(ota_dec_bytes), 4),
            "sha256": sha256_hex(ota_dec_bytes),
        },
        "tail_vs_isd_config_prefix_match": tail_bin[:34] == isd_cfg_bin[:34],
        "tail_hex": tail_bin.hex(" "),
        "ota_security_audit": {
            k: len(v) for k, v in ota_audit["keywords"].items()
        },
        "ota_utf16": ota_audit["utf16_all"],
        "app_security_audit_counts": {
            k: len(v) for k, v in app_sec_audit["keywords"].items()
        },
        "app_effect_audit_counts": {
            k: len(v) for k, v in app_fx_audit["keywords"].items()
        },
    }
    (out_dir / "manifest.json").write_text(
        json.dumps(manifest, indent=2, ensure_ascii=False) + "\n", encoding="utf-8"
    )

    # Print summary report to stdout
    print("=== JLUFW / FWSC UNPACK REPORT ===")
    print(f"Input: {fw_path} ({len(raw)} B, sha256={manifest['raw_sha256']})")
    print(f"Wrapper stripped: 20 bytes at 47+48*k -> stripped.ufw ({len(ufw)} B)")
    print(
        f"Header: chip={chip_name} ver=0x{hdr_ver:04x} file_len={hdr_flen} "
        f"fcnt={hdr_fcnt} crc=0x{hdr_crc:04x} (calc=0x{hdr_crc_calc:04x}, match={hdr_crc==hdr_crc_calc})"
    )
    print("\n--- 10 JLUFW Entries ---")
    for e in jlufw_entries:
        print(
            f"  [{e['index']}] {e['name']:18s} ufw={e['ufw_offset']} fwsc={e['fwsc_offset']} "
            f"len={e['length']:7d} enc={e['enc_len']:7d} crc={e['crc_stored']}=={e['crc_calc']}({e['crc_match']}) "
            f"H={e['entropy_raw']:.3f}->{e['entropy_decoded']:.3f}"
        )

    print("\n--- flash.bin SYD Root & app_area_head ---")
    for s in syd_root:
        print(
            f"  [SYD {s['flash_offset']}] {s['name']:16s} addr={s['addr_hex']} len={s['length']:7d} "
            f"hcrc={s['hcrc_stored']}({s['hcrc_match']}) dcrc={s['dcrc_stored']}"
        )
    for s in app_area_table:
        print(
            f"  [APP {s['flash_offset']}] {s['name']:16s} addr={s['addr_hex']} len={s['length']:7d} "
            f"hcrc={s['hcrc_stored']}({s['hcrc_match']}) dcrc={s['dcrc_stored']}"
        )
    print(
        f"  app.bin CRC=0x{app_crc_calc:04x} (match={app_crc_calc==0x5c05}) "
        f"H={manifest['flash_internal']['app_bin']['entropy_raw']}->{manifest['flash_internal']['app_bin']['entropy_decoded']}"
    )
    print(
        f"  cfg_tool.bin CRC=0x{cfg_crc_calc:04x} (match={cfg_crc_calc==0x2e75})"
    )

    print("\n--- isd_config.ini (binary block in flash.bin+0x5ca0) ---")
    for it in parsed_isd_cfg["items"]:
        print(
            f"  {it['flash_offset']} (fwsc {it['fwsc_offset']}) {it['key']:24s} = {it['decoded']} (0x{it['val_hex']})"
        )

    print(
        f"\n--- usb_hid_ota.bin (LZ4 {len(ota_chunks)} chunks: {pos}/{len(ota_bin)} B -> {len(ota_dec_bytes)} B) ---"
    )
    print("  OTA keyword counts:", manifest["ota_security_audit"])
    print("  OTA UTF-16LE:", ota_audit["utf16_all"])
    print("  tail.bin[0:34] == isd_config.ini[0:34]:", manifest["tail_vs_isd_config_prefix_match"])
    print(f"Manifest written to: {out_dir / 'manifest.json'}")
    return 0


if __name__ == "__main__":
    raise SystemExit(main())
