<div align="center">

# 🎸 OpenMK300

**Open-Source Bass DSP, Custom Firmware & Visual Web Editor for the M-VAVE MK-300**

[![SoC](https://img.shields.io/badge/SoC-JieLi%20AC792N%20%2F%20WL83-1f6feb?style=for-the-badge)](docs/HARDWARE.md)
[![DSP](https://img.shields.io/badge/DSP-C99%20Freestanding%2048kHz%20f32-2ea043?style=for-the-badge)](core-dsp/)
[![Editor](https://img.shields.io/badge/Web%20Editor-TypeScript%20%2B%20WebMIDI-8957e5?style=for-the-badge)](web-editor/)
[![Flash Status](https://img.shields.io/badge/Hardware%20Flash-NO--GO%20(Offline%20Only)-d1242f?style=for-the-badge)](docs/FW_FLASH_PLAN.md)
[![Help Wanted](https://img.shields.io/badge/Contributors-Hardware%20%26%20FW%20Welcome-f59e0b?style=for-the-badge)](#how-to-contribute)

*Unlocking low-latency, bass-first signal chains, neural amp modeling (`.nam`), parallel A/B routing, and a minimalist stage UI on the M-VAVE MK-300.*

[Vision](#-vision--architecture) · [Signal Chain](#-bass-first-signal-chain) · [Quick Start](#-quick-start-offline-today) · [Hardware Status](#-hardware-reverse-engineering-status) · [How to Contribute](#how-to-contribute)

</div>

---

> [!WARNING]
> **Safety Status (`NO-GO` on Physical Flashing):** All firmware builds, DSP kernels, and UI simulations in this repository are developed and verified **100% offline**. **Do not flash** any binary onto a physical MK-300 unless you have a verified full 8 MiB SPI NOR flash backup and an external hardware recovery path.

---

## 🎯 Vision & Architecture

The stock **M-VAVE MK-300** ships with capable hardware—a 32-bit `pi32v2` CPU with hardware FPU (`AC792N` / `WL83`), 8 MiB SPI NOR Flash, external DDR1 SDRAM, a 3.5" (`480×320`) color LCD, 4 footswitches, XLR L/R + P10 L/R outputs, and USB-MIDI—but the factory firmware limits deep bass routing, custom neural modeling workflows, and stage readability.

**OpenMK300** replaces the stock application layer with four modular components:

| Component | Tech Stack | What It Does |
| :--- | :--- | :--- |
| **[`core-dsp/`](core-dsp/)** | C99 freestanding (`f32`, zero `malloc`) | Deterministic **48 kHz** 16-slot modular bass DSP engine with parallel A/B split/merge |
| **[`fw-mk300/`](fw-mk300/)** | `clang -target pi32v2 -mcpu=r3` | Custom firmware target, USB-MIDI SysEx, `vm_sfc` storage, stage UI, `.fwsc` packager |
| **[`web-editor/`](web-editor/)** | TypeScript + Vite + WebMIDI | Drag-and-drop pedalboard editor, `.nam`/`.wav` IR loader, and **`480×320` Stage UI Simulator** |
| **[`pc-harness/`](pc-harness/)** | C99 + WAV / Live Audio | Desktop test rig and real-time CPU benchmark suite for offline auditioning |

---

## 🎛️ Bass-First Signal Chain

Designed specifically for electric bass—preserving fundamental sub-lows via parallel **A/B Split & Merge** while processing grit, synth, or amp/cab modeling:

```mermaid
flowchart LR
    IN(["🎸 Bass In\n48 kHz f32"]) --> GATE["Noise Gate"]
    GATE --> COMP["Bass Comp\n(HPF Sidechain)"]
    COMP --> SPLIT{"Split A/B"}
    SPLIT -->|"Path A (Low-End)"| OCT["Sub-Octaver\n/ Clean"]
    SPLIT -->|"Path B (Wet)"| SYNTH["Bass Synth /\nPitch Shifter"]
    OCT --> MERGE(("Merge\nPhase/Mix"))
    SYNTH --> MERGE
    MERGE --> NAM["Amp NAM\n(.mknam)"]
    NAM --> CAB["Cab IR\n(.wav 1024-2048)"]
    CAB --> OUT(["🔊 XLR / P10 Out"])
```

- **Built-in DSP Blocks:** `GATE` · `COMP` · `OCT` (OC-2/OC-5 style) · `PITCH` (YIN + WSOLA) · `SYNTH` (PolyBLEP + Moog Ladder) · `NAM` (WaveNet/LSTM Lite `.mknam`) · `CAB` (Partitioned FFT IR) · `TUNER` (< ±1 cent down to B0 `30.8 Hz`).
- **Minimalist Stage UI (`480×320`):** Dark, high-contrast stage view showing **only active/present blocks** (no empty slots, no on-screen volume clutter). Outer footswitches (`FS1`/`FS4`) scroll the chain; inner footswitches (`FS2`/`FS3`) toggle Active/Bypass; holding `FS4` opens the dedicated Tuner screen.

---

## ⚡ Quick Start (Offline Today)

You don't need an MK-300 hooked up to hack on the DSP engine, firmware build, or Web Editor:

```bash
# 1. Run the full offline verification suite (DSP + pi32v2 firmware + Web Editor)
./scripts/verify.sh FW-10

# 2. Launch the Web Editor & 480x320 Stage UI Simulator locally
cd web-editor
npm install
npm run dev
```

<details>
<summary><strong>What <code>./scripts/verify.sh FW-10</code> validates</strong></summary>

- Cross-compiles `core-dsp/` + `fw-mk300/` with `clang -target pi32v2 -mcpu=r3` (`0` undefined symbols, `0` `malloc`/libc calls, hardware FPU `f32` verified).
- Packs & validates `.fwsc` / `.ufw` deterministically while preserving the factory bootloader (`0x000000–0x005FFF`).
- Runs all C unit tests (`fw-mk300` + `core-dsp`), the `pc-harness` live rig + 10s real-time CPU benchmark, and `web-editor` Vitest + Vite production build.

</details>

---

## 🔍 Hardware Reverse-Engineering Status

All hardware facts below were extracted via **100% read-only static disassembly** of the official firmware (`app.bin`, `usb_hid_ota.bin`, `00_flash.bin`, `.fwsc`)—see [`docs/HARDWARE.md`](docs/HARDWARE.md) and [`docs/FW_DRIVER_DISCOVERY.md`](docs/FW_DRIVER_DISCOVERY.md) for exact offsets.

| Subsystem | Status | Key Findings |
| :--- | :---: | :--- |
| **SoC & ISA** | ✅ `CONFIRMED` | JieLi `AC792N` (`WL83`), `pi32v2` (`-mcpu=r3`), hardware `f32` FPU, dual-core (`cnum`), DDR1 SDRAM @ `0x18000000` |
| **Flash & `SFC`** | ✅ `CONFIRMED` | 8 MiB SPI NOR via `0x00fe0200` / `0x00fe0280`, page `256 B` (`0x81`), sector `4 KiB` (`0x20`), boot preserved `0x000000–0x005FFF` |
| **USB-MIDI** | ✅ `CONFIRMED` | `Sinco-Midi` (`VID=0x4C4A`, `PID=0x4155`), Bulk IN `EP4` (`0x84`) / OUT `EP4` (`0x04`), `wMaxPacketSize=64`, SIE `0x00fd1142..48` |
| **Display & Analog** | ✅ `CONFIRMED` | `IIC` (`0x00fc3a00`) driving `480×320` RGB565 (`307,200 B`); `GPADC` (`0x00fc4000`) ch `0..7` + `SPI2` (`0x00fc2800`) |
| **Audio Path (`ALNK`/`DAC`/`ADC`)** | ⏳ `OPEN` | Indirect/runtime resolution; needs hardware probing to confirm internal DAC vs. external I2S codec & `XLR`/`P10`/`USB` multi-bus routing |
| **Physical Pinout (`IO_PORT*`)** | ⏳ `OPEN` | Exact GPIO pins for the 4 footswitches, encoders, LEDs, expression jack, and LCD reset/backlight |
| **Hardware OTA Trigger** | ⏳ `OPEN` | Exact button/pad condition in `uboot.boot` to force USB HID OTA recovery mode (`05_ota.bin`) without an SPI clip |

---

## <a id="how-to-contribute"></a>🤝 How to Contribute (Hardware & Firmware Help Wanted!)

We are at the exact bridge between **100% verified offline software** and **first real-hardware bring-up**. If you own an **M-VAVE MK-300** (especially with an external **SPI NOR flash programmer** like CH341A / XGecu + SOP8 clip, logic analyzer, or oscilloscope), you can make a massive impact:

| Priority | Help Needed | Details |
| :---: | :--- | :--- |
| **P0** | **PCB Photos & 8 MiB Flash Dump** | High-res photos of both sides of the MK-300 PCB (identifying the SPI flash IC, audio codec/op-amps, LCD controller, and test pads) |
| **P0** | **OTA Recovery Button Combo** | Finding the power-on key/pad combination that enters USB OTA mode (`VID=0x4C4A`, `PID=0x4155`) for brick-proof recovery |
| **P1** | **Audio Codec / `ALNK` & Output Bus** | Tracing whether audio uses an external I2S codec or internal DAC/ADC, and whether `XLR L/R` & `P10 L/R` can be driven independently |
| **P1** | **GPIO & Footswitch Pinout** | Mapping `FS1–FS4`, rotary encoders, panel buttons, and LCD control lines to `AC792N` `IO_PORT*` pins |
| **P2** | **DSP & Web Editor Features** | New C99 bass effects (`core-dsp/`), UI polish (`web-editor/`), or `.nam`/IR workflow improvements |

> **Interested?** Open an **Issue** or **Pull Request** with your PCB photos, continuity notes, or code changes—and always keep hardware safety (`NO-GO` without a verified flash backup) first!

---

## 📁 Repository Structure

```text
├── core-dsp/      # Freestanding C99 48 kHz modular bass DSP engine + unit tests
├── fw-mk300/      # pi32v2 firmware target, USB-MIDI SysEx, SFC storage, stage UI, .fwsc packager
├── web-editor/    # TypeScript + Vite editor, WebMIDI bridge, 480x320 Stage Display Simulator
├── pc-harness/    # Offline desktop WAV/live audio rig & real-time CPU benchmark
├── docs/          # HARDWARE.md, FW_DRIVER_DISCOVERY.md, FW_FLASH_PLAN.md, UI_ANAGRAM.md
└── scripts/       # End-to-end offline verification pipeline (./scripts/verify.sh)
```
