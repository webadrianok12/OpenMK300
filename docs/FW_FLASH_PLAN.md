# FW_FLASH_PLAN.md — Validação Final da Imagem e Plano de Gravação Segura (`FW-05` `[HITL]`)

> **Status: `NO-GO` para gravação física.** Este documento é um plano e um relatório de validação *offline*. **Nenhuma** gravação USB/serial/SPI foi (ou será) executada pelo agente. Qualquer flash exige confirmação humana explícita e posterior, item a item (Seção 6).

## 1. Artefatos validados (offline)

Gerados por `make -C fw-mk300 verify`; validados por `fw-mk300/tools/validate_image.py` (relatório JSON em `out/fw05_image_report.json`).

| Artefato | Tamanho | SHA-256 |
|---|---|---|
| `out/fw-mk300/mk300_custom.fwsc` | 73.236 B | `bb73eb6a32c8b9f3873faeac66a11a5937d7ac4020098c6ae8881b51afd489db` |
| `out/fw-mk300/mk300_custom.ufw` | 73.216 B | `93cb8facd3695b70152db4302c0717153fbcec107c899b161addd6102391382a` |
| `out/fw-mk300/app.bin` | 46.372 B (CRC-16/XMODEM `0xf866`) | `185b2f88a65ad9e1ddc38577678c3b3d89957bcce22b2dd3e74c1da73c0e7cc3` |

Verificações aprovadas: `.fwsc` sem wrapper == `.ufw` byte a byte; wrapper de 20 B nos offsets `47+48k`; header `JLUFW` (`chip=AC792N`, `ver=0x22ec`, 2 entradas, CRC ok); CRC-16/XMODEM de `flash.bin` (`0x8e7e`) e `tail.bin` (`0x879d`); entradas alinhadas a 512 B, sem sobreposição; diretórios `SYD` (`app_area_head`, `app.bin`) com `hcrc` ok; `app.bin` embutido == compilado; `flash.bin` (71.680 B) ≤ `PRCT` (1.327.104 B); `app.bin` ≤ 1.302.240 B; entry do ELF `0x18000120` (evidência `ENTRY` de `HARDWARE.md`); app dentro da janela SDRAM de 8 MiB; empacotamento determinístico. `nm`: 0 símbolos proibidos/indefinidos; FPU hardware `f32` ativa; SDRAM estática 40,04%.

Suíte completa (`./scripts/verify.sh FW-05`): build `pi32v2`, testes `fw-mk300` (protocolo/cenas/telemetria; persistência/NAM/IR), `core-dsp`, `web-editor` (vitest).

## 2. Por que a imagem NÃO está pronta para gravar (bloqueadores)

1. **Bootloader ausente.** O `flash.bin` custom só preenche `app_area_head`/`app.bin` (`+0x6000`/`+0x6120`); `0x0000–0x5FFF` (onde o `.fwsc` oficial carrega `uboot.boot`, `isd_config.ini`, `cfg_tool.bin`) fica `0xFF`. Gravar como imagem completa **apagaria o bootloader** → risco real de *brick*. O `.fwsc` oficial tem 10 entradas (`uboot.version`, `isd_config_offli`, `v_ota.bin`, `ota.bin`, `script.ver`, `farg.cfg`, `blimit.bin`…); a custom tem 2 (`flash.bin`, `tail.bin`).
2. **Startup mínimo.** `_start` só zera `.bss` e chama `fw_main`: não inicializa clocks, SDRAM, codec/ADC/DAC, USB-MIDI nem display/controles; não há RTOS. Esses registradores/pinos **não têm evidência** (`HARDWARE.md` §3). O firmware oficial (`app.bin`) é quem faz isso hoje.
3. **Driver físico de Flash/SFC ausente.** Só existe `FwFlashOps` abstrato (FW-04); sem backend, presets/NAM/IR não persistem. Tamanho de setor de 4 KiB é premissa (partições são múltiplos de 4096), sem JEDEC ID confirmado.
4. **Transporte USB-MIDI ausente.** `FwTransportOps` é interface; não há driver `Sinco-Midi` real.
5. **Desalinhamento `.mknam` × Editor Web.** O editor envia NAM como f32 cru (`META` = arch + nº pesos + bytes, sem topologia); o firmware exige `.mknam` completo (magic `MKNM`, header 32 B + gated/dilatações). Upload do editor atual seria rejeitado (`NACK` conteúdo). Solução futura: editor empacotar `.mknam` (ver `scripts/convert_nam.py`) **ou** estender `META` com topologia.
6. **Loader OTA/secure boot.** `ota.bin` valida CRC-16, chave de 16 bits e VID/PID; ausência de eFuse/secure boot só foi inferida por strings, `uboot.boot` não foi deofuscado (`HARDWARE.md` §3 item 5). Aceitação da imagem custom pelo loader é **não testada**.
7. **Orçamento de CPU não medido no alvo.** Auditoria de ciclos é estática/nativa (`FW_MEMORY_CPU_AUDIT.md`); sem medição no `AC792N`.

## 3. Checklist pré-gravação (todos exigidos antes de qualquer pedido de flash)

- [ ] Backup completo e verificado da Flash de 8 MiB lido da MK-300 (leitura, 2 leituras com hash idêntico) **e** do `MK300.fwsc` original guardado fora da máquina (cópia + SHA-256 `ae52fe4d…89585b9`).
- [ ] Método de recuperação independente testado/documentado (modo de boot/DFU do `AC792N`, programador SPI externo com clipe SOIC + JEDEC ID) — **hoje não confirmado**; exige abrir a MK-300 (HITL).
- [ ] Identificação do chip Flash (JEDEC ID) e tamanho de setor/página confirmados.
- [ ] Imagem de gravação que **preserve** `PRCT` oficial (`uboot.boot`, `isd_config.ini`, `cfg_tool.bin`) — gerar a partir do `flash.bin` oficial substituindo apenas `app.bin` e o diretório `app_area_head`, ou gravar só a região do `app`; decisão humana.
- [ ] Startup/driver mínimos com evidência literal (clock, SDRAM, áudio, USB) ou estratégia explícita de reuso do `app.bin` oficial (ex.: firmware custom como módulo, não substituto).
- [ ] Teste de aceitação em alvo seguro, sem risco de brick (placa-bancada/segunda unidade), se existir.
- [ ] Hashes da Seção 1 reconferidos imediatamente antes do envio; `./scripts/verify.sh FW-05` verde no mesmo commit.
- [ ] Alinhamento `.mknam` Editor Web × firmware resolvido (ou upload de NAM desabilitado na primeira gravação).
- [ ] Fonte de energia estável (USB direto, sem hub, bateria do notebook carregada); nenhum outro app usando a porta.

## 4. Procedimento de gravação (somente após aprovação humana)

1. Congelar commit; registrar SHA-256 dos artefatos; humano autoriza por escrito (Seção 6).
2. Executar backup (checklist) e confirmar hash.
3. Gravar **somente** a região mínima necessária (nunca `0x000000–0x005FFF`; nunca `key_mac` `0x7FF000`); `VM`/`USR` não devem ser apagados na primeira gravação.
4. Reler a região gravada e comparar CRC-16/SHA com a imagem.
5. Reiniciar; observar enumeração USB (`Sinco-Midi`), `PING`→`PONG` SysEx e tela/áudio. Critério de aprovação definido pelo humano.
6. Se qualquer passo falhar: parar, **não** reaplicar às cegas.

## 5. Contingência / recuperação

| Falha | Ação |
|---|---|
| Gravação interrompida / verificação ≠ | Não religar repetidamente; reler Flash; regravar backup da região afetada (modo de recuperação do SoC ou programador SPI externo). |
| Não enumera USB após gravar | Acessar modo de boot/DFU documentado (a confirmar); se indisponível, programador SPI externo restaurando o backup completo. |
| Boot loop / tela preta | Restaurar backup completo (`PRCT` primeiro); validar com CRC do `.fwsc` oficial. |
| `VM`/`USR` corrompidos | Fallback seguro de FW-04 (padrões); apagar apenas setores `VM`/`USR` do firmware custom. |

> A contingência por programador SPI externo e a existência de modo DFU são **hipóteses não confirmadas** (`HARDWARE.md` §3 itens 4–5); sem elas não há caminho de recuperação garantido.

## 6. Portão HITL — decisão humana necessária

O agente **pára aqui**. Para prosseguir o humano deve decidir/autorizar explicitamente: (a) estratégia de imagem (preservar `PRCT` oficial; substituir só `app`), (b) abrir a MK-300 para identificar Flash e obter caminho de recuperação, (c) aceitar ou não o risco de brick, (d) escopo de próximas demandas (startup/drivers, backend SFC, USB-MIDI, alinhamento `.mknam`). Sem autorização escrita, **nenhum comando de gravação será executado**.
