#!/usr/bin/env python3
"""Offline JLUFW / .fwsc packer and round-trip CRC verifier for AC792N (FW-01).

Never performs USB, serial or SPI I/O. Produces and validates images purely offline.
"""

from __future__ import annotations

import argparse
import hashlib
from pathlib import Path
import struct
import sys

SECTOR_ALIGN = 512
PRCT_PART_SIZE = 0x00144000  # 1,327,104 B
APP_AREA_HEAD_OFF = 0x00006000
APP_BIN_FLASH_OFF = 0x00006120
APP_MAX_BIN_BYTES = PRCT_PART_SIZE - APP_BIN_FLASH_OFF

# 20 bytes inseridos nos offsets 47 + 48*k (k=0..19) no formato .fwsc
FWSC_WRAPPER_BYTES = bytes.fromhex("4e4d36343565373f3f7d7d7d7d7d7d7d7d7d7d7d")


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


def xor_jl_addr(buf: bytes, start_addr: int, key: int = 0x980F) -> bytes:
    out = bytearray(len(buf))
    for off in range(0, len(buf), 32):
        seed = (((start_addr + off) >> 2) & 0xFFFF) ^ key
        st = jl_lfsr(seed, min(32, len(buf) - off))
        for j, b in enumerate(st):
            out[off + j] = buf[off + j] ^ b
    return bytes(out)


def align_up(value: int, align: int = SECTOR_ALIGN) -> int:
    return (value + align - 1) & ~(align - 1)


def make_syd_entry(name: str, addr: int, length: int, dcrc: int) -> bytes:
    """Build a 32-byte SYD directory entry with valid hcrc over bytes [0:30]."""
    raw = bytearray(32)
    name_b = name.encode("ascii")[:16].ljust(16, b"\x00")
    raw[0:16] = name_b
    struct.pack_into("<IIIH", raw, 16, addr & 0xFFFFFFFF, length & 0xFFFFFFFF, 0, dcrc & 0xFFFF)
    hcrc = crc16_xmodem(bytes(raw[0:30]))
    struct.pack_into("<H", raw, 30, hcrc)
    return bytes(raw)


def extract_official_boot_prefix(fwsc_path: Path) -> bytes:
    """Extract 0x000000..0x005FFF (uboot.boot + isd_config.ini) from official .fwsc."""
    ufw = strip_fwsc_wrapper(fwsc_path.read_bytes())
    s80 = jl_lfsr(0xFFFF, 80)
    h0 = bytes(a ^ b for a, b in zip(ufw[:64], s80[:64]))
    hdr_crc, _, hdr_flen, hdr_fcnt, _, _ = struct.unpack_from("<HHIHHI", h0, 0)
    if hdr_crc != crc16_xmodem(h0[2:64]) or len(ufw) != hdr_flen:
        raise ValueError(f"Base .fwsc header CRC/length invalid: {fwsc_path}")
    for idx in range(hdr_fcnt):
        off = 64 + idx * 80
        ent = bytes(a ^ b for a, b in zip(ufw[off : off + 80], s80))
        _, _, ecrc, eaddr, elen, _, _, eenc_len = struct.unpack_from("<HHIIIIII", ent, 0)
        name = ent[64:80].split(b"\x00", 1)[0].decode("ascii", "replace")
        if name == "flash.bin":
            raw_p = ufw[eaddr : eaddr + elen]
            dec_p = xor_jl_addr(raw_p, eaddr) if eenc_len > 0 else raw_p
            if crc16_xmodem(dec_p) != ecrc:
                raise ValueError("Base .fwsc flash.bin CRC mismatch")
            if len(dec_p) < APP_AREA_HEAD_OFF:
                raise ValueError("Base .fwsc flash.bin smaller than 0x6000")
            return dec_p[:APP_AREA_HEAD_OFF]
    raise ValueError(f"flash.bin not found in {fwsc_path}")


def build_flash_bin(app_bin: bytes, boot_prefix: bytes | None = None) -> bytes:
    flash_len = align_up(APP_BIN_FLASH_OFF + len(app_bin), SECTOR_ALIGN)
    flash = bytearray(b"\xff" * flash_len)

    if boot_prefix is not None:
        if len(boot_prefix) != APP_AREA_HEAD_OFF:
            raise ValueError(f"boot_prefix must be {APP_AREA_HEAD_OFF} B, got {len(boot_prefix)}")
        flash[0:APP_AREA_HEAD_OFF] = boot_prefix
    else:
        # Fallback minimo apenas quando nao ha imagem base
        flash[0:16] = b"\x00" * 16
        flash[16:32] = b"AC792N_CUSTOM\x00\x00\x00"

    app_crc = crc16_xmodem(app_bin)
    # Diretorio app_area_head em +0x6000 (ofuscado com seed ((off-0x6000)>>2)^0x980F)
    head_ent = make_syd_entry("app_area_head", 0x18000120, len(app_bin), app_crc)
    app_ent = make_syd_entry("app.bin", 0x00000120, len(app_bin), app_crc)

    s_head0 = jl_lfsr((((0x0000) >> 2) & 0xFFFF) ^ 0x980F, 32)
    s_head1 = jl_lfsr((((0x0020) >> 2) & 0xFFFF) ^ 0x980F, 32)
    flash[APP_AREA_HEAD_OFF : APP_AREA_HEAD_OFF + 32] = bytes(a ^ b for a, b in zip(head_ent, s_head0))
    flash[APP_AREA_HEAD_OFF + 32 : APP_AREA_HEAD_OFF + 64] = bytes(a ^ b for a, b in zip(app_ent, s_head1))

    # Payload app.bin ofuscado em +0x6120
    enc_app = xor_jl_addr(app_bin, 0x00000120, key=0x980F)
    flash[APP_BIN_FLASH_OFF : APP_BIN_FLASH_OFF + len(enc_app)] = enc_app
    return bytes(flash)


def build_tail_bin() -> bytes:
    tail = bytearray(64)
    tail[0:16] = b"MK300_CUSTOM_FW\x00"
    tail[48:53] = b"JLUFW"
    return bytes(tail)


def add_fwsc_wrapper(ufw: bytes) -> bytes:
    """Inverse of strip_fwsc_wrapper: insert 1 byte every 47 data bytes for k=0..19."""
    if len(ufw) < 47 * 20:
        raise ValueError("UFW too small for .fwsc wrapper")
    out = bytearray()
    pos = 0
    for k in range(20):
        out.extend(ufw[pos : pos + 47])
        out.append(FWSC_WRAPPER_BYTES[k])
        pos += 47
    out.extend(ufw[pos:])
    return bytes(out)


def strip_fwsc_wrapper(raw: bytes) -> bytes:
    inserted_offsets = [47 + 48 * k for k in range(20)]
    out = bytearray()
    prev = 0
    for off in inserted_offsets:
        out.extend(raw[prev:off])
        prev = off + 1
    out.extend(raw[prev:])
    return bytes(out)


def pack_ufw(app_bin: bytes, boot_prefix: bytes | None = None) -> bytes:
    flash_bin = build_flash_bin(app_bin, boot_prefix=boot_prefix)
    tail_bin = build_tail_bin()

    entries_spec = [
        ("flash.bin", 0x0000, 1, flash_bin, False),
        ("tail.bin", 0x00FF, 2, tail_bin, False),
    ]

    # Header (64 B) + N * Entry (80 B), alinhado a 0x400 como no MK300.fwsc
    data_cursor = 0x0400
    body_chunks: list[tuple[int, bytes]] = []
    entry_records: list[bytes] = []

    for name, etype, eid, payload, encrypt in entries_spec:
        eaddr = data_cursor
        elen = len(payload)
        ealign = align_up(elen, SECTOR_ALIGN)
        ecrc = crc16_xmodem(payload)
        if encrypt:
            stored = xor_jl_addr(payload, eaddr, key=0x980F)
            enc_len = elen
        else:
            stored = payload
            enc_len = 0
        padded = stored + b"\xff" * (ealign - elen)
        body_chunks.append((eaddr, padded))
        data_cursor += ealign

        ent = bytearray(80)
        struct.pack_into("<HHIIIIII", ent, 0, etype, eid, ecrc, eaddr, elen, ealign, 0, enc_len)
        ent[64:80] = name.encode("ascii")[:16].ljust(16, b"\x00")
        entry_records.append(bytes(ent))

    total_len = data_cursor
    h0 = bytearray(64)
    # Fields: crc@0, version@2, file_len@4, file_count@8, unk1@10, unk2@12
    struct.pack_into("<HHIHHI", h0, 0, 0, 0x22EC, total_len, len(entries_spec), 0x0004, SECTOR_ALIGN)
    h0[16:32] = b"AC792N".ljust(16, b"\x00")
    hcrc = crc16_xmodem(bytes(h0[2:64]))
    struct.pack_into("<H", h0, 0, hcrc)

    s80 = jl_lfsr(0xFFFF, 80)
    ufw = bytearray(b"\xff" * total_len)
    ufw[0:64] = bytes(a ^ b for a, b in zip(h0, s80[:64]))
    for idx, ent in enumerate(entry_records):
        off = 64 + idx * 80
        ufw[off : off + 80] = bytes(a ^ b for a, b in zip(ent, s80))
    for addr, chunk in body_chunks:
        ufw[addr : addr + len(chunk)] = chunk

    return bytes(ufw)


def verify_fwsc_roundtrip(
    fwsc_bytes: bytes,
    expected_app_bin: bytes,
    expected_boot_prefix: bytes | None = None,
) -> dict[str, str | int]:
    ufw = strip_fwsc_wrapper(fwsc_bytes)
    s80 = jl_lfsr(0xFFFF, 80)
    h0 = bytes(a ^ b for a, b in zip(ufw[:64], s80[:64]))
    hdr_crc, hdr_ver, hdr_flen, hdr_fcnt, _, hdr_align = struct.unpack_from("<HHIHHI", h0, 0)
    calc_hdr_crc = crc16_xmodem(h0[2:64])
    if hdr_crc != calc_hdr_crc:
        raise ValueError(f"JLUFW header CRC mismatch: {hdr_crc:#06x} != {calc_hdr_crc:#06x}")
    if len(ufw) != hdr_flen:
        raise ValueError(f"UFW length mismatch: {len(ufw)} != {hdr_flen}")
    chip = h0[16:32].split(b"\x00", 1)[0].decode("ascii")
    if chip != "AC792N":
        raise ValueError(f"Unexpected chip_name: {chip!r}")

    flash_payload = None
    for idx in range(hdr_fcnt):
        off = 64 + idx * 80
        ent = bytes(a ^ b for a, b in zip(ufw[off : off + 80], s80))
        _, _, ecrc, eaddr, elen, _, _, eenc_len = struct.unpack_from("<HHIIIIII", ent, 0)
        name = ent[64:80].split(b"\x00", 1)[0].decode("ascii")
        raw_p = ufw[eaddr : eaddr + elen]
        dec_p = xor_jl_addr(raw_p, eaddr) if eenc_len > 0 else raw_p
        calc_ecrc = crc16_xmodem(dec_p)
        if ecrc != calc_ecrc:
            raise ValueError(f"Entry {name} CRC mismatch: {ecrc:#06x} != {calc_ecrc:#06x}")
        if name == "flash.bin":
            flash_payload = dec_p

    if flash_payload is None:
        raise ValueError("flash.bin missing in JLUFW container")
    if expected_boot_prefix is not None and flash_payload[:APP_AREA_HEAD_OFF] != expected_boot_prefix:
        raise ValueError("Protected boot/config region (0x000000..0x005FFF) was altered")

    s_head1 = jl_lfsr((((0x0020) >> 2) & 0xFFFF) ^ 0x980F, 32)
    app_ent = bytes(a ^ b for a, b in zip(flash_payload[APP_AREA_HEAD_OFF + 32 : APP_AREA_HEAD_OFF + 64], s_head1))
    ent_hcrc = struct.unpack_from("<H", app_ent, 30)[0]
    if ent_hcrc != crc16_xmodem(app_ent[0:30]):
        raise ValueError("app.bin SYD entry hcrc mismatch")
    _, app_len, _, app_dcrc = struct.unpack_from("<IIIH", app_ent, 16)
    enc_app = flash_payload[APP_BIN_FLASH_OFF : APP_BIN_FLASH_OFF + app_len]
    dec_app = xor_jl_addr(enc_app, 0x00000120, key=0x980F)
    if crc16_xmodem(dec_app) != app_dcrc:
        raise ValueError("app.bin payload CRC mismatch")
    if dec_app != expected_app_bin:
        raise ValueError("Round-trip decoded app.bin differs from input app.bin")

    return {
        "chip": chip,
        "version": f"0x{hdr_ver:04x}",
        "align": hdr_align,
        "ufw_bytes": len(ufw),
        "fwsc_bytes": len(fwsc_bytes),
        "app_bytes": len(dec_app),
        "app_crc": f"0x{app_dcrc:04x}",
        "fwsc_sha256": hashlib.sha256(fwsc_bytes).hexdigest(),
    }


def main() -> int:
    parser = argparse.ArgumentParser(description="Offline JLUFW/.fwsc packer for AC792N (FW-01)")
    parser.add_argument("--app-bin", required=True, help="Path to flat app.bin")
    parser.add_argument("--out-ufw", required=True, help="Output stripped .ufw path")
    parser.add_argument("--out-fwsc", required=True, help="Output .fwsc path")
    parser.add_argument(
        "--base-fwsc",
        default="",
        help="Official .fwsc to preserve boot/config region (0x000000..0x005FFF)",
    )
    parser.add_argument("--verify", action="store_true", help="Run round-trip CRC/content verification")
    args = parser.parse_args()

    boot_prefix: bytes | None = None
    if args.base_fwsc:
        boot_prefix = extract_official_boot_prefix(Path(args.base_fwsc))

    app_path = Path(args.app_bin)
    app_bin = app_path.read_bytes()
    if len(app_bin) == 0:
        print("FAIL: app.bin vazio", file=sys.stderr)
        return 1
    if len(app_bin) > APP_MAX_BIN_BYTES:
        print(
            f"FAIL: app.bin ({len(app_bin)} B) excede limite da particao PRCT ({APP_MAX_BIN_BYTES} B)",
            file=sys.stderr,
        )
        return 1

    ufw = pack_ufw(app_bin, boot_prefix=boot_prefix)
    fwsc = add_fwsc_wrapper(ufw)

    out_ufw = Path(args.out_ufw)
    out_fwsc = Path(args.out_fwsc)
    out_ufw.parent.mkdir(parents=True, exist_ok=True)
    out_fwsc.parent.mkdir(parents=True, exist_ok=True)
    out_ufw.write_bytes(ufw)
    out_fwsc.write_bytes(fwsc)

    if args.verify:
        info = verify_fwsc_roundtrip(fwsc, app_bin, expected_boot_prefix=boot_prefix)
        boot_tag = "boot=preserved(0x0000-0x5FFF)" if boot_prefix is not None else "boot=stub"
        print(
            f"[PACK-FWSC] OK chip={info['chip']} {boot_tag} app={info['app_bytes']}B "
            f"crc={info['app_crc']} ufw={info['ufw_bytes']}B fwsc={info['fwsc_bytes']}B "
            f"sha256={info['fwsc_sha256'][:16]}..."
        )
    return 0


if __name__ == "__main__":
    raise SystemExit(main())
