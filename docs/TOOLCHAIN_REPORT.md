# Relatório de Validação da Toolchain `pi32v2` (`HW-01d`)

> **Escopo:** Instalação local da toolchain oficial JieLi para Linux x86-64 em `tools/jieli-toolchain/` (ignorada por `.gitignore`), disassembly real de `app.bin` e `usb_hid_ota.bin`, e teste de fumaça C99 freestanding `f32` com FPU em hardware em `out/hw01d_smoke/`. Nenhuma operação USB/serial/SPI executada e nenhum código criado em `core-dsp/`, `pc-harness/` ou `fw-mk300/`.

---

## 1. Toolchain Instalada e Flags Suportadas

- **Origem:** `https://pkgman.jieliapp.com/s/linux-toolchain` (`24.8 MiB`, arquivo XZ)
- **Diretório local:** `tools/jieli-toolchain/jieli-linux-toolchains-20260730.1/`
- **Versões literais:**
  - `common/bin/clang`: `clang version 4.0.1 () ()` / `LLVM version 4.0.1` (`Registered Targets: pi32, pi32v2, q32s`)
  - `common/bin/objdump` & `common/bin/objcopy`: utilitários LLVM 4.0.1 (`llvm object file dumper` / `llvm object copy utility`)
  - `pi32v2/bin/ld`: `GNU ld (GNU Binutils) 2.26.51.20160621`
  - Wrappers por target: `pi32/bin/{cc,cxx,ld,nm,ar}`, `pi32v2/bin/{cc,cxx,ld,nm,ar,strip}`, `q32s/bin/{cc,cxx,ld,nm,ar}`, além de `common/bin/{lto-wrapper,lto-ar,llvm-link,LLVMgold.so}`.
- **CPUs e Atributos (`clang -target pi32v2 -mcpu=help`):**
  - CPUs disponíveis: `generic`, `r1`/`r1s`, `r2`/`r2s`/`r2v1..r2v3s`, `r3`/`r3s`/`r3v1..r3v3s`, `r4`/`r4s`/`r4v1..r4v3s`, `r5`/`r5s`.
  - Features disponíveis: `fprev1` (HW FP `float` apenas), `fprev2` (HW FP `float` e `double`), `cordic`, `simd`, `secext`, `full-rep`, `instrev1..3`, `round-64`.
- **Comportamento empírico de FPU por `-mcpu`:**
  - `-target pi32v2 -mcpu=r1` / `r2`: `float` gera *soft-float* (`goto __addsf3`).
  - `-target pi32v2 -mcpu=r3`: habilita **FPU HW `float` (`fprev1`)** nativamente (`r0 = r0 + r1 (f)`, `3f e5 00 01`), mantendo `double` em *soft-double* (`goto __adddf3`).
  - `-target pi32v2 -mcpu=r4`: habilita **FPU HW `float` e `double` (`fprev2`)** (`r1_r0 = r1_r0 + r3_r2 (f)`).
  - `-target q32s`: rejeita `-mcpu=r3` (`argument unused`) e gera *soft-float* (`goto __addsf3`) mesmo com `+fprev1` (`e_machine = 0xf2`, incompatível com os binários do MK-300).

---

## 2. Disassembly Real de `app.bin` e `usb_hid_ota.bin`

O `common/bin/objdump` (LLVM 4.0.1) não possui flag `-b binary`, exigindo contêiner ELF (`e_machine = 0xf1` observado nos objetos `ELF32-pi32v2`). Os primeiros `512` bytes de `usb_hid_ota.bin` (`vma=0x18000000`) e os primeiros `514` bytes de `app.bin` (`vma=0x18000120`, incluindo os 2 bytes finais da instrução `41 ea 00 30` em `0x1800031e`) foram encapsulados em `out/hw01d_smoke/{app_head514,ota_head512}.elf` e desmontados com:
```bash
tools/jieli-toolchain/jieli-linux-toolchains-20260730.1/common/bin/objdump -d -mcpu=r3 <arquivo.elf>
```
- **Resultado em `app_head514.elf`:** **`0` instruções `<unknown>`** (no corte exato de `512` bytes ocorriam `2` bytes finais `41 ea` pertencentes à instrução de 32 bits `0x1800031e: 41 ea 00 30` `[r3+4] = 0x0`).
- **Resultado em `ota_head512.elf`:** **`0` instruções `<unknown>`** com `-mcpu=r2`, `r3` e `r4` (`-mcpu=r5` apresentou `1` `<unknown>`).

### Trecho Literal — Boot de `app.bin` (`0x18000120..0x180001aa`)
```text
18000120:    04 81             	goto 2 <_start+0x4 : 18000124 >
18000122:    80 00             	rts
18000124:    ee ff 2c 4f 10 00 	sp = 1068844
1800012a:    ed ff 2c 4f 10 00 	ssp = 1068844
18000130:    80 ff 5c 01 00 00 	call 348 <_start+0x172 : 18000292 >
18000136:    c0 ff 2c 3f 10 00 	r0 = 1064748
1800013c:    41 20             	r1 = 0
1800013e:    c2 ff 54 39 00 00 	r2 = 14676
18000144:    c3 ff 70 fd 11 00 	r3 = 1178992
...
18000192:    c0 ff 34 93 13 18 	r0 = 403936052 <_start+0x139214 : 18139334 >
18000198:    c1 ff 00 00 10 00 	r1 = 1048576
1800019e:    c2 ff 2c 3f 00 00 	r2 = 16172
180001a4:    80 ff 12 01 00 00 	call 274 <_start+0x19C : 180002bc >
```

### Trecho Literal — Boot de `usb_hid_ota.bin` (`0x18000000..0x18000038`)
```text
18000000:    03 16             	r3 = r0
18000002:    c0 ff cb 2f f7 63 	r0 = 1677144011 <_start+0x4BF72FCA : 63f72fca >
18000008:    ed ff 20 9d 00 18 	ssp = 402693408
1800000e:    ee ff 20 a3 00 18 	sp = 402694944
18000014:    c0 ff 20 99 00 18 	r0 = 402692384 <_start+0x9920 : 18009920 >
1800001a:    41 20             	r1 = 0
1800001c:    c2 ff a0 4a 00 00 	r2 = 19104
18000022:    a2 a2             	r2 = r2 >> 2
18000024:    02 03             	rep 2 r2 {
18000026:    81 05             		[r0++=4] = r1
                               	}
18000028:    f2 5d             	if (r2 != 0) goto -6 <_start+0x24 : 18000024 >
1800002a:    30 16             	r0 = r3
1800002c:    e0 ff 2c 53 00 18 	reti = 402674476
18000032:    81 00             	rti
```

### Confirmação de FPU em Hardware no Próprio `app.bin` (`0x1807ff4c..0x1807ff6a`)
```text
1807ff4c:    3f e5 02 01       	r0 = r0 * r1 (f)
1807ff50:    60 e0 7c 15       	r1 = 0x3F000000
1807ff54:    3f e5 00 01       	r0 = r0 + r1 (f)
1807ff58:    3f e5 1f 00       	r0 = ftoi(r0) (trunc)
1807ff64:    c0 ff 44 ac 00 00 	r0 = 44100
```
**Conclusão da variante:** `-target pi32v2 -mcpu=r3` (ou `r4`) desmonta integralmente o código de boot e as instruções FPU do `app.bin` e `usb_hid_ota.bin`. `-mcpu=r3` é a linha de base segura compatível com `fprev1` (`f32` HW FPU).

---

## 3. Smoke Test C99 DSP Freestanding (`out/hw01d_smoke/dsp_smoke.c`)

### Comandos Executados
```bash
TC="tools/jieli-toolchain/jieli-linux-toolchains-20260730.1"
"$TC/common/bin/clang" -target pi32v2 -mcpu=r3 -std=c99 -ffreestanding -fno-builtin -fno-common -O2 -Wall -Wextra -Werror -c out/hw01d_smoke/dsp_smoke.c -o out/hw01d_smoke/dsp_smoke.o
"$TC/pi32v2/bin/ld" -nostdlib -T out/hw01d_smoke/smoke.ld out/hw01d_smoke/dsp_smoke.o -o out/hw01d_smoke/dsp_smoke.elf
"$TC/pi32v2/bin/ld" -nostdlib --oformat binary -T out/hw01d_smoke/smoke.ld out/hw01d_smoke/dsp_smoke.o -o out/hw01d_smoke/dsp_smoke.bin
# Também via objcopy (exige exatamente uma flag -j por invocação):
"$TC/common/bin/objcopy" -O binary -j .text out/hw01d_smoke/dsp_smoke.elf out/hw01d_smoke/dsp_smoke.text.bin
```
*(Também validado com `-O3`: `dsp_smoke_o3.o` produziu `0` símbolos indefinidos em `nm -u`.)*

### Critério 1 — Zero libc / `malloc` / OS (`nm dsp_smoke.elf`)
```text
18000174 T _start
18000120 T dsp_biquad_process_64
18000210 b g_buf
180001f4 d g_state
```
Nenhum símbolo indefinido (`U`) e zero chamadas externas.

### Critério 2 — Zero *soft-float* / *soft-double* + FPU Hardware Real (`objdump -d -mcpu=r3 dsp_smoke.elf`)
```text
dsp_biquad_process_64:
18000120:    7c 04             	[--sp] = {rets, r12-r4}
18000122:    50 ec 04 21       	r3_r2 = d[r0+20]
18000126:    d0 ec 00 81       	r8 = [r0+16]
1800012a:    d0 ec 0c 90       	r9 = [r0+12]
1800012e:    d0 ec 08 a0       	r10 = [r0+8]
18000132:    d0 ec 04 b0       	r11 = [r0+4]
18000136:    d0 ec 00 c0       	r12 = [r0+0]
1800013a:    47 20             	r7 = 0
1800013c:    d8 ec 12 47       	r4 = [r1+r7]
18000140:    3f e5 c2 54       	r5 = r12 * r4 (f)
18000144:    3f e5 20 25       	r2 = r2 + r5 (f)
18000148:    d8 ec 13 27       	[r1+r7] = r2
1800014c:    3f e5 a2 54       	r5 = r10 * r4 (f)
18000150:    3f e5 82 62       	r6 = r8 * r2 (f)
18000154:    3f e5 b2 44       	r4 = r11 * r4 (f)
18000158:    3f e5 92 22       	r2 = r9 * r2 (f)
1800015c:    3f e5 41 22       	r2 = r4 - r2 (f)
18000160:    3f e5 30 22       	r2 = r3 + r2 (f)
18000164:    c7 24             	r7 += 4
18000166:    3f e5 51 36       	r3 = r5 - r6 (f)
1800016a:    a7 f8 e7 01       	if (r7 != 256) goto -50 <dsp_biquad_process_64+0x1C : 1800013c >
1800016e:    50 ec 05 21       	d[r0+20] = r3_r2
18000172:    5c 04             	{pc, r12-r4} = [sp++]
```
Todas as 9 operações `f32` do laço executam diretamente na FPU em hardware (`(f)`), sem chamadas a `__addsf3`, `__mulsf3`, `__adddf3` ou `__muldf3`.

### Critério 3 — Binário Plano Gerado
- `out/hw01d_smoke/dsp_smoke.bin` (`ld --oformat binary`): **`240` bytes** (`0x00000000`: `7c04 50ec 0421 d0ec 0081 d0ec 0c90 d0ec...`).
- `out/hw01d_smoke/dsp_smoke.text.bin` (`objcopy -O binary -j .text`): **`210` bytes** (`0xd2`).
- `out/hw01d_smoke/dsp_smoke.data.bin` (`objcopy -O binary -j .data`): **`28` bytes** (`0x1c`).

---

## 4. Veredito Go/No-Go para Fase 2 (`core-dsp` em C99 vs. Rust)

- **Status da toolchain `pi32v2`:** **GO** — A toolchain oficial Linux x86-64 da JieLi (`Clang/LLVM 4.0.1`, `-target pi32v2 -mcpu=r3`) funciona nativamente no workspace sem `sudo`, desmonta `app.bin` e `usb_hid_ota.bin` com `0` erros e gera código C99 freestanding 100% em FPU hardware `f32`.
- **Decisão arquitetural pendente para o portão `[HITL]`:** `AGENTS.md` e `specs/SPEC_FASE_2.md` definem atualmente a Fase 2 (`core-dsp/` + `pc-harness/`) em **Rust `#![no_std]`**, porém `rustc` não tem backend `pi32v2`. A adoção de **C99 freestanding em `core-dsp/`** (compilável no PC para o `pc-harness` via `cc`/FFI e na pedaleira via `clang -target pi32v2 -mcpu=r3` sem reescrever o motor DSP) **ou** a manutenção de Rust na Fase 2 com posterior espelhamento para C99 requer decisão explícita do humano antes de iniciar `DSP-01`.

**Status:** `HW-01d` concluída. **EXECUÇÃO PARADA no portão `[HITL]` (`HW-02`)**.
