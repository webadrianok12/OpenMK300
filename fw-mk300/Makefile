ROOT_DIR := ..
TC_DIR   := $(ROOT_DIR)/tools/jieli-toolchain/jieli-linux-toolchains-20260730.1
CC       := $(TC_DIR)/common/bin/clang
LD       := $(TC_DIR)/pi32v2/bin/ld
NM       := $(TC_DIR)/pi32v2/bin/nm
OBJCOPY  := $(TC_DIR)/common/bin/objcopy
OBJDUMP  := $(TC_DIR)/common/bin/objdump
PYTHON   := python3

OUT_DIR  := $(ROOT_DIR)/out/fw-mk300
OBJ_DIR  := $(OUT_DIR)/obj
LD_SCRIPT := linker/ac792n_sdram.ld

CORE_DSP_DIR := $(ROOT_DIR)/core-dsp
CFLAGS := -target pi32v2 -mcpu=r3 -std=c99 -ffreestanding -fno-builtin -fno-common \
          -O2 -Wdouble-promotion -Wall -Wextra -Werror -Iinclude -I$(CORE_DSP_DIR)/include

FW_SRCS  := $(wildcard src/*.c)
DSP_SRCS := $(wildcard $(CORE_DSP_DIR)/src/*.c)

FW_OBJS  := $(patsubst src/%.c,$(OBJ_DIR)/fw/%.o,$(FW_SRCS))
DSP_OBJS := $(patsubst $(CORE_DSP_DIR)/src/%.c,$(OBJ_DIR)/core_dsp/%.o,$(DSP_SRCS))
OBJS     := $(FW_OBJS) $(DSP_OBJS)

ELF  := $(OUT_DIR)/mk300_fw.elf
BIN  := $(OUT_DIR)/app.bin
UFW  := $(OUT_DIR)/mk300_custom.ufw
FWSC := $(OUT_DIR)/mk300_custom.fwsc

FORBIDDEN_SYMS := \b(malloc|calloc|realloc|free|printf|fprintf|puts|__adddf3|__subdf3|__muldf3|__divdf3|__addsf3|__subsf3|__mulsf3|__divsf3|__extendsfdf2|__truncdfsf2)\b

.PHONY: all verify clean audit

all: $(FWSC)

FW_HDRS := $(wildcard include/*.h)

$(OBJ_DIR)/fw/%.o: src/%.c $(FW_HDRS)
	@mkdir -p $(OBJ_DIR)/fw
	$(CC) $(CFLAGS) -c $< -o $@

$(OBJ_DIR)/core_dsp/%.o: $(CORE_DSP_DIR)/src/%.c
	@mkdir -p $(OBJ_DIR)/core_dsp
	$(CC) $(CFLAGS) -c $< -o $@

$(ELF): $(OBJS) $(LD_SCRIPT)
	$(LD) -nostdlib -T $(LD_SCRIPT) $(OBJS) -o $@

$(BIN): $(ELF)
	$(LD) -nostdlib --oformat binary -T $(LD_SCRIPT) $(OBJS) -o $@

BASE_FWSC := $(ROOT_DIR)/firmware_dump/MK300.fwsc

$(FWSC): $(BIN) tools/pack_fwsc.py $(BASE_FWSC)
	$(PYTHON) tools/pack_fwsc.py --app-bin $(BIN) --base-fwsc $(BASE_FWSC) --out-ufw $(UFW) --out-fwsc $(FWSC) --verify

audit: $(ELF) $(BIN)
	@echo "[FW] Auditando simbolos ELF pi32v2..."
	@if $(NM) $(ELF) | grep -E '$(FORBIDDEN_SYMS)'; then \
		echo "FAIL: simbolo proibido (alloc/libc/soft-float/soft-double) detectado em $(ELF)"; \
		exit 1; \
	fi
	@if $(NM) -u $(ELF) | grep -E '^\s*U\s+'; then \
		echo "FAIL: simbolo indefinido detectado em $(ELF)"; \
		exit 1; \
	fi
	@echo "[FW] Auditando disassembly FPU (-mcpu=r3)..."
	@$(OBJDUMP) -d -mcpu=r3 $(ELF) | grep -q "(f)" || { echo "FAIL: nenhuma instrucao FPU hardware (f) encontrada"; exit 1; }
	@$(PYTHON) tools/audit_footprint.py $(ELF) $(BIN) --objdump $(OBJDUMP) --nm $(NM)
	@echo "[FW] Audit OK: 0 simbolos proibidos/indefinidos, FPU HW f32 ativa, footprint dentro dos limites."

verify: all audit

clean:
	rm -rf $(OUT_DIR)
