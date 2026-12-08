#!/usr/bin/env bash
set -euo pipefail

DEMAND="${1:-ALL}"
ROOT_DIR="$(cd "$(dirname "${BASH_SOURCE[0]}")/.." && pwd)"
cd "$ROOT_DIR"

echo "=== [VERIFY] Demanda: $DEMAND ==="

# 1. Garante fixtures sinteticas caso nao existam
if [[ ! -f "fixtures/bass_test.wav" || ! -f "fixtures/bass_a1_55hz.wav" ]]; then
  echo "[1/5] Gerando fixtures de audio 48kHz..."
  python3 scripts/generate_fixture.py
fi

# Para HW-01, valida apenas o relatorio de triagem
if [[ "$DEMAND" == "HW-01" ]]; then
  test -s "docs/FW_TRIAGE_REPORT.md" || { echo "FAIL: docs/FW_TRIAGE_REPORT.md ausente ou vazio"; exit 1; }
  echo "PASS: HW-01 (relatorio gerado; aguarde gate HITL HW-02)"
  exit 0
fi

# 2. Auditoria estatica de leis de tempo real em core-dsp/src
echo "[2/5] Auditando invariantes no_std / zero-f64 / zero-alloc em core-dsp/src..."
if [[ ! -d "core-dsp/src" ]]; then
  echo "FAIL: core-dsp/src ainda nao existe"
  exit 1
fi

if ! grep -Rq '#!\[no_std\]' core-dsp/src/lib.rs; then
  echo "FAIL: core-dsp/src/lib.rs precisa declarar #![no_std]"
  exit 1
fi

# Busca usos proibidos fora de blocos de teste unitario
if grep -REn '(^|[^a-zA-Z0-9_])(f64|Vec<|Box<|String|println!|eprintln!)([^a-zA-Z0-9_]|$)' core-dsp/src/ | grep -v 'test'; then
  echo "FAIL: encontrado tipo/macro proibido (f64/alloc/IO) em core-dsp/src/"
  exit 1
fi

# 3. Compilacao e testes unitarios Cargo
echo "[3/5] Rodando cargo test e build release..."
cargo test --workspace
cargo build --release -p pc-harness

HARNESS="target/release/pc-harness"
mkdir -p out

# 4. Validacao de audio conforme demanda
echo "[4/5] Validando audio via verify_dsp.py..."
case "$DEMAND" in
  DSP-01)
    "$HARNESS" render --preset passthrough --in fixtures/bass_test.wav --out out/passthrough.wav
    python3 scripts/verify_dsp.py fixtures/bass_test.wav out/passthrough.wav passthrough
    ;;
  DSP-02)
    "$HARNESS" render --preset chain_test --in fixtures/bass_test.wav --out out/chain_test.wav
    python3 scripts/verify_dsp.py fixtures/bass_test.wav out/chain_test.wav chain
    ;;
  DSP-03)
    "$HARNESS" render --preset gate --in fixtures/bass_test.wav --out out/gate.wav
    python3 scripts/verify_dsp.py fixtures/bass_test.wav out/gate.wav gate
    ;;
  DSP-04)
    "$HARNESS" render --preset comp --in fixtures/bass_test.wav --out out/comp.wav
    python3 scripts/verify_dsp.py fixtures/bass_test.wav out/comp.wav comp
    ;;
  DSP-05)
    "$HARNESS" render --preset octaver --in fixtures/bass_a1_55hz.wav --out out/octaver_a1.wav
    python3 scripts/verify_dsp.py fixtures/bass_a1_55hz.wav out/octaver_a1.wav octaver
    ;;
  DSP-06)
    "$HARNESS" render --preset pitch --in fixtures/bass_a1_55hz.wav --out out/pitch_a1.wav
    python3 scripts/verify_dsp.py fixtures/bass_a1_55hz.wav out/pitch_a1.wav pitch_up
    ;;
  DSP-07|ALL)
    "$HARNESS" render --preset octaver --in fixtures/bass_a1_55hz.wav --out out/octaver_a1.wav
    python3 scripts/verify_dsp.py fixtures/bass_a1_55hz.wav out/octaver_a1.wav octaver
    ;;
  *)
    echo "Demanda desconhecida: $DEMAND"
    exit 2
    ;;
esac

# 5. Benchmark de CPU (10s de audio em < 200ms)
echo "[5/5] Benchmark de performance real-time..."
if [[ "$DEMAND" == "DSP-05" || "$DEMAND" == "DSP-06" || "$DEMAND" == "ALL" ]]; then
  START_MS=$(date +%s%3N)
  "$HARNESS" bench --preset octaver --seconds 10
  END_MS=$(date +%s%3N)
  ELAPSED=$((END_MS - START_MS))
  echo "Tempo bench 10s: ${ELAPSED} ms (limite: 200 ms)"
  if (( ELAPSED > 200 )); then
    echo "FAIL: benchmark excedeu 200 ms (${ELAPSED} ms)"
    exit 1
  fi
fi

echo "=== PASS: $DEMAND ==="
