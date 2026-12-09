#!/usr/bin/env bash
set -euo pipefail

DEMAND="${1:-ALL}"
ROOT_DIR="$(cd "$(dirname "${BASH_SOURCE[0]}")/.." && pwd)"
cd "$ROOT_DIR"

PYTHON_BIN="python3"
if [[ -x ".venv/bin/python3" ]]; then
  PYTHON_BIN=".venv/bin/python3"
fi

TC_DIR="tools/jieli-toolchain/jieli-linux-toolchains-20260730.1"
PI32_CLANG="$TC_DIR/common/bin/clang"
PI32_LD="$TC_DIR/pi32v2/bin/ld"
PI32_NM="$TC_DIR/pi32v2/bin/nm"

echo "=== [VERIFY] Demanda: $DEMAND ==="

# 1. Garante fixtures sinteticas caso nao existam
if [[ ! -f "fixtures/bass_test.wav" || ! -f "fixtures/bass_a1_55hz.wav" ]]; then
  echo "[1/5] Gerando fixtures de audio 48kHz..."
  "$PYTHON_BIN" scripts/generate_fixture.py
fi

# Para HW-01, valida apenas o relatorio de triagem
if [[ "$DEMAND" == "HW-01" ]]; then
  test -s "docs/FW_TRIAGE_REPORT.md" || { echo "FAIL: docs/FW_TRIAGE_REPORT.md ausente ou vazio"; exit 1; }
  echo "PASS: HW-01 (relatorio gerado; aguarde gate HITL HW-02)"
  exit 0
fi

# Para FW-01, valida build cruzado pi32v2, auditoria nm/FPU e empacotamento offline JLUFW/.fwsc
if [[ "$DEMAND" == "FW-01" ]]; then
  echo "[FW-01] Compilando fw-mk300 (pi32v2 -mcpu=r3), auditando nm/FPU e validando empacotamento offline..."
  make -C fw-mk300 clean verify
  echo "=== PASS: FW-01 ==="
  exit 0
fi

# Para FW-02, valida integracao core-dsp + fw-mk300, auditoria de memoria/CPU e testes unitarios core-dsp
if [[ "$DEMAND" == "FW-02" ]]; then
  echo "[FW-02] Compilando fw-mk300 + core-dsp (pi32v2 -mcpu=r3), auditando footprint/FPU e empacotando offline..."
  make -C fw-mk300 clean verify
  test -s "docs/FW_MEMORY_CPU_AUDIT.md" || { echo "FAIL: docs/FW_MEMORY_CPU_AUDIT.md ausente ou vazio"; exit 1; }
  echo "[FW-02] Rodando testes unitarios nativos de core-dsp..."
  shopt -s nullglob
  CORE_SRCS=(core-dsp/src/*.c)
  shopt -u nullglob
  gcc -std=c99 -O2 -Wdouble-promotion -Wall -Wextra -Werror -Icore-dsp/include \
    core-dsp/tests/test_core_dsp.c "${CORE_SRCS[@]}" -o out/test_core_dsp
  ./out/test_core_dsp
  echo "=== PASS: FW-02 ==="
  exit 0
fi

# Para FW-03, valida build pi32v2, testes de protocolo SysEx/CRC-16/cenas/telemetria e core-dsp
if [[ "$DEMAND" == "FW-03" ]]; then
  echo "[FW-03] Compilando fw-mk300 (pi32v2 -mcpu=r3), auditando nm/FPU/footprint e empacotando offline..."
  make -C fw-mk300 clean verify
  echo "[FW-03] Rodando testes unitarios de protocolo SysEx 7-bit, CRC-16, cenas, pedal e telemetria..."
  shopt -s nullglob
  CORE_SRCS=(core-dsp/src/*.c)
  shopt -u nullglob
  gcc -std=c99 -O2 -Wdouble-promotion -Wall -Wextra -Werror -Ifw-mk300/include -Icore-dsp/include \
    fw-mk300/tests/test_fw_protocol.c \
    fw-mk300/src/fw_sysex.c fw-mk300/src/fw_transport.c fw-mk300/src/fw_control.c fw-mk300/src/fw_audio.c \
    fw-mk300/src/fw_flash.c fw-mk300/src/fw_store.c fw-mk300/src/fw_upload.c \
    "${CORE_SRCS[@]}" -lm -o out/test_fw_protocol
  ./out/test_fw_protocol
  gcc -std=c99 -O2 -Wdouble-promotion -Wall -Wextra -Werror -Icore-dsp/include \
    core-dsp/tests/test_core_dsp.c "${CORE_SRCS[@]}" -o out/test_core_dsp
  ./out/test_core_dsp
  echo "=== PASS: FW-03 ==="
  exit 0
fi

# Para FW-04, valida build pi32v2, persistencia em Flash (VM/USR), transferencia em blocos NAM/IR e regressao FW-03
if [[ "$DEMAND" == "FW-04" ]]; then
  echo "[FW-04] Compilando fw-mk300 (pi32v2 -mcpu=r3), auditando nm/FPU/footprint e empacotando offline..."
  make -C fw-mk300 clean verify
  echo "[FW-04] Rodando testes de persistencia Flash (CRC-16, A/B, fallback), META/CHUNK NAM/IR e limites..."
  shopt -s nullglob
  CORE_SRCS=(core-dsp/src/*.c)
  shopt -u nullglob
  gcc -std=c99 -O2 -Wdouble-promotion -Wall -Wextra -Werror -Ifw-mk300/include -Icore-dsp/include \
    fw-mk300/tests/test_fw_storage.c \
    fw-mk300/src/fw_sysex.c fw-mk300/src/fw_transport.c fw-mk300/src/fw_control.c fw-mk300/src/fw_audio.c \
    fw-mk300/src/fw_flash.c fw-mk300/src/fw_hal.c fw-mk300/src/fw_sfc.c fw-mk300/src/fw_store.c fw-mk300/src/fw_upload.c \
    "${CORE_SRCS[@]}" -lm -o out/test_fw_storage
  timeout 120 ./out/test_fw_storage
  echo "[FW-04] Regressao: protocolo SysEx/cenas/telemetria (FW-03) e core-dsp..."
  gcc -std=c99 -O2 -Wdouble-promotion -Wall -Wextra -Werror -Ifw-mk300/include -Icore-dsp/include \
    fw-mk300/tests/test_fw_protocol.c \
    fw-mk300/src/fw_sysex.c fw-mk300/src/fw_transport.c fw-mk300/src/fw_control.c fw-mk300/src/fw_audio.c \
    fw-mk300/src/fw_flash.c fw-mk300/src/fw_store.c fw-mk300/src/fw_upload.c \
    "${CORE_SRCS[@]}" -lm -o out/test_fw_protocol
  timeout 120 ./out/test_fw_protocol
  gcc -std=c99 -O2 -Wdouble-promotion -Wall -Wextra -Werror -Icore-dsp/include \
    core-dsp/tests/test_core_dsp.c "${CORE_SRCS[@]}" -o out/test_core_dsp
  timeout 120 ./out/test_core_dsp
  echo "=== PASS: FW-04 ==="
  exit 0
fi

# Para FW-05 [HITL], valida imagem .fwsc/.ufw OFFLINE + suite completa. NUNCA grava na MK-300.
if [[ "$DEMAND" == "FW-05" ]]; then
  echo "[FW-05] Build limpo pi32v2 + auditoria nm/FPU/footprint + empacotamento (offline)..."
  make -C fw-mk300 clean verify
  echo "[FW-05] Validacao estrutural independente da imagem (.fwsc/.ufw, CRCs, particoes, ELF)..."
  "$PYTHON_BIN" fw-mk300/tools/validate_image.py \
    --fwsc out/fw-mk300/mk300_custom.fwsc --ufw out/fw-mk300/mk300_custom.ufw \
    --app-bin out/fw-mk300/app.bin --elf out/fw-mk300/mk300_fw.elf --json out/fw05_image_report.json
  test -s docs/FW_FLASH_PLAN.md || { echo "FAIL: docs/FW_FLASH_PLAN.md ausente"; exit 1; }
  shopt -s nullglob
  CORE_SRCS=(core-dsp/src/*.c)
  shopt -u nullglob
  FWSRC=(fw-mk300/src/fw_sysex.c fw-mk300/src/fw_transport.c fw-mk300/src/fw_control.c fw-mk300/src/fw_audio.c fw-mk300/src/fw_flash.c fw-mk300/src/fw_hal.c fw-mk300/src/fw_sfc.c fw-mk300/src/fw_store.c fw-mk300/src/fw_upload.c)
  for t in test_fw_protocol test_fw_storage; do
    echo "[FW-05] Testes fw-mk300: $t"
    gcc -std=c99 -O2 -Wdouble-promotion -Wall -Wextra -Werror -Ifw-mk300/include -Icore-dsp/include \
      "fw-mk300/tests/$t.c" "${FWSRC[@]}" "${CORE_SRCS[@]}" -lm -o "out/$t"
    timeout 120 "./out/$t"
  done
  echo "[FW-05] Testes core-dsp..."
  gcc -std=c99 -O2 -Wdouble-promotion -Wall -Wextra -Werror -Icore-dsp/include \
    core-dsp/tests/test_core_dsp.c "${CORE_SRCS[@]}" -o out/test_core_dsp
  timeout 120 ./out/test_core_dsp
  echo "[FW-05] Testes web-editor (vitest)..."
  (cd web-editor && timeout 300 npx vitest run)
  echo "=== PASS: FW-05 (validacao offline; NENHUMA gravacao realizada; gravacao fisica = NO-GO ate decisao humana) ==="
  exit 0
fi

# Para FW-07, valida empacotamento preservando boot oficial (0x000000-0x005FFF) e camada SFC VM/USR
if [[ "$DEMAND" == "FW-07" ]]; then
  echo "[FW-07] Build limpo pi32v2 + empacotamento com preservacao de boot oficial (0x000000-0x005FFF)..."
  make -C fw-mk300 clean verify
  echo "[FW-07] Validando integridade byte a byte do boot oficial e CRCs..."
  "$PYTHON_BIN" fw-mk300/tools/validate_image.py \
    --fwsc out/fw-mk300/mk300_custom.fwsc --ufw out/fw-mk300/mk300_custom.ufw \
    --app-bin out/fw-mk300/app.bin --elf out/fw-mk300/mk300_fw.elf --json out/fw07_image_report.json
  shopt -s nullglob
  CORE_SRCS=(core-dsp/src/*.c)
  shopt -u nullglob
  FWSRC=(fw-mk300/src/fw_sysex.c fw-mk300/src/fw_transport.c fw-mk300/src/fw_control.c fw-mk300/src/fw_audio.c fw-mk300/src/fw_flash.c fw-mk300/src/fw_hal.c fw-mk300/src/fw_sfc.c fw-mk300/src/fw_store.c fw-mk300/src/fw_upload.c)
  for t in test_fw_storage test_fw_protocol; do
    echo "[FW-07] Testes fw-mk300: $t"
    gcc -std=c99 -O2 -Wdouble-promotion -Wall -Wextra -Werror -Ifw-mk300/include -Icore-dsp/include \
      "fw-mk300/tests/$t.c" "${FWSRC[@]}" "${CORE_SRCS[@]}" -lm -o "out/$t"
    timeout 120 "./out/$t"
  done
  echo "[FW-07] Regressao core-dsp..."
  gcc -std=c99 -O2 -Wdouble-promotion -Wall -Wextra -Werror -Icore-dsp/include \
    core-dsp/tests/test_core_dsp.c "${CORE_SRCS[@]}" -o out/test_core_dsp
  timeout 120 ./out/test_core_dsp
  echo "=== PASS: FW-07 ==="
  exit 0
fi

# Para FW-08, valida startup/clock/SDRAM, audio 48 kHz/64 amostras desacoplado e integracao DSP/volume pos-cadeia
if [[ "$DEMAND" == "FW-08" ]]; then
  echo "[FW-08] Build limpo pi32v2 + preservacao de boot oficial (0x000000-0x005FFF)..."
  make -C fw-mk300 clean verify
  echo "[FW-08] Validando integridade da imagem offline (.fwsc/.ufw)..."
  "$PYTHON_BIN" fw-mk300/tools/validate_image.py \
    --fwsc out/fw-mk300/mk300_custom.fwsc --ufw out/fw-mk300/mk300_custom.ufw \
    --app-bin out/fw-mk300/app.bin --elf out/fw-mk300/mk300_fw.elf --json out/fw08_image_report.json
  shopt -s nullglob
  CORE_SRCS=(core-dsp/src/*.c)
  shopt -u nullglob
  FWSRC=(fw-mk300/src/fw_sysex.c fw-mk300/src/fw_transport.c fw-mk300/src/fw_control.c fw-mk300/src/fw_audio.c fw-mk300/src/fw_flash.c fw-mk300/src/fw_hal.c fw-mk300/src/fw_sfc.c fw-mk300/src/fw_store.c fw-mk300/src/fw_upload.c)
  for t in test_fw_audio test_fw_storage test_fw_protocol; do
    echo "[FW-08] Testes fw-mk300: $t"
    gcc -std=c99 -O2 -Wdouble-promotion -Wall -Wextra -Werror -Ifw-mk300/include -Icore-dsp/include \
      "fw-mk300/tests/$t.c" "${FWSRC[@]}" "${CORE_SRCS[@]}" -lm -o "out/$t"
    timeout 120 "./out/$t"
  done
  echo "[FW-08] Regressao core-dsp..."
  gcc -std=c99 -O2 -Wdouble-promotion -Wall -Wextra -Werror -Icore-dsp/include \
    core-dsp/tests/test_core_dsp.c "${CORE_SRCS[@]}" -o out/test_core_dsp
  timeout 120 ./out/test_core_dsp
  echo "=== PASS: FW-08 ==="
  exit 0
fi

# Para FW-09, valida transporte USB-MIDI Sinco-Midi (4B CIN 0x04..0x07), laco de controle e integracao web-editor
if [[ "$DEMAND" == "FW-09" ]]; then
  echo "[FW-09] Build limpo pi32v2 + preservacao de boot oficial (0x000000-0x005FFF)..."
  make -C fw-mk300 clean verify
  echo "[FW-09] Validando integridade da imagem offline (.fwsc/.ufw)..."
  "$PYTHON_BIN" fw-mk300/tools/validate_image.py \
    --fwsc out/fw-mk300/mk300_custom.fwsc --ufw out/fw-mk300/mk300_custom.ufw \
    --app-bin out/fw-mk300/app.bin --elf out/fw-mk300/mk300_fw.elf --json out/fw09_image_report.json
  shopt -s nullglob
  CORE_SRCS=(core-dsp/src/*.c)
  shopt -u nullglob
  FWSRC=(fw-mk300/src/fw_sysex.c fw-mk300/src/fw_transport.c fw-mk300/src/fw_usb_midi.c fw-mk300/src/fw_control.c fw-mk300/src/fw_audio.c fw-mk300/src/fw_flash.c fw-mk300/src/fw_hal.c fw-mk300/src/fw_sfc.c fw-mk300/src/fw_store.c fw-mk300/src/fw_upload.c)
  echo "[FW-09] Testes fw-mk300: test_fw_usb_midi (com fw_main)"
  gcc -std=c99 -O2 -Wdouble-promotion -Wall -Wextra -Werror -Ifw-mk300/include -Icore-dsp/include \
    fw-mk300/tests/test_fw_usb_midi.c fw-mk300/src/main.c "${FWSRC[@]}" "${CORE_SRCS[@]}" -lm -o out/test_fw_usb_midi
  timeout 120 ./out/test_fw_usb_midi
  for t in test_fw_audio test_fw_storage test_fw_protocol; do
    echo "[FW-09] Testes fw-mk300: $t"
    gcc -std=c99 -O2 -Wdouble-promotion -Wall -Wextra -Werror -Ifw-mk300/include -Icore-dsp/include \
      "fw-mk300/tests/$t.c" "${FWSRC[@]}" "${CORE_SRCS[@]}" -lm -o "out/$t"
    timeout 120 "./out/$t"
  done
  echo "[FW-09] Regressao core-dsp..."
  gcc -std=c99 -O2 -Wdouble-promotion -Wall -Wextra -Werror -Icore-dsp/include \
    core-dsp/tests/test_core_dsp.c "${CORE_SRCS[@]}" -o out/test_core_dsp
  timeout 120 ./out/test_core_dsp
  echo "[FW-09] Integracao ponta a ponta web-editor <-> fw-mk300 (vitest)..."
  (cd web-editor && timeout 300 npx vitest run)
  echo "=== PASS: FW-09 ==="
  exit 0
fi

# Para UI-01, valida especificacao/base C99 freestanding da UI minimalista Anagram em fw-mk300/.
if [[ "$DEMAND" == "UI-01" ]]; then
  test -s docs/UI_ANAGRAM.md || { echo "FAIL: docs/UI_ANAGRAM.md ausente"; exit 1; }
  echo "[UI-01] Build pi32v2 + auditoria nm/FPU/footprint (fw-mk300 com fw_ui)..."
  make -C fw-mk300 clean verify
  shopt -s nullglob
  CORE_SRCS=(core-dsp/src/*.c)
  shopt -u nullglob
  FWSRC=(fw-mk300/src/fw_sysex.c fw-mk300/src/fw_transport.c fw-mk300/src/fw_usb_midi.c fw-mk300/src/fw_control.c fw-mk300/src/fw_audio.c fw-mk300/src/fw_flash.c fw-mk300/src/fw_hal.c fw-mk300/src/fw_sfc.c fw-mk300/src/fw_store.c fw-mk300/src/fw_upload.c fw-mk300/src/fw_ui.c)
  echo "[UI-01] Executando suite unitaria test_fw_ui..."
  gcc -std=c99 -O2 -Wdouble-promotion -Wall -Wextra -Werror -Ifw-mk300/include -Icore-dsp/include \
    fw-mk300/tests/test_fw_ui.c "${FWSRC[@]}" "${CORE_SRCS[@]}" -lm -o out/test_fw_ui
  timeout 120 ./out/test_fw_ui
  echo "=== PASS: UI-01 (base C99 freestanding Anagram + backend isolado; gravacao fisica = NO-GO) ==="
  exit 0
fi

# Para FW-10 [HITL], auditoria final integrada (fw-mk300 + core-dsp + web-editor). NUNCA grava na MK-300.
if [[ "$DEMAND" == "FW-10" ]]; then
  echo "[FW-10] 1/5 Build limpo pi32v2 + auditoria nm/FPU/footprint + preservacao de boot oficial (0x000000-0x005FFF)..."
  make -C fw-mk300 clean verify
  echo "[FW-10] 2/5 Validando integridade da imagem offline (.fwsc/.ufw, CRCs, boot oficial, ELF)..."
  "$PYTHON_BIN" fw-mk300/tools/validate_image.py \
    --fwsc out/fw-mk300/mk300_custom.fwsc --ufw out/fw-mk300/mk300_custom.ufw \
    --app-bin out/fw-mk300/app.bin --elf out/fw-mk300/mk300_fw.elf --json out/fw10_image_report.json
  test -s docs/FW_FLASH_PLAN.md || { echo "FAIL: docs/FW_FLASH_PLAN.md ausente"; exit 1; }
  test -s docs/FW_DRIVER_DISCOVERY.md || { echo "FAIL: docs/FW_DRIVER_DISCOVERY.md ausente"; exit 1; }
  test -s docs/HARDWARE.md || { echo "FAIL: docs/HARDWARE.md ausente"; exit 1; }
  echo "[FW-10] 3/5 Executando todas as suites fw-mk300..."
  shopt -s nullglob
  CORE_SRCS=(core-dsp/src/*.c)
  shopt -u nullglob
  FWSRC=(fw-mk300/src/fw_sysex.c fw-mk300/src/fw_transport.c fw-mk300/src/fw_usb_midi.c fw-mk300/src/fw_control.c fw-mk300/src/fw_audio.c fw-mk300/src/fw_flash.c fw-mk300/src/fw_hal.c fw-mk300/src/fw_sfc.c fw-mk300/src/fw_store.c fw-mk300/src/fw_upload.c fw-mk300/src/fw_ui.c)
  gcc -std=c99 -O2 -Wdouble-promotion -Wall -Wextra -Werror -Ifw-mk300/include -Icore-dsp/include \
    fw-mk300/tests/test_fw_usb_midi.c fw-mk300/src/main.c "${FWSRC[@]}" "${CORE_SRCS[@]}" -lm -o out/test_fw_usb_midi
  timeout 120 ./out/test_fw_usb_midi
  for t in test_fw_audio test_fw_storage test_fw_protocol test_fw_ui; do
    gcc -std=c99 -O2 -Wdouble-promotion -Wall -Wextra -Werror -Ifw-mk300/include -Icore-dsp/include \
      "fw-mk300/tests/$t.c" "${FWSRC[@]}" "${CORE_SRCS[@]}" -lm -o "out/$t"
    timeout 120 "./out/$t"
  done
  echo "[FW-10] 4/5 Executando suite e benchmark core-dsp + pc-harness..."
  gcc -std=c99 -O2 -Wdouble-promotion -Wall -Wextra -Werror -Icore-dsp/include \
    core-dsp/tests/test_core_dsp.c "${CORE_SRCS[@]}" -o out/test_core_dsp
  timeout 120 ./out/test_core_dsp
  HARNESS_SRCS=(pc-harness/src/*.c)
  gcc -std=c99 -O2 -Wdouble-promotion -Wall -Wextra -Werror -Icore-dsp/include -Ipc-harness/src -Ipc-harness/third_party \
    "${HARNESS_SRCS[@]}" "${CORE_SRCS[@]}" -lpthread -lm -ldl -o out/pc-harness
  ./out/pc-harness render --preset live_rig --in fixtures/bass_a1_55hz.wav --out out/fw10_live_rig_a1.wav
  "$PYTHON_BIN" scripts/verify_dsp.py fixtures/bass_a1_55hz.wav out/fw10_live_rig_a1.wav live_rig
  START_MS=$(date +%s%3N)
  ./out/pc-harness bench --preset octaver --seconds 10
  END_MS=$(date +%s%3N)
  ELAPSED=$((END_MS - START_MS))
  echo "Tempo bench 10s: ${ELAPSED} ms (limite: 200 ms)"
  if (( ELAPSED > 200 )); then
    echo "FAIL: benchmark excedeu 200 ms (${ELAPSED} ms)"
    exit 1
  fi
  echo "[FW-10] 5/5 Executando suite e build web-editor (vitest + tsc/vite)..."
  (cd web-editor && timeout 300 npx vitest run && timeout 300 npm run build)
  echo "=== PASS: FW-10 (auditoria final integrada offline; NENHUMA gravacao realizada; gravacao fisica = NO-GO ate decisao humana) ==="
  exit 0
fi

# 2. Auditoria estatica e cross-compile pi32v2 (C99 freestanding, zero double/alloc/soft-float)
echo "[2/5] Auditando invariantes C99 freestanding / pi32v2 em core-dsp/..."
if [[ ! -d "core-dsp/src" || ! -d "core-dsp/include" ]]; then
  echo "FAIL: core-dsp/src ou core-dsp/include ainda nao existe"
  exit 1
fi

shopt -s nullglob
CORE_SRCS=(core-dsp/src/*.c)
CORE_HDRS=(core-dsp/include/*.h)
shopt -u nullglob

if (( ${#CORE_SRCS[@]} == 0 )); then
  echo "FAIL: nenhum arquivo .c encontrado em core-dsp/src/"
  exit 1
fi

# Rejeita tokens proibidos (double, alloc, stdio/stdlib/math.h) em core-dsp/src e include
if grep -REn '(^|[^a-zA-Z0-9_])(double|malloc|calloc|realloc|free|printf|fprintf|sprintf|snprintf|<stdlib\.h>|<stdio\.h>|<math\.h>)([^a-zA-Z0-9_]|$)' "${CORE_SRCS[@]}" "${CORE_HDRS[@]}"; then
  echo "FAIL: encontrado tipo/funcao/header proibido (double/alloc/libc) em core-dsp/"
  exit 1
fi

if [[ ! -x "$PI32_CLANG" || ! -x "$PI32_NM" ]]; then
  echo "FAIL: toolchain pi32v2 nao encontrada em $TC_DIR"
  exit 1
fi

mkdir -p out/pi32v2_obj
rm -f out/pi32v2_obj/*.o
PI32_OBJS=()
for src in "${CORE_SRCS[@]}"; do
  obj="out/pi32v2_obj/$(basename "${src%.c}").o"
  "$PI32_CLANG" -target pi32v2 -mcpu=r3 -std=c99 -ffreestanding -fno-builtin -fno-common \
    -O2 -Wdouble-promotion -Wall -Wextra -Werror -Icore-dsp/include -c "$src" -o "$obj"
  if "$PI32_NM" "$obj" | grep -E '\b(malloc|calloc|realloc|free|printf|fprintf|puts|__adddf3|__subdf3|__muldf3|__divdf3|__addsf3|__subsf3|__mulsf3|__divsf3|__extendsfdf2|__truncdfsf2)\b'; then
    echo "FAIL: simbolo proibido (alloc/libc/soft-float/soft-double) detectado em $obj"
    exit 1
  fi
  PI32_OBJS+=("$obj")
done
"$PI32_LD" -r "${PI32_OBJS[@]}" -o out/pi32v2_obj/core_dsp_merged.o
if "$PI32_NM" -u out/pi32v2_obj/core_dsp_merged.o | grep -E '^\s*U\s+'; then
  echo "FAIL: simbolo indefinido externo detectado em core_dsp_merged.o (core-dsp deve ser 100% autocontido para pi32v2)"
  exit 1
fi
echo "  pi32v2 cross-compile + nm audit: OK (${#CORE_SRCS[@]} objeto(s))"

# 3. Compilacao nativa no PC, testes unitarios C99 e build do pc-harness
echo "[3/5] Compilando testes unitarios e pc-harness (C99 nativo)..."
mkdir -p out
if [[ -f "core-dsp/tests/test_core_dsp.c" ]]; then
  gcc -std=c99 -O2 -Wdouble-promotion -Wall -Wextra -Werror -Icore-dsp/include \
    core-dsp/tests/test_core_dsp.c "${CORE_SRCS[@]}" -o out/test_core_dsp
  ./out/test_core_dsp
else
  echo "FAIL: core-dsp/tests/test_core_dsp.c ausente"
  exit 1
fi

shopt -s nullglob
HARNESS_SRCS=(pc-harness/src/*.c)
shopt -u nullglob
if (( ${#HARNESS_SRCS[@]} == 0 )); then
  echo "FAIL: nenhum arquivo .c encontrado em pc-harness/src/"
  exit 1
fi

gcc -std=c99 -O2 -Wdouble-promotion -Wall -Wextra -Werror -Icore-dsp/include -Ipc-harness/src -Ipc-harness/third_party \
  "${HARNESS_SRCS[@]}" "${CORE_SRCS[@]}" -lpthread -lm -ldl -o out/pc-harness

HARNESS="out/pc-harness"

# 4. Validacao de audio conforme demanda
echo "[4/5] Validando audio via verify_dsp.py..."
case "$DEMAND" in
  DSP-01)
    "$HARNESS" render --preset passthrough --in fixtures/bass_test.wav --out out/passthrough.wav
    "$PYTHON_BIN" scripts/verify_dsp.py fixtures/bass_test.wav out/passthrough.wav passthrough
    ;;
  DSP-02)
    "$HARNESS" render --preset chain_test --in fixtures/bass_test.wav --out out/chain_test.wav
    "$PYTHON_BIN" scripts/verify_dsp.py fixtures/bass_test.wav out/chain_test.wav chain
    ;;
  DSP-03)
    "$HARNESS" render --preset gate --in fixtures/bass_test.wav --out out/gate.wav
    "$PYTHON_BIN" scripts/verify_dsp.py fixtures/bass_test.wav out/gate.wav gate
    ;;
  DSP-04)
    "$HARNESS" render --preset comp --in fixtures/bass_test.wav --out out/comp.wav
    "$PYTHON_BIN" scripts/verify_dsp.py fixtures/bass_test.wav out/comp.wav comp
    ;;
  DSP-05)
    "$HARNESS" render --preset octaver --in fixtures/bass_a1_55hz.wav --out out/octaver_a1.wav
    "$PYTHON_BIN" scripts/verify_dsp.py fixtures/bass_a1_55hz.wav out/octaver_a1.wav octaver
    ;;
  DSP-06)
    "$HARNESS" render --preset pitch --in fixtures/bass_a1_55hz.wav --out out/pitch_a1.wav
    "$PYTHON_BIN" scripts/verify_dsp.py fixtures/bass_a1_55hz.wav out/pitch_a1.wav pitch_up
    ;;
  DSP-07)
    "$HARNESS" render --preset synth --in fixtures/bass_a1_55hz.wav --out out/synth_a1.wav
    "$PYTHON_BIN" scripts/verify_dsp.py fixtures/bass_a1_55hz.wav out/synth_a1.wav synth
    ;;
  DSP-08)
    "$HARNESS" render --preset cab --in fixtures/bass_a1_55hz.wav --out out/cab_ir_a1.wav
    "$PYTHON_BIN" scripts/verify_dsp.py fixtures/bass_a1_55hz.wav out/cab_ir_a1.wav cab
    ;;
  DSP-09)
    "$HARNESS" render --preset nam --in fixtures/bass_a1_55hz.wav --out out/amp_nam_a1.wav
    "$PYTHON_BIN" scripts/verify_dsp.py fixtures/bass_a1_55hz.wav out/amp_nam_a1.wav nam
    ;;
  DSP-10)
    "$HARNESS" render --preset tuner --in fixtures/bass_a1_55hz.wav --out out/tuner_a1.wav
    "$PYTHON_BIN" scripts/verify_dsp.py fixtures/bass_a1_55hz.wav out/tuner_a1.wav tuner
    ;;
  DSP-11)
    "$HARNESS" render --preset live_rig --in fixtures/bass_a1_55hz.wav --out out/live_rig_a1.wav
    "$PYTHON_BIN" scripts/verify_dsp.py fixtures/bass_a1_55hz.wav out/live_rig_a1.wav live_rig
    "$HARNESS" --list-devices
    "$HARNESS" --live --dummy --preset live_rig --buffer 64 --duration 1
    ;;
  ALL)
    "$HARNESS" render --preset octaver --in fixtures/bass_a1_55hz.wav --out out/octaver_a1.wav
    "$PYTHON_BIN" scripts/verify_dsp.py fixtures/bass_a1_55hz.wav out/octaver_a1.wav octaver
    ;;
  *)
    echo "Demanda desconhecida: $DEMAND"
    exit 2
    ;;
esac

# 5. Benchmark de CPU (10s de audio em < 200ms)
echo "[5/5] Benchmark de performance real-time..."
if [[ "$DEMAND" == "DSP-05" || "$DEMAND" == "DSP-06" || "$DEMAND" == "DSP-07" || "$DEMAND" == "DSP-08" || "$DEMAND" == "DSP-09" || "$DEMAND" == "DSP-10" || "$DEMAND" == "DSP-11" || "$DEMAND" == "ALL" ]]; then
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
