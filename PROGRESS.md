# PROGRESS.md — Memória Operacional do Loop

> Mantenha este arquivo enxuto e factual. Registre apenas decisões, métricas reais e bloqueios para evitar context-rot entre sessões.

## Estado Atual
- **Fase ativa:** Fase 1 — Descoberta de Hardware (aguardando `[HITL]` `HW-02`)
- **Última demanda concluída:** `HW-01`
- **Bloqueios abertos:** Portão `[HITL]` `HW-02` — aguardando foto da PCB e decisão Go/No-Go humana

## Log de Iterações
### [2026-12-08] `HW-01` — Iteração 1/6
- **Hipótese / Ação:** Triagem estática 100% *read-only* de `firmware_dump/MK300.fwsc` via `scripts/triage_fwsc.py` (stdlib Python) e consolidação de evidências literais em `docs/FW_TRIAGE_REPORT.md`.
- **Comando de verificação:** `./scripts/verify.sh HW-01` (com `.venv/bin` no `PATH` para geração inicial de fixtures em `fixtures/`)
- **Resultado:** PASS (`exit 0` — `PASS: HW-01 (relatorio gerado; aguarde gate HITL HW-02)`). Métricas literais: `1359668` bytes, SHA-256 `ae52fe4d60f40f36e840c82cf9c0b5d05b00a71ce9d24b908b225a7ee89585b9`; entropia em 332 blocos de 4 KB: min `5.106298` (`0x00143000`), média `7.895896`, max `7.959172` (`0x00045000`), `5` blocos `< 7.0`, `10` entre `7.0..7.8`, `317` `> 7.8`; assinaturas literais `hAC792N_STORY` (`0x00000423`), config SDRAM/clock (`0x00006106..0x00006364`), `usb_hid_ota.bin` (`0x001450c4`), `Sinco-Midi` / `Jieli Technolog` / `USB Composite Devic` (UTF-16LE em `0x0014b365..0x0014b60c`) e trailer `JLUFW` (`0x0014bf24`).
- **Próximo passo:** **PARAR no portão `[HITL]` (`HW-02`)** aguardando foto da PCB (SoC, Flash SPI, SDRAM/PSRAM, Codec de áudio, driver LCD) e aprovação humana.

<!-- Modelo de entrada:
### [YYYY-MM-DD] <ID_DEMANDA> — Iteração N/6
- **Hipótese / Ação:** ...
- **Comando de verificação:** `./scripts/verify.sh <ID>`
- **Resultado:** PASS / FAIL (colar métricas principais)
- **Próximo passo:** ...
-->
