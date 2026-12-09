# fw-mk300 — Firmware Customizado MK-300 (`AC792N` / `pi32v2`)

Base freestanding em C99 para o SoC JieLi **`AC792N` (`WL83`)**, compilada exclusivamente com `clang -target pi32v2 -mcpu=r3` (FPU hardware `f32`, sem `double`, sem `malloc`, sem `libc`).

## Comandos Offline

```bash
make -C fw-mk300 verify
```

Artefatos gerados em `out/fw-mk300/`:
- `mk300_fw.elf` — ELF32 `pi32v2` linkado em `0x18000120` (SDRAM)
- `app.bin` — binário plano
- `mk300_custom.ufw` — container `JLUFW` (`AC792N`) com CRC-16/XMODEM
- `mk300_custom.fwsc` — imagem empacotada validada offline por round-trip

> **Aviso de Segurança:** Este diretório gera e valida imagens **apenas offline**. Nenhum comando realiza gravação/flash USB, serial ou SPI.
