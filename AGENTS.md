# AGENTS.md — Projeto MK-300 Custom DSP & Firmware

## Arquitetura Obrigatória
- `core-dsp/`: **C99 freestanding** (`-std=c99 -ffreestanding -fno-builtin`), zero dependências de OS, hardware ou libc (`<math.h>`, `<stdlib.h>`, `<stdio.h>` proibidos), exportando C-ABI limpa (`float` / `f32`), compilável nativamente no PC e cruzada com `clang -target pi32v2 -mcpu=r3` (FPU hardware).
- `pc-harness/`: Runner CLI em **C99** (WAV → WAV + benchmark; áudio em tempo real no PC na etapa `DSP-08`). Nunca colocar lógica DSP aqui.
- `fw-mk300/`: **PROIBIDO** criar ou editar código embarcado até existir `docs/HARDWARE.md` aprovado pelo humano.

## Leis de Áudio em Tempo Real (Invioláveis em `core-dsp`)
1. Taxa fixa: **48000 Hz**. Precisão estrita: **`float` (`f32`)** (proibido `double` / *soft-double* em qualquer caminho de áudio).
2. **Zero alocação dinâmica** (sem `malloc`, `calloc`, `realloc`, `free`). Todos os buffers são arrays fixos pré-alocados.
3. **Zero locks, I/O, libc ou chamadas de OS** dentro de `process` / `process_sample`.
4. Tamanho de bloco padrão: **32 ou 64 amostras**.
5. Sem `NaN` ou `Inf` na saída (sanitizar divisões, filtros e realimentações).

## Segurança de Hardware & Anti-Alucinação
- **NUNCA** execute comandos de escrita/flash USB, serial ou SPI sem confirmação explícita do humano.
- **NUNCA** invente registradores, pinos, offsets, datasheets ou modelos de chip. Todo fato de hardware exige evidência literal (output de CLI, arquivo real ou confirmação humana).

## Regra Anti-Reward-Hacking
- **PROIBIDO** afrouxar tolerâncias em `scripts/verify_dsp.py`, desativar checagens em `scripts/verify.sh`, alterar `fixtures/` ou silenciar testes para forçar aprovação no loop.
- Se um critério parecer fisicamente impossível ou ambíguo, pare, marque `[!]` (`BLOCKED`) e reporte ao humano.
