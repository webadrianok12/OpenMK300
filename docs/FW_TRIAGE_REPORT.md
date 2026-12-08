# Relatório de Triagem Read-Only — `MK300.fwsc` (`HW-01`)

> **Escopo:** Análise estática 100% *read-only* executada com `scripts/triage_fwsc.py` sobre o arquivo oficial em `firmware_dump/`. Nenhuma operação USB, serial ou SPI foi executada. Todos os fatos abaixo são literais, acompanhados de seus respectivos offsets em hexadecimal.

---

## 1. Identificação do Arquivo e Ambiente

- **Arquivo analisado:** `firmware_dump/MK300.fwsc`
- **Arquivos auxiliares ignorados em `firmware_dump/`:** `.gitkeep` (0 bytes) e `MK300.fwsc:Zone.Identifier` (25 bytes, metadado ADS gerado pelo Windows/WSL).
- **Tamanho exato:** `1359668` bytes (`1327.80 KiB` / `1.2967 MiB`, intervalo `0x00000000`–`0x0014bf33`)
- **SHA-256:** `ae52fe4d60f40f36e840c82cf9c0b5d05b00a71ce9d24b908b225a7ee89585b9`
- **Ferramenta principal:** `scripts/triage_fwsc.py` (Python 3.12.3 stdlib)
- **`binwalk`:** Não instalado no ambiente (`/usr/bin/xxd`, `/usr/bin/strings` e `/usr/bin/python3` disponíveis).

---

## 2. Hexdump Literal

### Primeiros 64 bytes (resumo em hex)
```text
72 f1 73 3d 3f 81 68 f8 fa c1 a7 67 ce bf 5b 97 4e 5d 0b 41 e3 cd 27 4e 9c 19 13 26 4c 98 30 60 c0 a1 42 84 08 31 43 86 0c 18 30 60 e1 c2 84 4e 08 10 20 40 80 00 21 63 e7 ce bd 5b 97 0f 3f 5f
```

### Primeiros 512 bytes (`0x00000000`–`0x000001ff`)
```text
00000000: 72 f1 73 3d 3f 81 68 f8  fa c1 a7 67 ce bf 5b 97  |r.s=?.h....g..[.|
00000010: 4e 5d 0b 41 e3 cd 27 4e  9c 19 13 26 4c 98 30 60  |N].A..'N...&L.0`|
00000020: c0 a1 42 84 08 31 43 86  0c 18 30 60 e1 c2 84 4e  |..B..1C...0`...N|
00000030: 08 10 20 40 80 00 21 63  e7 ce bd 5b 97 0f 3f 5f  |.. @..!c...[..?_|
00000040: 9f ff df 9f 1f 92 52 7c  f8 f0 c5 a3 67 ce fd 4f  |......R|....g..O|
00000050: 97 0f 5e 28 78 d1 83 27  4e 9c 19 13 26 4c 98 4d  |..^(x..'N...&L.M|
00000060: 30 60 c0 a1 42 84 08 31  43 86 0c 18 30 60 e1 c2  |0`..B..1C...0`..|
00000070: 84 08 10 20 40 80 00 21  63 e7 ce bd 5b 97 0f 3f  |... @..!c...[..?|
00000080: 5f 9f 58 10 99 a2 eb 28  6e 50 1c e4 c8 90 01 36  |_.X....(nP.....6|
00000090: 23 46 8c fd df 9e 1f 1f  3e 7c f8 f0 85 b7 67 ce  |#F......>|....g.|
000000a0: bd 5b 97 0f 1e 3c 78 d1  83 27 4e 9c 19 13 26 4c  |.[...<x..'N...&L|
000000b0: 98 30 60 c0 a1 42 84 08  31 43 86 0c 18 30 60 34  |.0`..B..1C...0`4|
000000c0: e1 c2 84 08 10 20 40 80  00 21 63 e7 ce bd 5b 97  |..... @..!c...[.|
000000d0: 0f 3f 5f 9f 57 12 9e be  ad 6a 63 5e 72 e4 c8 90  |.?_.W....jc^r...|
000000e0: 01 23 46 8c c8 df 9d 1f  33 91 7c f8 f0 85 b7 35  |.#F.....3.|....5|
000000f0: 67 ae bd 5b 97 6f 1e 3c  78 d1 83 27 4e fc 19 13  |g..[.o.<x..'N...|
00000100: 26 4c 98 30 60 c0 a1 42  84 08 31 43 86 0c 18 30  |&L.0`..B..1C...0|
00000110: 60 e1 c2 84 08 10 20 40  80 00 21 63 e7 ce bd 65  |`..... @..!c...e|
00000120: 5b 97 0f 3f 5f 9f 4b 1e  97 be f7 28 7a 5c 00 97  |[..?_.K....(z\..|
00000130: a1 ff 6f 23 46 8c cb df  9c 1f 27 0e 7c f8 90 85  |..o#F.....'.|...|
00000140: b7 67 23 b6 5b 97 0f 12  3c 78 d1 83 27 4e 9c 37  |.g#.[...<x..'N.7|
00000150: 15 13 26 4c 98 30 60 c0  a1 42 84 08 31 43 86 0c  |..&L.0`..B..1C..|
00000160: 18 30 60 e1 c2 84 08 10  20 40 80 00 21 63 e7 ce  |.0`..... @..!c..|
00000170: bd 5b 97 0f 3f 5f 9f 57  0f 9c 8e e0 69 62 5f 3f  |.[..?_.W....ib_?|
00000180: 1b 83 97 ff 67 45 2a e5  c7 df 9b 1f 63 e0 7c f8  |....gE*.....c.|.|
00000190: 90 91 b7 67 8e bd 5b 97  4f 1e 3c 78 d1 83 27 4e  |...g..[.O.<x..'N|
000001a0: dc 19 13 26 4c 98 30 60  c0 a1 42 84 08 31 43 3f  |...&L.0`..B..1C?|
000001b0: 86 0c 18 30 60 e1 c2 84  08 10 20 40 80 00 21 63  |...0`..... @..!c|
000001c0: e7 ce bd 5b 97 0f 3f 5f  9f 48 23 97 a5 e2 28 6e  |...[..?_.H#...(n|
000001d0: 50 1c e4 c8 90 01 23 46  8c 9b df 9a 1f 8a a6 7d  |P.....#F.......}|
000001e0: 7c f8 50 91 b7 67 80 d0  5b 97 6f 73 3c 78 d1 83  ||.P..g..[.os<x..|
000001f0: 27 4e 9c 19 13 26 4c 98  30 60 c0 a1 42 84 08 31  |'N...&L.0`..B..1|
```

### Últimos 128 bytes (`0x0014beb4`–`0x0014bf33`)
```text
0014beb4: 2a 7a 6e ff 42 ac e3 b7  41 45 4e 01 00 b5 6c 6d  |*zn.B...AEN...lm|
0014bec4: 82 58 b0 d1 f5 ce 54 13  02 93 06 94 5c e6 cc 7f  |.X....T.....\...|
0014bed4: 2d 06 56 f0 b8 17 75 c5  6c 35 a5 89 a9 07 25 f2  |-.V...u.l5....%.|
0014bee4: 51 82 24 49 b2 44 a8 51  a3 47 ae 7c d8 b1 63 e6  |Q.$I.D.Q.G.|..c.|
0014bef4: 20 34 13 d6 59 97 fa 2e  6f 41 76 89 28 f0 1e b8  | 4..Y...oAv.(...|
0014bf04: 1c 4b b5 4a 24 a5 8a 86  9e 09 4c 57 57 a3 f8 22  |.K.J$.....LWW.."|
0014bf14: 1d 1c 13 92 65 36 73 42  00 00 00 00 00 00 00 00  |....e6sB........|
0014bf24: 4a 4c 55 46 57 00 00 00  00 00 00 00 00 00 00 00  |JLUFW...........|
```

---

## 3. Análise de Entropia de Shannon (blocos de 4096 bytes)

### Resumo Global
- **Total de blocos avaliados:** `332` (`331` blocos completos de `4096` bytes + `1` bloco final parcial em `0x0014b000` com `3892` bytes)
- **Entropia mínima:** `5.106298` bits/byte (bloco `0x00143000`, `4096` bytes)
- **Entropia média:** `7.895896` bits/byte
- **Entropia máxima:** `7.959172` bits/byte (bloco `0x00045000`, `4096` bytes)
- **Contagem por faixa:**
  - `< 7.0`: **`5`** blocos
  - `7.0 .. 7.8`: **`10`** blocos
  - `> 7.8`: **`317`** blocos (`95.48%` dos blocos)

### Blocos Individuais com Entropia `< 7.0`
| Offset Inicial..Final | Tamanho | Entropia (bits/byte) | Observação Factual |
|---|---:|---:|---|
| `0x00143000`..`0x00143fff` | 4096 B | `5.106298` | Início da cauda de baixa entropia |
| `0x00144000`..`0x00144fff` | 4096 B | `6.693320` | Região final estruturada |
| `0x00146000`..`0x00146fff` | 4096 B | `6.994186` | Região final estruturada |
| `0x00148000`..`0x00148fff` | 4096 B | `6.992895` | Região final estruturada |
| `0x0014b000`..`0x0014bf33` | 3892 B | `6.786870` | Loader/OTA USB em claro + trailer `JLUFW` |

### Tabela de Entropia por Região (janelas de 128 KiB)
| Região (Offset Hex) | Blocos | Mínima | Média | Máxima | Característica |
|---|---:|---:|---:|---:|---|
| `0x00000000`..`0x0001ffff` | 32 | `7.6467` | `7.9266` | `7.9581` | Alta entropia (contém cabeçalho em `0x0423` e tabela `0x6106..0x6364`) |
| `0x00020000`..`0x0003ffff` | 32 | `7.8802` | `7.9395` | `7.9544` | Alta entropia uniforme (`> 7.8`) |
| `0x00040000`..`0x0005ffff` | 32 | `7.9270` | `7.9429` | `7.9592` | Alta entropia uniforme (`> 7.8`) |
| `0x00060000`..`0x0007ffff` | 32 | `7.9145` | `7.9395` | `7.9568` | Alta entropia uniforme (`> 7.8`) |
| `0x00080000`..`0x0009ffff` | 32 | `7.9229` | `7.9390` | `7.9556` | Alta entropia uniforme (`> 7.8`) |
| `0x000a0000`..`0x000bffff` | 32 | `7.8974` | `7.9385` | `7.9481` | Alta entropia uniforme (`> 7.8`) |
| `0x000c0000`..`0x000dffff` | 32 | `7.9215` | `7.9400` | `7.9527` | Alta entropia uniforme (`> 7.8`) |
| `0x000e0000`..`0x000fffff` | 32 | `7.7035` | `7.8845` | `7.9389` | Alta entropia com leve queda pontual (`min=7.7035`) |
| `0x00100000`..`0x0011ffff` | 32 | `7.8161` | `7.9167` | `7.9532` | Alta entropia uniforme (`> 7.8`) |
| `0x00120000`..`0x0013ffff` | 32 | `7.8557` | `7.9172` | `7.9449` | Alta entropia uniforme (`> 7.8`) |
| `0x00140000`..`0x0014bf33` | 12 | `5.1063` | `7.0280` | `7.9244` | Queda acentuada de entropia; código/strings em claro |

---

## 4. Strings ASCII e UTF-16LE

### Contagens Totais
- **ASCII:** `5892` strings (`>= 5` chars) | `443` strings (`>= 8` chars) | `46` strings (`>= 12` chars)
- **UTF-16LE:** `3` strings (`>= 5` chars) | `3` strings (`>= 8` chars) | `2` strings (`>= 12` chars)

### Matches Literais por Palavras-Chave Relevantes
- **`AC79` (1x):** `ASCII@0x00000423`: `'hAC792N_STORY'` (precedido por `0.01` em `0x00000418` e bytes `0xff`)
- **`JLUFW` (1x):** `ASCII@0x0014bf24`: `'JLUFW'` (trailer nos últimos 16 bytes do arquivo)
- **`Jieli` (1x):** `UTF-16LE@0x0014b4fb`: `'Jieli Technolog'`
- **`Sinco` (1x):** `UTF-16LE@0x0014b365`: `'Sinco-Midi'`
- **`USB` (5x) / `COMP` (3x) / `MIDI` (3x):** `UTF-16LE@0x0014b5e7`: `'USB Composite Devic'`; `ASCII@0x001450c4` e `0x001450e4`: `'usb_hid_ota.bin'`; `ASCII@0x0014b9c7`: `'C:\\ming\\Work\\Project\\ota\\app\\src\\common\\usb\\'`
- **`SDRAM` (28x) / `LZ4` (1x):** Bloco de configuração em `0x00006106..0x00006364` (`SYS_CLK`, `LSB_CLK`, `HSB_DIV`, `SFC_CLK`, `FREE_DCACHE_WAY`, `LZ4_ENABLE`, `ENABLE_SDRAM`, `SDRAM_MODE`, `SDRAM_CLK`, `SDRAM_SIZE`, `SDRAM_REFRESH_TIME`, `SDRAM_REFRESH_CYCLES`, `SDRAM_DQS_DLY_TRM`, etc.)
- **`OTA` (5x) / `LOADER` (3x) / `FLASH` (2x) / `sdk` (1x):** `ASCII@0x0014a9d6`: `'[Info] [FS_V2_UPDATE]target_boot_coeff:%x %x'`; `ASCII@0x0014aa64`: `'flash_app_area'`; `ASCII@0x0014abb3`: `'ERR:BUF NOT ENOUGH FOR FLASH CFG!'`; `ASCII@0x0014afac`: `'_loader_record start'`; `ASCII@0x0014aff3`: `'FIND LOADER ADDR ERR'`; `ASCII@0x0014b147`: `'SDKJUMP'`; `ASCII@0x0014bd23`: `'LOADER_MAIN]'`; `ASCII@0x0014bd34`: `'  Hello Ota lo'`
- **`WL82`, `pi32`, `FreeRTOS`, `uC/OS`, `M-VAVE`, `MK-300`, `STM32`, `Cortex`, `NXP`, `ESP32`, `SHARC`, `DSP`, `OCTAVE`, `GATE`, `REVERB`, `DELAY`, `PRESET`, `TUNER`, `BYPASS`, `PITCH`, `BASS`, `GUITAR`:** `0` ocorrências literais em claro.
- *Nota sobre matches curtos no corpo:* Ocorrências isoladas de 2–3 letras como `JL` (`18x`, ex.: `'jl(C~'`, `'1hjL<fv&H'`), `ARM` (`0x000f37cb`: `'Arm#k'`) e `NAM` (`0x0014aa22`: `'name:%s cfg'`, `0x0014b965`: `'FILE_INDEX:%d NAME'`) no meio de payload de alta entropia ou em strings de sistema de arquivos não representam nomes de efeitos DSP.

### Top 20+ Strings Mais Informativas Encontradas
| # | Offset | Encoding | Len | Conteúdo Literal | Classificação Factual |
|---:|---|---|---:|---|---|
| 1 | `0x0014bf24` | ASCII | 5 | `'JLUFW'` | Assinatura de trailer JieLi (últimos 16 bytes) |
| 2 | `0x0014b9c7` | ASCII | 44 | `'C:\\ming\\Work\\Project\\ota\\app\\src\\common\\usb\\'` | Caminho de fonte do carregador OTA USB |
| 3 | `0x0014abb3` | ASCII | 33 | `'ERR:BUF NOT ENOUGH FOR FLASH CFG!'` | Log de erro de configuração de Flash |
| 4 | `0x0014b5e7` | UTF-16LE | 19 | `'USB Composite Devic'` | Descritor de produto USB |
| 5 | `0x0014b4fb` | UTF-16LE | 15 | `'Jieli Technolog'` | Descritor de fabricante USB |
| 6 | `0x0014bd8a` | ASCII | 44 | `'\\Documents\\WeChat Files\\wxid_sv1v30sno31t12\\'` | Caminho de workspace de build do desenvolvedor |
| 7 | `0x0014afac` | ASCII | 20 | `'_loader_record start'` | Log do carregador OTA/bootloader |
| 8 | `0x0014aff3` | ASCII | 20 | `'FIND LOADER ADDR ERR'` | Log de erro do carregador |
| 9 | `0x0014a9d6` | ASCII | 44 | `'[Info] [FS_V2_UPDATE]target_boot_coeff:%x %x'` | Log de atualização (`FS_V2_UPDATE`) |
| 10 | `0x00006349` | ASCII | 22 | `'SDRAM_DQ_DLY_INNER_TRM'` | Parâmetro de temporização SDRAM em claro |
| 11 | `0x000061b9` | ASCII | 20 | `'SDRAM_REFRESH_CYCLES'` | Parâmetro de refresh SDRAM em claro |
| 12 | `0x0014b365` | UTF-16LE | 10 | `'Sinco-Midi'` | Descritor de interface USB MIDI (Sinco) |
| 13 | `0x000061a1` | ASCII | 18 | `'SDRAM_REFRESH_TIME'` | Parâmetro de refresh SDRAM em claro |
| 14 | `0x000062e1` | ASCII | 18 | `'SDRAM_UDQS_DLY_TRM'` | Parâmetro de DQS SDRAM em claro |
| 15 | `0x000062f9` | ASCII | 18 | `'SDRAM_LDQS_DLY_TRM'` | Parâmetro de DQS SDRAM em claro |
| 16 | `0x000061e4` | ASCII | 17 | `'SDRAM_TRIM_ENABLE'` | Parâmetro de calibração SDRAM em claro |
| 17 | `0x000062ca` | ASCII | 17 | `'SDRAM_DQS_DLY_TRM'` | Parâmetro de DQS SDRAM em claro |
| 18 | `0x00006333` | ASCII | 16 | `'SDRAM_DQ_DLY_TRM'` | Parâmetro de DQ SDRAM em claro |
| 19 | `0x0014bd23` | ASCII | 12 | `'LOADER_MAIN]'` | Marcador de log do loader principal |
| 20 | `0x0014aa64` | ASCII | 14 | `'flash_app_area'` | Identificador de partição/área de app na Flash |
| 21 | `0x00006160` | ASCII | 12 | `'ENABLE_SDRAM'` | Flag de habilitação de SDRAM (`1` em `0x0000616d`) |
| 22 | `0x00000423` | ASCII | 13 | `'hAC792N_STORY'` | Identificador no cabeçalho inicial (após `0.01`) |
| 23 | `0x001450c4` | ASCII | 15 | `'usb_hid_ota.bin'` | Nome de binário/entrada OTA USB HID (também em `0x001450e4`) |
| 24 | `0x0014aca3` | ASCII | 12 | `'FW_SYD_HEAD:'` | Referência a cabeçalho SYD (`SYD` JieLi) |
| 25 | `0x0014bcc0` | ASCII | 19 | `'USER_API.BIN NOT M:'` | Mensagem de verificação de arquivo `USER_API.BIN` |

---

## 5. Magic Bytes e Estruturas Detectadas

| Assinatura | Bytes (Hex) | Ocorrências | Primeiros Offsets | Observação Factual |
|---|---:|---:|---|---|
| ELF | `7f 45 4c 46` | 0 | — | Ausente |
| gzip (deflate) | `1f 8b 08` | 0 | — | Ausente |
| gzip (2-byte) | `1f 8b` | 36 | `0x00002f0a`, `0x000090a2`, `0x000126e2` | Coincidência estatística esperada de 2 bytes em ~1,3 MiB de alta entropia (sem `08` de deflate) |
| ZIP (`PK\x03\x04`) | `50 4b 03 04` | 0 | — | Ausente |
| LZMA (`5d 00 00 80 00`) | `5d 00 00 80 00` | 0 | — | Ausente |
| LZMA (`5d 00 00`) | `5d 00 00` | 0 | — | Ausente |
| XZ | `fd 37 7a 58 5a 00` | 0 | — | Ausente |
| Zstd | `28 b5 2f fd` | 0 | — | Ausente |
| bzip2 | `42 5a 68` | 0 | — | Ausente |
| SquashFS LE (`hsqs`) | `68 73 71 73` | 0 | — | Ausente |
| SquashFS BE (`sqsh`) | `73 71 73 68` | 0 | — | Ausente |
| **JieLi `JLUFW`** | `4a 4c 55 46 57` | **1** | `0x0014bf24` | Trailer explícito nos últimos 16 bytes do arquivo |
| JieLi `JLUB` | `4a 4c 55 42` | 0 | — | Ausente |
| JieLi `SDFILE` | `53 44 46 49 4c 45` | 0 | — | Ausente |
| **JieLi `UFW`** | `55 46 57` | **1** | `0x0014bf26` | Substring contida no trailer `JLUFW` em `0x0014bf24` |

### Repetições Literais nos Primeiros 512 Bytes (`0x00000000`–`0x000001ff`)
O cabeçalho inicial apresenta uma sequência periódica repetida múltiplas vezes nos primeiros 512 bytes (compatível com bloco estruturado/tabela inicial ou máscara repetitiva sobre zeros/padding):
- `26 bytes` em `[0x0062, 0x0105, 0x0157]`: `c0 a1 42 84 08 31 43 86 0c 18 30 60 e1 c2 84 08 10 20 40 80 00 21 63 e7 ce bd`
- `22 bytes` em `[0x0016, 0x00a9]`: `27 4e 9c 19 13 26 4c 98 30 60 c0 a1 42 84 08 31 43 86 0c 18 30 60`
- `17 bytes` em `[0x0030, 0x0071, 0x00c3, 0x0166, 0x01b8]`: `08 10 20 40 80 00 21 63 e7 ce bd 5b 97 0f 3f 5f 9f`

---

## 6. Comparação Factual com `.fwsc` JieLi

### Fatos Comprovados no Arquivo
1. O arquivo termina com o trailer literal **`JLUFW`** (`4a 4c 55 46 57`) em `0x0014bf24` seguido de zeros até `0x0014bf33`.
2. O cabeçalho em `0x00000423` contém a string literal **`hAC792N_STORY`** (precedida por `0.01` em `0x00000418`).
3. Entre `0x00006106` e `0x00006364` existem pares chave-valor binários em claro (`SYS_CLK`, `LSB_CLK`, `HSB_DIV`, `SFC_CLK`, `FREE_DCACHE_WAY`, `LZ4_ENABLE`, `ENABLE_SDRAM`, `SDRAM_MODE`, `SDRAM_CLK`, `SDRAM_SIZE`, e parâmetros de temporização SDRAM).
4. A porção final (`0x00143000`–`0x0014bf33`) contém blocos de entropia baixa (`5.106` a `6.994` bits/byte) com referências explícitas em claro a **`usb_hid_ota.bin`** (`0x001450c4`), **`FW_SYD_HEAD:`** (`0x0014aca3`), **`USER_API.BIN NOT M:`** (`0x0014bcc0`), **`C:\ming\Work\Project\ota\app\src\common\usb\`** (`0x0014b9c7`), e descritores USB UTF-16LE **`Sinco-Midi`** (`0x0014b365`), **`Jieli Technolog`** (`0x0014b4fb`) e **`USB Composite Devic`** (`0x0014b5e7`).
5. O corpo principal (`0x00000000`–`0x00142fff`) possui entropia média próxima a `7.9` bits/byte (`317` de `332` blocos `> 7.8`), sem assinaturas em claro de ELF, gzip deflate (`1f 8b 08`), ZIP, LZMA, XZ, Zstd, bzip2 ou SquashFS, nem nomes de efeitos/menus legíveis em claro.

### Pontos Não Comprovados (Aguardam `HW-02`)
- Modelo exato e revisão do SoC soldado na PCB (embora o firmware contenha a string `hAC792N_STORY` e descritor `Jieli Technolog`, a confirmação física do chip depende de inspeção visual da marcação na PCB).
- Algoritmo exato de ofuscação/criptografia/compressão proprietária aplicado ao corpo principal (`0x00000000`–`0x00142fff`) e presença de verificação de assinatura criptográfica no bootloader em ROM/Flash.
- Mapa físico da Flash SPI, presença ou ausência de SDRAM externa/embutida (a tabela em `0x00006160` traz `ENABLE_SDRAM=1`, `SDRAM_SIZE=0x00800000`), codec de áudio dedicado e controlador do display LCD.

---

## 7. Veredito Preliminar

**Veredito:** Arquivo container **`JLUFW`** misto: **corpo principal comprimido/ofuscado ou criptografado de alta entropia** (`317/332` blocos com $H > 7.8$, média global `7.8959` bits/byte, sem magic bytes padrão de compressão aberta nem tabelas de efeitos/menus em claro) combinado com **metadados em claro pontuais** (`0x00000423` `hAC792N_STORY`, `0x00006106..0x00006364` parâmetros de clock/SDRAM) e uma **região final em claro/estruturada** (`0x00143000`–`0x0014bf33`, contendo `usb_hid_ota.bin`, logs de loader OTA USB e descritores UTF-16LE `Sinco-Midi` / `Jieli Technolog`).

---

## 8. Lista Exata de CIs a Fotografar na PCB para `HW-02` (`[HITL]`)

Para liberar `HW-02` e construir `docs/HARDWARE.md` com evidência literal, fotografe com boa iluminação e foco legível nas marcações laser:

1. **SoC Principal:** Encapsulamento completo (código impresso no topo do chip, ex.: série, lote, encapsulamento LQFP/QFN/BGA).
2. **Memória Flash SPI:** CI de 8 pinos (SOIC-8 / WSON-8) próximo ao SoC (para confirmar fabricante, modelo e capacidade em MiB/Mbit).
3. **Memória PSRAM / SDRAM (se houver CI externo):** Verificar se há chip de memória dedicado próximo ao SoC ou se a SDRAM é integrada ao pacote.
4. **Codec de Áudio e Estágio Analógico:** CIs ADC/DAC I2S/PCM próximos aos jacks de entrada/saída e amplificadores operacionais.
5. **Driver / Controlador do Display LCD 3.5":** Silkscreen do conector FPC/ribbon, part number impresso no flex do LCD e eventuais CIs de backlight/driver na placa.
6. **Cristais Osciladores e Conectores/Pads de Debug:** Frequências gravadas nos cristais (ex.: 24 MHz / 12 MHz / 32.768 kHz) e quaisquer pads rotulados (`UART`, `TX`, `RX`, `SWD`, `JTAG`, `BOOT`, `RST`, `GND`, `3V3`) ou botões internos de modo boot.

---

## 9. Status da Demanda

- **`HW-01`:** Concluída (triagem *read-only* executada com evidências literais).
- **Portão `[HITL]` (`HW-02`):** **EXECUÇÃO PARADA AQUI** aguardando fotos da PCB e decisão humana de Go/No-Go antes de criar `docs/HARDWARE.md` ou iniciar `fw-mk300/`.
