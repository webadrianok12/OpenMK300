# FW_MEMORY_CPU_AUDIT.md — Auditoria de Memória e Orçamento de CPU (`FW-02`)

> **Escopo:** Medições reais extraídas de `out/fw-mk300/mk300_fw.elf` e `out/fw-mk300/app.bin` compilados com `clang -target pi32v2 -mcpu=r3 -O2` (`fw-mk300/tools/audit_footprint.py`), combinadas com o orçamento teórico do `AC792N` @ `360 MHz` (`docs/HARDWARE.md`) e os benchmarks medidos no PC (`PROGRESS.md`).

---

## 1. Footprint Medido no ELF `pi32v2` (`out/fw-mk300/mk300_fw.elf`)

| Seção / Métrica | Tamanho Medido (B) | Limite no Alvo | Ocupação | Localização |
|---|---:|---:|---:|---|
| `.text` | `30,796` B (`30.07 KiB`) | — | — | SDRAM (`0x18000120+`) |
| `.rodata` | `2,045` B (`2.00 KiB`) | — | — | SDRAM |
| `.data` | `16` B | — | — | SDRAM |
| `.bss` (`NOLOAD`) | `3,156,188` B (`3,082.21 KiB`) | — | — | SDRAM |
| **Imagem Flash (`app.bin`)** | **`32,860` B** (`32.09 KiB`) | `1,302,240` B (`PRCT`) | **`2.52%`** | Flash SPI (`+0x6120`) |
| **Total SDRAM (`app` + `.bss`)** | **`3,189,045` B** (`3.04 MiB`) | `8,388,320` B (`8 MiB`) | **`38.02%`** | SDRAM DDR1 (`0x18000120+`) |

### Maiores Símbolos Estáticos
- `g_dsp_chain` (`DspChain`, 16 slots com `union` de todos os blocos): **`~3,155,904` B (`3,081.9 KiB`)**
  - O tamanho é dominado por `DspAmpNam` (`weights[16384]` = `64 KiB` + `wn_ring[16][2048]` = `128 KiB`, ~`192.6 KiB` por slot × `16` slots).
  - `DspCabIR` (`ir_parts[32][128]` + `fdl[32][128]` `dsp_cpx_t` = `64 KiB`) e `DspPitchShifter` / `DspSubOctaver` / `DspTuner` (`ring[4096]`, ~`18 KiB`) são menores que `DspAmpNam` na `union`.
- `g_audio_block` (`float[64]`): **`256` B**
- `g_audio_stats`: **`28` B**
- `g_fw_info`: **`16` B**

### Estratégia SRAM vs. SDRAM
1. **`g_dsp_chain` (~3.01 MiB) reside obrigatoriamente em SDRAM DDR1** (`0x18000120..0x187FFFFF`), deixando **~4.96 MiB** livres na SDRAM para buffers gráficos (`LVGL`/`JLVG`), DMA e futuros recursos (`FW-03`/`FW-04`).
2. **SRAM interna** (onde `app.bin` oficial posiciona stacks `usp`/`ssp` em `0x00104f2c`) fica reservada para stacks de tarefas críticas de `uC/OS`, descritores DMA de áudio e buffers de bloco de 64 amostras (`256` B).
3. *Oportunidade futura (sem alterar `core-dsp/` agora):* caso seja necessário reduzir o `.bss` para `< 500 KiB`, os grandes buffers de `DspAmpNam` e `DspCabIR` podem ser movidos para um pool estático de 1–2 instâncias ativas na SDRAM.

---

## 2. Orçamento de CPU (`AC792N` @ `360 MHz`, `48000 Hz`, bloco de 64 amostras)

- **Janela de tempo real por bloco (`64` amostras @ `48000 Hz`):** `64 / 48000 = 1.333 ms` (`1,333.3 µs`).
- **Orçamento bruto de ciclos por core (`360 MHz`):** `360,000,000 × (64 / 48000) = 480,000` ciclos/bloco (**`7,500` ciclos/amostra**).
- **Observações factuais de complexidade (rig padrão `fw_audio.c`):**
  - `NoiseGate` + `Compressor` + `GainEQ` + `Split/Merge`: custo O(1) por amostra (~dezenas de ops `f32` HW).
  - `SubOctaver` + `Tuner` (YIN 8x decimado): custo amortizado por *hop*, com janela circular em `f32`.
  - `CabIR` (KissFFT radix-2 `N=128`, até 32 partições): 1 FFT direta + até 32 MACs complexos de 128 bins + 1 IFFT por bloco de 64 amostras.
  - `AmpNAM` (WaveNet/LSTM Lite até `16,384` pesos): principal consumidor de CPU e banda de memória em SDRAM (dependente de acertos em cache L1/L2).
- **Ressalva obrigatória:** Os benchmarks medidos até o momento (`< 200 ms` para 10s no PC; ex.: `live_rig` `~2.32%` CPU no PC, `nam` `161 ms`/10s) são em host x86-64. O ciclo exato no `AC792N` (`pi32v2`, FPU `fprev1` + DDR1 `250 MHz`) só será medido empiricamente quando houver execução em silício/hardware controlado (`FW-05` `[HITL]`).
