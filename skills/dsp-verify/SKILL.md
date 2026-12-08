# Skill: dsp-verify (Loop Fechado de Verificação DSP)

## Quando usar
Em todas as demandas `DSP-01` até `DSP-07` antes de marcar uma demanda como concluída.

## Procedimento
1. Garanta que existe `fixtures/bass_test.wav` (48 kHz, mono, `float32`). Se não houver `fixtures/bass_real.wav`, gere a fixture sintética rodando `python3 scripts/generate_fixture.py`.
2. Implemente ou ajuste o bloco dentro de `core-dsp/` respeitando `#![no_std]`, zero `alloc`, zero `f64`.
3. Rode o gate único:
   ```bash
   ./scripts/verify.sh <ID_DEMANDA>
   ```
4. Leia integralmente o output JSON do `scripts/verify_dsp.py` e o tempo do benchmark:
   - Se `f0_ratio` falhar no `SubOctaver`: ajuste corte do LPF detector (160–220 Hz), histerese do *zero-crossing* ou trava de período mínimo.
   - Se `latency_ms > 3.0`: reduza ordem do filtro ou tamanho da janela do *envelope follower*.
   - Se `peak > 0.99`: adicione soft-clip/normalização de ganho na saída do efeito.
5. **Proibido** editar `scripts/verify_dsp.py` ou `scripts/verify.sh` para afrouxar limites.
