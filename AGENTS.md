# AGENTS.md — Projeto MK-300 Custom DSP & Firmware

## Arquitetura Obrigatória
- `core-dsp/`: Rust `#![no_std]`, zero dependências de OS ou hardware, exporta C-ABI (`staticlib` + `rlib`) quando necessário.
- `pc-harness/`: Runner CLI (WAV → WAV) e áudio em tempo real no PC (`cpal`). Nunca colocar lógica DSP aqui.
- `fw-mk300/`: **PROIBIDO** criar ou editar código embarcado até existir `docs/HARDWARE.md` aprovado pelo humano.

## Leis de Áudio em Tempo Real (Invioláveis em `core-dsp`)
1. Taxa fixa: **48000 Hz**. Precisão estrita: **`f32`** (proibido `f64` / *soft-double* em qualquer caminho de áudio).
2. **Zero alocação dinâmica** (`#![no_std]`, sem `alloc`, sem `Vec`, sem `Box`, sem `String`). Todos os buffers são arrays fixos pré-alocados.
3. **Zero locks, I/O ou `panic!`** dentro de `process(&mut self, buf: &mut [f32])` ou `process_sample`.
4. Tamanho de bloco padrão: **32 ou 64 amostras**.
5. Sem `NaN` ou `Inf` na saída (sanitizar divisões, filtros e realimentações).

## Segurança de Hardware & Anti-Alucinação
- **NUNCA** execute comandos de escrita/flash USB, serial ou SPI sem confirmação explícita do humano.
- **NUNCA** invente registradores, pinos, offsets, datasheets ou modelos de chip. Todo fato de hardware exige evidência literal (output de CLI, arquivo real ou confirmação humana).

## Regra Anti-Reward-Hacking
- **PROIBIDO** afrouxar tolerâncias em `scripts/verify_dsp.py`, desativar checagens em `scripts/verify.sh`, alterar `fixtures/` ou silenciar testes para forçar aprovação no loop.
- Se um critério parecer fisicamente impossível ou ambíguo, pare, marque `[!]` (`BLOCKED`) e reporte ao humano.
