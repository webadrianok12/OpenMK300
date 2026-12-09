# OpenMK300 — Open-Source Bass DSP, Custom Firmware & Web Editor for M-VAVE MK-300

An open-source, bass-focused custom firmware ecosystem, C99 freestanding DSP engine, and browser-based visual editor for the **M-VAVE MK-300** multi-effects pedal (JieLi AC792N / WL83 SoC).

> **Safety Status (`NO-GO` on Physical Flashing):** All firmware builds, DSP engines, and UI simulations in this repository are currently developed and validated **100% offline**. Do not flash any binary onto a physical MK-300 unit unless you have a verified full SPI NOR flash backup and hardware recovery path.

---

## Vision & Goals

The stock MK-300 packs capable hardware—a 32-bit `pi32v2` processor with hardware FPU (`AC792N` / `WL83`), 8 MiB SPI NOR Flash, external SDRAM, a 3.5" (`480×320`) color LCD, 4 footswitches, XLR L/R and P10 L/R outputs, and USB-MIDI—but its factory firmware limits deep bass routing, custom neural amp modeling workflows, and stage-focused visual clarity.

This project aims to replace the stock application layer with a deterministic, low-latency, bass-first signal chain and a minimalist stage interface:

1. **Modular 16-Slot Bass DSP Engine (`core-dsp/`):**
   - Written in portable, zero-allocation **C99** running at **48 kHz**.
   - Supports parallel **A/B Split & Merge** routing for preserving clean low-end alongside processed/wet paths.
   - Built-in bass-oriented blocks: **Noise Gate (`GATE`)**, **Compressor (`COMP`)**, **Sub-Octaver (`OCT`)**, **Pitch Shifter (`PITCH`)**, **Bass Synth (`SYNTH`)**, **Neural Amp Model loader (`NAM` / `.mknam`)**, **Impulse Response Cabinet loader (`CAB` / `.wav`)**, and **Chromatic Tuner (`TUNER`)**.
2. **Freestanding `pi32v2` Custom Firmware (`fw-mk300/`):**
   - Compiled directly for the AC792N (`pi32v2` ISA with hardware single-precision FPU) while preserving the factory bootloader region (`0x000000–0x005FFF`).
   - Implements the USB-MIDI (`Sinco-Midi`, `VID=0x4C4A`, `PID=0x4155`, Bulk EP4 `0x84`/`0x04`) transport and 7-bit SysEx protocol for real-time parameter control, preset storage, and `.mknam`/IR transfers.
3. **Minimalist Stage UI (`UI-01` / `UI-02`):**
   - High-contrast dark stage layout showing **only active/present blocks** in the chain (no empty-slot clutter, no on-screen volume bars).
   - **4-Footswitch Adaptive Navigation:** outer footswitches (`FS1` / `FS4`) scroll horizontally through the chain, while inner footswitches (`FS2` / `FS3`) toggle Active/Bypass on the focused blocks—adapting automatically to compact pedals (2 side-by-side), wide pedals (1 full-width), stacked `AMP` + `CAB` combos, and paired `A/B` split tracks (up to `4+4`), plus an on-demand dedicated Tuner screen.
4. **Browser-Based Visual Editor & Stage Simulator (`web-editor/`):**
   - Interactive drag-and-drop 16-slot pedalboard editor, scene manager (`S1–S4`), `.nam` / `.wav` IR converter, WebMIDI SysEx bridge, and a real-time `480×320` Stage Display Simulator.
5. **PC Real-Time Audio Harness (`pc-harness/`):**
   - Desktop test rig and benchmark suite for auditioning and profiling the exact C99 DSP chain offline.

---

## Hardware Reverse-Engineering Status (Read-Only Analysis)

All hardware findings so far come exclusively from non-destructive static analysis of factory firmware artifacts (`app.bin`, `usb_hid_ota.bin`, `00_flash.bin`, `.fwsc`):

### Confirmed (`CONFIRMED`)
- **SoC & ISA:** JieLi AC792N (`WL83`), `pi32v2` architecture with hardware FPU (`-mfpu` / `f` instructions) and multi-core `cnum` synchronization.
- **Memory & Storage:** 8 MiB SPI NOR Flash via `SFC`/`SPI0` (`0x00fe0200` / `0x00fe0280`), bootloader preserved at `0x000000–0x005FFF`, `vm_sfc` parameter/preset persistence.
- **USB-MIDI Transport:** `Sinco-Midi` (`VID=0x4C4A`, `PID=0x4155`), Bulk IN `EP4` (`0x84`) and Bulk OUT `EP4` (`0x04`), `wMaxPacketSize = 64`, standard 4-byte USB-MIDI Event Packets feeding the SysEx dispatcher.
- **Display & Analog Inputs:** `IIC` (`0x00fc3a00`) driving the `480×320` RGB565 (`307,200 B`) display pipeline; `GPADC` (`0x00fc4000`) scanning analog channels `0..7` alongside `SPI2` (`0x00fc2800`).

### Open / Needs Hardware Verification (`OPEN`)
- **Audio Hardware Path (`ALNK` / `AUDIO_ADC` / `AUDIO_DAC`):** Literal MMIO/DMA/ISR addresses for the audio codec/I2S bus are resolved indirectly at runtime and have not yet been confirmed on physical hardware (including whether `XLR L/R`, `P10 L/R`, and USB audio streams can be routed independently as a multi-bus mixer).
- **Physical Pinout:** Exact GPIO mappings (`IO_PORT*`) for the 4 footswitches, panel buttons, LEDs, and LCD reset/backlight pins.
- **Hardware OTA Recovery Trigger:** Exact physical button/pin condition inside `uboot.boot` that forces entry into USB HID OTA recovery mode (`05_ota.bin`) without needing an external SPI flash programmer.

---

## How to Contribute (Hardware & Firmware Help Wanted!)

If you own an **M-VAVE MK-300**, have an external **SPI NOR flash programmer** (e.g., CH341A / XGecu with SOP8 clip), and want to help bridge the gap from offline simulation to real hardware, contributions are very welcome:

1. **Full 8 MiB SPI Flash Dump & PCB Photos:**
   - High-resolution photos of both sides of the MK-300 mainboard (identifying the SPI flash chip, audio codec/op-amps, LCD controller, and test pads) plus a verified full flash backup structure.
2. **GPIO & Footswitch Pin Mapping:**
   - Continuity/logic-analyzer tracing of the 4 footswitches, rotary encoders/buttons, expression jack, and LCD control lines back to the AC792N pins.
3. **Audio Codec / I2S (`ALNK`) & Output Bus Tracing:**
   - Identifying whether the MK-300 uses an external I2S codec or the internal AC792N DAC/ADC, and how `XLR L/R` and `P10 L/R` are wired.
4. **Bootloader OTA Entry Discovery:**
   - Identifying the button combination or test-pad state at power-on that triggers USB OTA recovery mode.

---

## Repository Structure

- `core-dsp/` — Freestanding C99 48 kHz modular bass DSP engine (`GATE`, `COMP`, `OCT`, `PITCH`, `SYNTH`, `NAM`, `CAB`, `TUNER`, `SPLIT`/`MERGE`) and unit tests.
- `fw-mk300/` — `pi32v2` firmware target, USB-MIDI SysEx handler, flash storage layer, stage UI state machine, and `.fwsc` image packager/validator.
- `web-editor/` — TypeScript + Vite web editor, WebMIDI transport, `.nam`/IR loader, and `480×320` Stage Display Simulator.
- `pc-harness/` — Offline desktop audio rig and real-time CPU benchmark suite.
- `docs/` — Architecture specs, hardware reverse-engineering notes (`HARDWARE.md`, `FW_DRIVER_DISCOVERY.md`), flashing safety plan (`FW_FLASH_PLAN.md`), and UI specification (`UI_ANAGRAM.md`).
- `scripts/` — End-to-end offline verification pipeline (`./scripts/verify.sh`).
