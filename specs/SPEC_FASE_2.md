# SPEC_FASE_2 — Motor DSP Portável (`core-dsp`)

## Requisitos de Arquitetura (`core-dsp`)
- Workspace Cargo com dois membros: `core-dsp` (lib `#![no_std]`) e `pc-harness` (binário `std`).
- `Chain<const N: usize>` com `N = 16` slots fixos pré-alocados.
- Cada slot pode instanciar qualquer variante de `EffectSlot`:
  `Empty`, `NoiseGate`, `Compressor`, `SubOctaver`, `PitchShifter`, `GainEq`.
- **Roteamento paralelo A/B:** suporte a bloco de split/merge em qualquer ponto da cadeia (ex.: `Gate -> Comp -> Split(A: Dry | B: SubOctaver) -> Merge(mix, invert_phase)`).
- **Auditoria `no_std` e zero `f64`:** nenhuma função de `core-dsp` pode depender de `std`, `alloc` ou operações *soft-double* (`__aeabi_d*` / `f64`).

## Interface CLI do `pc-harness` (para o loop)
O binário `pc-harness` deve suportar ao menos:
```bash
pc-harness render --preset <passthrough|chain_test|gate|comp|octaver|pitch> --in <input.wav> --out <output.wav>
pc-harness bench  --preset <octaver|chain_test> --seconds 10
pc-harness live   --preset <octaver>   # apenas em DSP-07
```

## Especificação dos Efeitos

### 1. `NoiseGate` (`DSP-03`)
- Histerese real: `open_threshold_db` > `close_threshold_db` (evita tremedeira no decay da nota).
- Parâmetros: `open_db`, `close_db`, `attack_ms`, `hold_ms`, `release_ms`, `floor_db`.
- Transições suavizadas em rampa linear/exponencial (zero *clicks*).

### 2. `Compressor` (`DSP-04`)
- Detector RMS/Peak com filtro passa-alta opcional no *sidechain* (`sc_hpf_hz`, ex.: 80–120 Hz) para não esmagar o ataque quando o subgrave (E1 = 41.2 Hz) bate forte.
- Parâmetros: `threshold_db`, `ratio`, `attack_ms`, `release_ms`, `makeup_db`, `sc_hpf_hz`, `mix`.

### 3. `SubOctaver` (`DSP-05`) — Estilo Analógico (OC-2 / MXR)
Otimizado para contrabaixo (41 Hz a 250 Hz):
1. Ramo de detecção: filtro passa-baixa de 2ª/4ª ordem (~160–220 Hz) para isolar a fundamental.
2. Detector de cruzamento de zero (*zero-crossing*) com histerese + trava de período mínimo (evita falsos disparos em harmônicos).
3. Flip-flop digital gerando onda quadrada em `f0 / 2` (`Sub -1`) e `f0 / 4` (`Sub -2`).
4. Filtro passa-baixa musical na onda gerada (~180–350 Hz) para timbre redondo e gordo.
5. Multiplicação pelo *envelope follower* rápido do sinal seco (preserva a dinâmica da palhetada/pizzicato).
6. Parâmetros: `dry_level`, `sub1_level`, `sub2_level`, `tone_hz`.

### 4. `PitchShifter` (`DSP-06`) — Monofônico (YIN + PSOLA)
- Detecção de período via algoritmo **YIN** (ou CMNDF) em janela adequada a graves (suportar até ~40 Hz).
- Síntese por overlap-add síncrono ao pitch (PSOLA / WSOLA) com janela Hann.
- Suporte a deslocamento em semitons (`-12` a `+12`, foco em `+12` oitava acima e `-1` a `-5` drop tuning) + controle `mix`.

## Critérios Numéricos de Aceitação (`scripts/verify_dsp.py`)
Rodando sobre `fixtures/bass_test.wav` (48 kHz, mono, `f32`):
- **Integridade:** 0 ocorrências de `NaN`/`Inf`; pico máximo `<= 0.99`; RMS > `0.0001`.
- **Latência do `SubOctaver`:** `<= 3.0 ms` (medida no envelope).
- **Tracking `SubOctaver` (`Sub -1` em 100% wet):** razão `f0_wet / f0_dry` entre **0.48 e 0.52** (±4%).
- **Tracking `PitchShifter` (+12 semitons, 100% wet):** razão `f0_wet / f0_dry` entre **1.92 e 2.08**.
- **Performance (CPU):** `pc-harness bench --seconds 10` (480.000 amostras em blocos de 64) concluído em **< 200 ms** no PC.
