# Relatório Estrutural do Container `JLUFW` — `MK300.fwsc` (`HW-01b`)

> **Escopo:** Análise e desempacotamento estático 100% *read-only* via [`scripts/unpack_jlufw.py`](file:///home/webadriano/projects/mk300-custom/scripts/unpack_jlufw.py) sobre `firmware_dump/MK300.fwsc`, com artefatos extraídos gravados exclusivamente em `out/hw01b_unpacked/`. Nenhuma operação USB, serial ou SPI foi executada.

---

## 1. Resumo Executivo e Status da Decodificação

- **Arquivo de entrada:** `firmware_dump/MK300.fwsc` (`1,359,668` bytes, SHA-256 `ae52fe4d60f40f36e840c82cf9c0b5d05b00a71ce9d24b908b225a7ee89585b9`).
- **Camada `.fwsc` (wrapper externo):** Removidos **20 bytes** inseridos nos offsets brutos `47 + 48*k` (`k = 0..19`), resultando no container JieLi `JLUFW` (`stripped.ufw`) de exatos **`1,359,648` bytes** (`0x0014bf20`), SHA-256 `7eed748d61532432868d0859f26045ca34c1f7e3d6794ee9c8d105313f32d0a5`.
- **Máscara LFSR/CRC-16 decodificada:**
  - **Cabeçalho `JLUFW` e diretórios raiz:** LFSR de 16 bits, polinômio `0x1021`, emitindo `r & 0xFF` antes do shift (`r = ((r << 1) ^ (0x1021 if r & 0x8000 else 0)) & 0xFFFF`), com seed **`0xFFFF`** por entrada.
  - **Partições criptografadas e `app.bin` / `app_area_head`:** Mesmo LFSR `0x1021` em blocos de 32 bytes com seed **`((addr >> 2) & 0xFFFF) ^ 0x980F`**.
- **Validação determinística:**
  - Cabeçalho `JLUFW`: CRC-16/XMODEM (`init=0x0000`) **`0x2e8d` == `0x2e8d` (`MATCH`)**.
  - Todas as **10/10 entradas** do container `JLUFW`: **100% CRC-16/XMODEM `MATCH`**.
  - Diretório raiz `flash.bin` (`4/4` CRCs de cabeçalho `MATCH`) e `app_area_head` (`9/9` CRCs de cabeçalho `MATCH`).
  - Payloads internos `isd_config.ini` (`0xfc57`), `app.bin` (`0x5c05`, `1,298,752` B) e `cfg_tool.bin` (`0x2e75`, `383` B): **100% CRC-16/XMODEM `MATCH`**.
  - `ota.bin` (`27,982` B): descomprimido via **10 chunks LZ4 em janela compartilhada** para **`39,200` B** (`usb_hid_ota.bin`, `27,982/27,982` bytes consumidos).

---

## 2. Camada `.fwsc` e Máscara LFSR/CRC-16 do Cabeçalho (`0x00000000`–`0x000003bf`)

### 2.1 Wrapper `.fwsc` (20 bytes inseridos)
Nos primeiros `960` bytes de `MK300.fwsc`, a cada 48 bytes existe 1 byte inserido (posições `0x002f, 0x005f, 0x008f, 0x00bf, 0x00ef, 0x011f, 0x014f, 0x017f, 0x01af, 0x01df, 0x020f, 0x023f, 0x026f, 0x029f, 0x02cf, 0x02ff, 0x032f, 0x035f, 0x038f, 0x03bf`):
```text
Bytes inseridos (hex): 4e 4d 36 34 35 65 37 3f 3f 7d 7d 7d 7d 7d 7d 7d 7d 7d 7d 7d
XOR 0x7d (ascii/hex):  33 30 4b 49 48 18 4a 42 42 00 00 00 00 00 00 00 00 00 00 00  ('30KIH\x18JBB' + 11x 0x00)
```
A partir do offset bruto `0x03c0` (`960` em `.fwsc` = `0x03ac` em `stripped.ufw`), o fluxo é contínuo até o fim do arquivo (`+20` bytes de deslocamento fixo). Esse deslocamento de 1 byte a cada 48 bytes explica exatamente as repetições deslocadas observadas em `HW-01` (`0x0030`, `0x0071`, `0x00c3`, `0x0166`, `0x01b8`).

### 2.2 Cabeçalho `JLUFW` Decodificado (`stripped.ufw[0x0000..0x003f]`, LFSR `seed=0xFFFF`)
| Offset UFW | Tamanho | Campo | Valor Decodificado | Significado Factual |
|---|---:|---|---|---|
| `0x0000` | 2 B | `crc` | `0x2e8d` | CRC-16/XMODEM (`init=0x0000`) de `h0[2:64]` (`0x2e8d`, `MATCH`) |
| `0x0002` | 2 B | `version` | `0x22ec` | Versão de formato do container |
| `0x0004` | 4 B | `file_len` | `0x0014bf20` (`1,359,648` B) | Tamanho exato de `stripped.ufw` |
| `0x0008` | 2 B | `file_count` | `10` | Número de entradas na tabela a seguir |
| `0x000a` | 2 B | `unk1` | `0x0004` | Campo reservado/alinhamento |
| `0x000c` | 4 B | `unk2` | `0x00000200` (`512`) | Unidade/alinhamento de setor (`512` B) |
| `0x0010` | 16 B | `chip_name` | `"AC792N"` | Identificador do SoC alvo no container |

### 2.3 Tabela Completa das 10 Entradas `JLUFW` (`stripped.ufw[0x0040..0x035f]`, 80 B/entrada, `seed=0xFFFF`)
Para entradas com `enc_len > 0`, a deofuscação usa `seed = ((ufw_offset + rel_off) >> 2) & 0xFFFF ^ 0x980F` em blocos de 32 bytes.

| # | Nome | Tipo | `ufw_offset` | `fwsc_offset` | Tamanho (B) | `enc_len` (B) | CRC Armaz. == Calc. | Entropia (Raw -> Dec) | SHA-256 (Decodificado) |
|---:|---|---|---|---:|---:|---:|---|---|---|
| 0 | `flash.bin` | `0x0000` | `0x000400` | `0x000414` | `1,327,104` | `0` | `0x6c8d == 0x6c8d` (`True`) | `7.9962 -> 7.9962` | `f55f5ac2f9ce5f61a417c076f58b44ce1ebb41558f7979bf4a135b8463bdfd8e` |
| 1 | `info.log` | `0x0002` | `0x144400` | `0x144414` | `0` | `0` | `0x0000 == 0x0000` (`True`) | `0.0000 -> 0.0000` | `e3b0c44298fc1c149afbf4c8996fb92427ae41e4649b934ca495991b7852b855` |
| 2 | `uboot.version` | `0x0037` | `0x144400` | `0x144414` | `96` | `96` | `0xaf2c == 0xaf2c` (`True`) | `6.3063 -> 3.8663` | `997151904d85c9b07b40bdc7968e69fb9b479aa2d06252ac3528ae38c771253a` |
| 3 | `isd_config_offli` | `0x0034` | `0x144460` | `0x144474` | `3,053` | `3,072` | `0x3038 == 0x3038` (`True`) | `7.9079 -> 5.8357` | `650723f0f91757f2e7eb7d75ea3d66e82e6ace4d6cb009eb8e7387fc6a50f59d` |
| 4 | `v_ota.bin` | `0x0038` | `0x145060` | `0x145074` | `64` | `64` | `0xde7c == 0xde7c` (`True`) | `5.8125 -> 3.7765` | `167fd2ddca479ec6dfeab5bed5c2bddaa51df9369909d2e13a6124272557f54f` |
| 5 | `ota.bin` | `0x0064` | `0x1450a0` | `0x1450b4` | `27,982` | `0` | `0x9895 == 0x9895` (`True`) | `7.1424 -> 7.1424` | `370a3a61fdf396bdea0e5c2657963ed1bbaf2693348434abd24a187f98887d7d` |
| 6 | `script.ver` | `0x00fb` | `0x14be00` | `0x14be14` | `27` | `32` | `0x05aa == 0x05aa` (`True`) | `4.7549 -> 3.9862` | `38b87429a8976a5000512d17a93063a1c4644ef2daa85c569da80898411fcf0c` |
| 7 | `farg.cfg` | `0x00fb` | `0x14be20` | `0x14be34` | `5` | `32` | `0xae11 == 0xae11` (`True`) | `2.3219 -> 1.9219` | `d96afaca703de789897cd4721c790decd37c33fbb719ad152d38ddc562c738d2` |
| 8 | `blimit.bin` | `0x00a1` | `0x14be40` | `0x14be54` | `144` | `160` | `0x82c6 == 0x82c6` (`True`) | `6.6854 -> 6.6437` | `c4397c581ec57c3cb55bd1f8d07af7e208f16f937535b208afb5f25002f2e349` |
| 9 | `tail.bin` | `0x00ff` | `0x14bee0` | `0x14bef4` | `64` | `0` | `0x8936 == 0x8936` (`True`) | `4.5396 -> 4.5396` | `79d4bbc325be8b2f49492a9e8bf712e3cfe4e7c55e874dced1445ed65616843b` |

Conteúdos literais decodificados das entradas de metadados:
- `02_uboot.version`: `uboot-$-@20241230-$d79f2d96` e `drivers-$-@20241230-$83cf926`
- `04_v_ota.bin`: `OTA_LOADER-$????-@20240806-$595c3cd2`
- `06_script.ver`: `AC792N-v0.01-cfg_tool-v0.10`
- `07_farg.cfg`: `00 00 1b 10 ff`

---

## 3. Bloco de Configuração (`isd_config.ini`), `isd_config_offline` e Trailer `JLUFW` (`tail.bin`)

### 3.1 Parâmetros Binários em `isd_config.ini` (`flash.bin+0x5ca0`..`+0x5f4f`, CRC `0xfc57` `MATCH`)
O prefixo de 34 bytes (`0x005ca0..0x005cc1`) é `20 34 13 d6 59 97 fa 2e 6f 41 76 89 28 f0 1e b8 1c 4b b5 4a 24 a5 8a 86 9e 09 4c 57 57 a3 f8 22 1d 1c`. Em seguida, até `0x005f50` (padding `0xff`), seguem 37 registros `[u8 len][key\0][val]`:

| `flash.bin` Offset | `.fwsc` Offset | Chave | Valor Hex | Valor Decodificado |
|---|---|---|---|---|
| `0x005cc2` | `0x0060d6` | `SPI` | `325f355f305f30` | `2_5_0_0` |
| `0x005cce` | `0x0060e2` | `SPI_IO_HD` | `315f315f315f305f305f31` | `1_1_1_0_0_1` |
| `0x005ce4` | `0x0060f8` | `OSC_FREQ` | `00366e01` | `24000000` (24 MHz) |
| `0x005cf2` | `0x006106` | `SYS_CLK` | `002a7515` | `360000000` (360 MHz) |
| `0x005cff` | `0x006113` | `LSB_CLK` | `00879303` | `60000000` (60 MHz) |
| `0x005d0c` | `0x006120` | `HSB_DIV` | `02000000` | `2` |
| `0x005d19` | `0x00612d` | `SFC_CLK` | `00d8b805` | `96000000` (96 MHz) |
| `0x005d26` | `0x00613a` | `FREE_DCACHE_WAY` | `00000000` | `0` |
| `0x005d3b` | `0x00614f` | `LZ4_ENABLE` | `00000000` | `0` (`app.bin` sem compressão LZ4) |
| `0x005d4b` | `0x00615f` | `ENABLE_SDRAM` | `01000000` | `1` |
| `0x005d5d` | `0x006171` | `SDRAM_MODE` | `01000000` | `1` (`DDR1`, conforme `isd_config_offline`) |
| `0x005d6d` | `0x006181` | `SDRAM_CLK` | `80b2e60e` | `250000000` (250 MHz) |
| `0x005d7c` | `0x006190` | `SDRAM_SIZE` | `00008000` | `8388608` (`8M` = 8 MiB) |
| `0x005d8c` | `0x0061a0` | `SDRAM_REFRESH_TIME` | `20000000` | `32` |
| `0x005da4` | `0x0061b8` | `SDRAM_REFRESH_CYCLES` | `00100000` | `4096` (`4K`) |
| `0x005dbe` | `0x0061d2` | `SDRAM_IO_HD` | `02000000` | `2` |
| `0x005dcf` | `0x0061e3` | `SDRAM_TRIM_ENABLE` | `01000000` | `1` |
| `0x005de6` | `0x0061fa` | `SDRAM_COLUM` | `00000000` | `0` |
| `0x005df7` | `0x00620b` | `SDRAM_CL` | `03000000` | `3` |
| `0x005e05` | `0x006219` | `SDRAM_TRFC` | `44000000` | `68` |
| `0x005e15` | `0x006229` | `SDRAM_TRP` | `10000000` | `16` |
| `0x005e24` | `0x006238` | `SDRAM_TRCD` | `10000000` | `16` |
| `0x005e34` | `0x006248` | `SDRAM_TRRD` | `08000000` | `8` |
| `0x005e44` | `0x006258` | `SDRAM_TWTR` | `02000000` | `2` |
| `0x005e54` | `0x006268` | `SDRAM_TRTW` | `04000000` | `4` |
| `0x005e64` | `0x006278` | `SDRAM_TWR` | `0f000000` | `15` |
| `0x005e73` | `0x006287` | `SDRAM_TRC` | `34000000` | `52` |
| `0x005e82` | `0x006296` | `SDRAM_WLCNT` | `00000000` | `0` |
| `0x005e93` | `0x0062a7` | `SDRAM_RLCNT` | `04000000` | `4` |
| `0x005ea4` | `0x0062b8` | `SDRAM_PHASE` | `03000000` | `3` |
| `0x005eb5` | `0x0062c9` | `SDRAM_DQS_DLY_TRM` | `05000000` | `5` |
| `0x005ecc` | `0x0062e0` | `SDRAM_UDQS_DLY_TRM` | `00000000` | `0` |
| `0x005ee4` | `0x0062f8` | `SDRAM_LDQS_DLY_TRM` | `00000000` | `0` |
| `0x005efc` | `0x006310` | `SDRAM_D_DLY` | `01000000` | `1` |
| `0x005f0d` | `0x006321` | `SDRAM_Q_DLY` | `01000000` | `1` |
| `0x005f1e` | `0x006332` | `SDRAM_DQ_DLY_TRM` | `00000000` | `0` |
| `0x005f34` | `0x006348` | `SDRAM_DQ_DLY_INNER_TRM` | `00000000` | `0` |

### 3.2 Mapa da Flash 8 MiB e Parâmetros de Build (`03_isd_config_offli`)
Trechos literais decodificados de `03_isd_config_offli` (`3,053` bytes, CRC `0x3038` `MATCH`):
- `NEW_FLASH_FS=YES; [单备份模式]` (modo backup único), `FLASH_SIZE=8M`, `ENTRY=0x18000120` (endereço SDRAM), `CHIP_NAME=AC792N`, `PID=AC792N_STORY`, `VID=0.01`.
- `DOWNLOAD_MODEL=SERIAL;`, `SERIAL_DEVICE_NAME=MK300_OFFLINE_2ca2c41ff3034604873eef0e4acefd05;`, `SERIAL_BARD_RATE=1000000;`, `SERIAL_INIT_BAUD_RATE=9600;`, `LOADER_BAUD_RATE=1000000;`, `SERIAL_SEND_KEY=YES;`.
- **Partições reservadas declaradas para os 8 MiB (`0x000000`–`0x7fffff`):**
  - `PRCT` (`0x000000`, `CODE_LEN` = `0x144000`)
  - `VM` (`0x146000`, `0x54000` = `344,064` B)
  - `BTIF` (`0x19a000`, `0x1000` = `4,096` B)
  - `SNAPSHOT` (`0x19b000`, `0x48000` = `294,912` B)
  - `GAME` (`0x1e3000`, `0x21000` = `135,168` B)
  - `USR` (`0x204000`, `0x2bb000` = `2,863,104` B)
  - `STYLEUSER` (`0x4bf000`, `0x20000` = `131,072` B)
  - `DRUMUSER` (`0x4df000`, `0x20000` = `131,072` B)
  - `DRUMNOTE` (`0x4ff000`, `0x300000` = `3,145,728` B)
  - `key_mac` (tabela SYD raiz: `0x7ff000`, `0x1000` = `4,096` B)

### 3.3 Análise do Trailer `JLUFW` (`09_tail.bin`, `ufw 0x14bee0..0x14bf1f`)
- **Bytes `+0x00..+0x21` (34 B):** `20 34 13 d6 59 97 fa 2e 6f 41 76 89 28 f0 1e b8 1c 4b b5 4a 24 a5 8a 86 9e 09 4c 57 57 a3 f8 22 1d 1c` — **100% idênticos aos 34 bytes iniciais de `isd_config.ini`** (`tail.bin[0:34] == isd_config.ini[0:34]`, possivelmente um identificador/digest de build).
- **Bytes `+0x22..+0x27` (6 B):** `13 92 65 36 73 42`
- **Bytes `+0x28..+0x2f` (8 B):** `00 00 00 00 00 00 00 00`
- **Bytes `+0x30..+0x3f` (16 B):** `4a 4c 55 46 57` (`"JLUFW"`) + `11` bytes `0x00`.
- Os offsets, tamanhos e CRCs das entradas ficam **no cabeçalho inicial (`0x0000..0x035f`)**, não no trailer `JLUFW`.

---

## 4. Análise do Loader OTA (`ota.bin` / `usb_hid_ota.bin`) — Integridade (CRC vs. Assinatura)

### 4.1 Descompressão de `05_ota.bin` (`27,982` B -> `usb_hid_ota.bin`, `39,200` B)
- Cabeçalho de 64 bytes (`0x00..0x3f`): nome `"usb_hid_ota.bin"`, tamanho descomprimido `0x00009920` (`39,200` B), load address `0x18000000`.
- Corpo (`0x40..0x6d4d`): **10 chunks LZ4** (`[u32 comp_len][u32 uncomp_len][raw LZ4 block]` usando janela deslizante compartilhada), consumindo exatos `27,982 / 27,982` bytes e produzindo `39,200` bytes (`SHA-256: 6ea35cd3251012ea547be407dda2606cc7506a005d36047b09979fe7b99d7643`, entropia `6.8451`).
- Descritores UTF-16LE confirmados em claro no loader descomprimido:
  - `0x007be4`: `'Sinco-Midi'`
  - `0x007e82`: `'Jieli Technology'`
  - `0x008072`: `'USB Composite Device'`

### 4.2 Auditoria Literal de Segurança e Integridade (`usb_hid_ota.bin` vs. `app.bin`)
| Palavra-chave | Ocorrências em `usb_hid_ota.bin` | Ocorrências em `app.bin` | Evidência Literal e Contexto |
|---|---:|---:|---|
| `CRC` | **25** | 0 | `head_crc:%x calc_crc:%x not match!`, `VERIFY_CRC_ERR`, `user_api.bin data_crc err` |
| `VERIFY` | **24** | 0 | `verify_file-name:%s`, `crc verify succ`, `flash all data verify succ` |
| `KEY` | **3** | 13 | Em OTA: `key verify err`, `user key decode succ` (chave LFSR 16-bit de decodificação de cabeçalhos/blocos). Em `app.bin`: chaves de pareamento Bluetooth (`link_key`, `LMP_TX_ENCRYPTION_KEY_SIZE_REQ`) e driver AES |
| `VID` / `PID` | **3** / **3** | 72 / 1 | Em OTA: `pid compare:%s %s`, `vid compare:%4s %4s` |
| `AES` | **0** | 12 | Ausente no OTA. Em `app.bin`: asserts do driver de periférico AES (`AES INPUT PT MUST 32bits Aligned`, `hcryp->Init.pKey`) |
| `SHA` | **0** | 8 | Ausente no OTA. Em `app.bin`: `SHA-256` próximo à pilha Bluetooth/SMP (`sm disconnect`, `HCI_EVENT`) |
| `AUTH` | **0** | 6 | Ausente no OTA. Em `app.bin`: autenticação Bluetooth (`btctrler/Classic/authentication.c`) |
| `RSA` | **0** | **0** | Zero ocorrências em ambos |
| `ECDSA` / `ECC` / `ED25519` | **0** | **0** | Zero ocorrências em ambos |
| `SIGN` / `CERT` / `PUBKEY` | **0** | **0** | Zero ocorrências em ambos |
| `EFUSE` / `MD5` / `HASH` | **0** | **0** | Zero ocorrências em ambos |

**Conclusão factual sobre o processo `FS_V2_UPDATE`:** O loader OTA (`usb_hid_ota.bin`) valida as entradas do `.ufw`/Flash por **CRC-16**, **decodificação via `user key` de 16 bits** (`ufw_op_all_file_head_decode`) e **comparação de `vid`/`pid`**. Não há nenhuma string ou rotina textual de RSA, ECDSA, Ed25519, certificado ou leitura de eFuse no loader OTA.
*Ressalva obrigatória:* O conteúdo interno da Mask-ROM do SoC e de `uboot.boot` (`23,552` B, que utiliza sementes LFSR distintas por bloco e não foi deofuscado nesta etapa) ainda não foi inspecionado — a ausência de bloqueio por eFuse/Secure Boot em hardware só será comprovada após `HW-02`.

---

## 5. Estrutura Interna de `flash.bin` e Inventário Extraído (`out/hw01b_unpacked/`)

### 5.1 Diretório SYD Raiz (`flash.bin+0x0020..+0x009f`, `seed=0xFFFF`)
| Offset `flash.bin` | Nome | `addr` | `length` (B) | `hcrc` | `dcrc` | Observação |
|---|---|---|---:|---|---|---|
| `+0x0020` | `uboot.boot` | `0x000000a0` | `23,552` | `0xcd4e` (`True`) | `0x5ed0` | Extraído como `flash/uboot.boot.raw` (`H=7.9921`; máscara LFSR variável por bloco) |
| `+0x0040` | `isd_config.ini` | `0x00005ca0` | `688` | `0x6359` (`True`) | `0xfc57` | Em claro; extraído em `flash/isd_config.bin` (`CRC=0xfc57` `True`) |
| `+0x0060` | `app_dir_head` | `0x00006000` | `0xffffffff` | `0xf440` (`True`) | `0xffff` | Aponta para o diretório de aplicação em `+0x6000` |
| `+0x0080` | `key_mac` | `0x007ff000` | `4,096` | `0x227a` (`True`) | `0xffff` | Região reservada no fim da Flash 8 MiB |

### 5.2 Diretório `app_area_head` (`flash.bin+0x6000..+0x611f`, `seed=((off-0x6000)>>2)^0x980F`)
| Offset `flash.bin` | Seed | Nome | `addr` | `length` (B) | `hcrc` | `dcrc` |
|---|---|---|---|---:|---|---|
| `+0x006000` | `0x980f` | `app_area_head` | `0x18000120` | `1,299,424` | `0xfbf2` (`True`) | `0x5ce5` |
| `+0x006020` | `0x9807` | `app.bin` | `0x00000120` (`+0x6120`) | `1,298,752` | `0xdd5d` (`True`) | `0x5c05` |
| `+0x006040` | `0x981f` | `cfg_tool.bin` | `0x0013d260` (`+0x143260`) | `383` | `0xc032` (`True`) | `0x2e75` |
| `+0x006060` | `0x9817` | `VM` | `0x00146000` | `344,064` | `0x43be` (`True`) | `0x01ff` |
| `+0x006080` | `0x982f` | `PRCT` | `0x00000000` | `1,327,104` | `0xb686` (`True`) | `0xffff` |
| `+0x0060a0` | `0x9827` | `BTIF` | `0x0019a000` | `4,096` | `0xf9d8` (`True`) | `0xffff` |
| `+0x0060c0` | `0x983f` | `SNAPSHOT` | `0x0019b000` | `294,912` | `0x1779` (`True`) | `0xffff` |
| `+0x0060e0` | `0x9837` | `GAME` | `0x001e3000` | `135,168` | `0x6215` (`True`) | `0xffff` |
| `+0x006100` | `0x984f` | `USR` | `0x00204000` | `2,863,104` | `0xa249` (`True`) | `0xffff` |

### 5.3 Evidências Literais no `app.bin` Deofuscado (`1,298,752` B, `CRC=0x5c05` `True`, `H=7.9972 -> 7.1195`)
- **Identidade de SoC e SDK:** `'   WL83(AC792N) setup_arch %s %s'` (`0xf99c4`), `'CAC792N SDK on branch [wifi_video_master] tag 2024-09-24'` (`0xfb663`), RTOS **`uC/OS`** (`os_core.c`, `os_task.c`, `os_api.c` em `0x136eae..0x137014`).
- **Identidade do produto e áudio/DSP:** `'MK300_076'`, `'MK300 Panel Sans'`, `'SINCO All Rights Reserved'`, `'[NAM] boot A2-Lite BEND mode'`, `'[NAM] boot A2-Lite DEF mode'`, além de strings de cadeia e efeitos (`Bass EQ 7`, `Compress Pro`, `Pitch shifter`, `Octave`, `Whammy`, `AI Gate`, `Hard Gate`, `Chorus Stereo`, `Tri Chorus`, `Delay`, `Reverb`, `LOOPER`, `tuner_task`, `sincodrum`, `MIDI CC GUIDE`).
- **`cfg_tool.bin` (`383` B, `CRC=0x2e75` `True`):** contém identificação `'PC00'` e `'GTSWIFI'`.
- **Arquivos salvos em `out/hw01b_unpacked/`:** `stripped.ufw`, `00_flash.bin`..`09_tail.bin` (mais `.enc` para entradas criptografadas), `usb_hid_ota.bin`, `manifest.json` e `flash/{app.bin, cfg_tool.bin, isd_config.bin, uboot.boot.raw}`.

---

## 6. Veredito Atualizado de Viabilidade antes de `HW-02` (`[HITL]`)

1. **Plataforma computacional confirmada no firmware:** Arquitetura JieLi **`AC792N` / `WL83`** configurada a **`360 MHz` (`SYS_CLK`)**, com **`8 MiB` de memória DDR1 (`SDRAM_MODE=1`) a `250 MHz`**, **`8 MiB` de Flash SPI (`SFC_CLK=96 MHz`)** e **`uC/OS`**. Essa folga de clock e RAM (comparada a MCUs sem DDR) torna tecnicamente viável rodar um motor DSP em `core-dsp` (desde que compilado/linkado para a arquitetura do SoC — ponto de toolchain a decidir em `HW-02`).
2. **Empacotamento e integridade compreendidos:** O formato `.fwsc` (`+20` bytes) -> `JLUFW` -> LFSR `0x1021` (`0xFFFF` e `((addr>>2)^0x980F)`) -> `flash.bin`/`app.bin` está decodificado com **100% dos CRCs validados** (exceto `uboot.boot` com máscara própria por bloco). O processo `FS_V2_UPDATE` do loader USB-MIDI (`Sinco-Midi`) verifica CRC-16, chave de 16 bits e VID/PID, sem assinaturas RSA/ECDSA no código do loader OTA.
3. **Bloqueios que dependem da abertura da PCB (`[HITL]` — `HW-02`):**
   - Confirmar visualmente o encapsulamento e código exato do SoC, da Flash SPI (8 pinos, para backup completo via gravador/pinça SOIC-8 antes de qualquer teste) e da DDR/Codec de áudio I2S/LCD.
   - Confirmar disponibilidade prática da toolchain `pi32v2` / SDK AC792N (`gcc`/`clang` ou C-ABI compatível com Rust `core-dsp`) e ausência de lock de eFuse/Secure Boot na mask-ROM / `uboot.boot`.

**Status:** `HW-01b` concluída. **EXECUÇÃO PARADA no portão `[HITL]` (`HW-02`)** aguardando fotos da PCB.
