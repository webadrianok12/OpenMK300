# mk300-custom — Custom DSP & Firmware Workspace (M-VAVE MK-300)

Workspace Spec-Driven com **engenharia de loop autônomo** preparado para o Antigravity trabalhar em duas trilhas paralelas:

- **Trilha A (`core-dsp/` + `pc-harness/`):** motor DSP 100% portável em Rust `#![no_std]` (`48 kHz`, `f32`, cadeia livre de 16 slots + split paralelo A/B + Gate, Compressor, SubOctaver e PitchShifter) validado por testes numéricos e audição real no PC.
- **Trilha B (`firmware_dump/` + `specs/SPEC_FASE_1.md`):** triagem *read-only* do arquivo `.fwsc` oficial da MK-300 e inventário físico da PCB antes de tocar em qualquer código embarcado (`fw-mk300/`).

## Pré-requisitos (Linux / WSL2)

- Rust toolchain (`rustup`, `cargo`)
- Python 3.10+ com `numpy` e `scipy` (`pip install numpy scipy`)
- Para Trilha B (`.fwsc`): `xxd`, `strings`, `binwalk` (opcional, script Python cobre o básico)

## Como começar (2 minutos)

1. Descompacte e inicialize o repositório Git:
   ```bash
   cd mk300-custom
   git init && git add . && git commit -m "chore: bootstrap mk300-custom workspace"
   ```
2. *(Opcional)* Coloque o firmware oficial `.fwsc` da MK-300 em `firmware_dump/`.
3. *(Recomendado)* Grave um WAV seco do seu baixo (`48 kHz`, mono, `float32`, ~10s tocando E1, A1, D2 + uma frase curta) em `fixtures/bass_real.wav`. Se não tiver agora, o loop gera uma fixture sintética via `scripts/generate_fixture.py`.
4. Dispare o Antigravity com o prompt abaixo:

```text
Leia AGENTS.md, LOOP_PROTOCOL.md e DEMANDS.md.
Execute o loop autônomo começando pela primeira demanda pendente que tiver entrada disponível (se firmware_dump/ estiver vazio, pule HW-01 temporariamente e comece em DSP-01 até atingir o primeiro portão [HITL]).
Use as skills em skills/ quando aplicável, siga estritamente os disjuntores e nunca altere critérios de aprovação do verify_dsp.py ou verify.sh.
```
