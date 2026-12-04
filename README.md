# ESP32-S3 N16R8 TFT Diagnostic & WebFlash

[![WebFlash](https://img.shields.io/badge/WebFlash-GitHub%20Pages-0284c7?style=for-the-badge&logo=googlechrome&logoColor=white)](https://duillio.github.io/ESP32-S3-N16R8-TFT-Tester/)
[![PlatformIO](https://img.shields.io/badge/PlatformIO-ESP32--S3-f97316?style=for-the-badge&logo=platformio&logoColor=white)](https://platformio.org/)
[![License: MIT](https://img.shields.io/badge/License-MIT-22c55e?style=for-the-badge)](LICENSE)

Projeto completo de firmware, diagnóstico interativo, recuperação de tela branca e **WebFlash pelo navegador** para validar a comunicação SPI entre um **ESP32-S3-WROOM-1 (N16R8)** e um display **2.4" TFT SPI 240×320 V1.2** (ILI9341 / ST7789 experimental), preservando integralmente a pinagem já montada.

> **Acesso direto à WebFlash (Chrome / Edge no Windows 11):**
> **https://duillio.github.io/ESP32-S3-N16R8-TFT-Tester/**

---

## 1. Objetivo do Projeto

- Validar e diagnosticar rapidamente displays TFT SPI 2,4" (240×320) conectados ao ESP32-S3 N16R8 sem necessidade de alterar jumpers ou instalar IDEs.
- Resolver o cenário clássico de **tela branca** (backlight funcionando, controlador sem inicialização) oferecendo perfis de clock SPI conservador (`1 MHz`), inversão de cores, driver alternativo (`ST7789`) e comandos seriais em tempo real.
- Executar automaticamente uma suíte completa de **9 testes visuais e de desempenho** sem depender de Wi-Fi, Bluetooth, internet, MISO, touchscreen ou microSD.
- Oferecer suporte opcional não-bloqueante para touchscreen resistivo (**XPT2046** com calibração salva na NVS) e leitor **microSD** (somente leitura/teste temporário não-destrutivo).

---

## 2. Hardware Compatível

### Placa ESP32-S3
- **Família:** ESP32-S3-CAM Dual USB-C (ou ESP32-S3 DevKitC compatível).
- **Módulo:** ESP32-S3-WROOM-1, variante **N16R8**.
- **CPU:** Xtensa LX7 Dual-Core @ **240 MHz**.
- **Flash:** **16 MB** QIO @ 80 MHz.
- **PSRAM:** **8 MB** Octal SPI (OPI) — caso indisponível, o firmware prossegue normalmente com os testes do display.
- **Nível lógico:** **3,3 V** estrito (nunca aplicar 5 V aos GPIOs).

### Display TFT
- **Modelo:** `2.4" TFT SPI 240X320 V1.2` (comercialmente semelhante ao MSP2402).
- **Resolução:** 240 × 320 pixels (RGB565).
- **Controlador gráfico provável:** `ILI9341` (com perfil experimental `ST7789` disponível).
- **Touchscreen opcional:** `XPT2046` resistivo.
- **Leitor microSD opcional:** integrado na placa do display.

---

## 3. Mapeamento Completo dos GPIOs (Pinagem Obrigatória)

Todos os perfis preservam exatamente esta pinagem, evitando pinos reservados à PSRAM (`GPIO35–37`), pinos de boot (`GPIO0, 3, 45, 46`), USB nativo (`GPIO19–20`) e UART0 (`GPIO43–44`).

### Display TFT — Conexão Principal (8 jumpers básicos + MISO opcional)

| Pino Display | Identificação | ESP32-S3 | Cor Sugerida | Função |
|---|---|---|---|---|
| 01 | `VCC` | `3V3` | Vermelho | Alimentação 3,3 V |
| 02 | `GND` | `GND` | Preto | Aterramento comum |
| 03 | `CS` | `GPIO10` | Amarelo | Chip Select do TFT |
| 04 | `RESET` | `GPIO14` | Roxo | Reset físico do controlador |
| 05 | `DC` | `GPIO9` | Laranja | Data / Command |
| 06 | `SDI(MOSI)` | `GPIO11` | Verde | Dados SPI (ESP32 → TFT) |
| 07 | `SCK` | `GPIO12` | Azul | Clock SPI |
| 08 | `LED` | `3V3` | Vermelho | Backlight |
| 09 | `SDO(MISO)` | `GPIO13` | Turquesa | Opcional — leitura de registradores |

### Touchscreen XPT2046 — Opcional (SPI compartilhado)

| Display TFT | ESP32-S3 |
|---|---|
| `T_CLK` | `GPIO12` |
| `T_CS` | `GPIO16` |
| `T_DIN` | `GPIO11` |
| `T_DO` | `GPIO13` |
| `T_IRQ` | `GPIO17` |

### MicroSD — Opcional (SPI compartilhado)

| Display TFT | ESP32-S3 |
|---|---|
| `SD_SCK` | `GPIO12` |
| `SD_MISO` | `GPIO13` |
| `SD_MOSI` | `GPIO11` |
| `SD_CS` | `GPIO18` |

---

## 4. Diagrama de Ligação Física

![Diagrama de ligação ESP32-S3 N16R8 para Display 2.4 TFT SPI](docs/wiring.svg)

---

## 5. Perfis de Firmware Disponíveis

| Perfil | Driver | SPI | Indicação de Uso |
|---|---|---|---|
| `standard` | `ILI9341` | 10 MHz | **Recomendado** — teste principal completo |
| `safe-mode` | `ILI9341` | 1 MHz | Recuperação de tela branca / jumpers longos |
| `inverted` | `ILI9341` | 10 MHz | Painéis com cores invertidas (branco↔preto) |
| `st7789` | `ST7789` | 10 MHz | Perfil experimental caso o chip não seja ILI9341 |
| `full-diagnostic` | `ILI9341` | 10 MHz | Diagnóstico completo com sondagem de Touch e microSD |
| `ov5640-diagnostic` | `OV5640` | N/A | **Novo** — Validação da câmera FPC via SCCB/PID + PSRAM (sem TFT) |
| `ov5640-tft-live` | `OV5640 + ILI9341` | 40 MHz | **Novo** — Câmera ao vivo no TFT 2,4" (320×240, HUD/FPS, GPIOs livres) |
| `ov5640-wifi` | `OV5640 + Wi-Fi` | N/A | Servidor MJPEG local (`192.168.4.1`) + fotos `.JPG` |
| `ili9341-tof` | `ILI9341 + VL53L0X/VL53L1X` | 10 MHz | Dashboard ToF (240×320 retrato), presença 60/65 cm e autodetecção I²C |
| `ili9341-tof-smiley` | `ILI9341 + VL53L0X/VL53L1X` | 10 MHz | Rosto de robô animado ("Estou sozinho" / "OIeeee" com sorriso e aceno) |
| `ili9341-mark1-voice` | `ILI9341 + ToF + MAX98357A` | 10 MHz | **Novo (Mark I)** — Smiley + Voz pt-BR (I²S), Wi-Fi (`http://mark-i.local`), UI Web & API REST |

### Pinagem do Sensor ToF VL53L0X / VL53L1X (Perfis 9, 10 e 11)

Mantém **100% da pinagem original do display TFT** (`CS=10`, `DC=9`, `RST=14`, `MOSI=11`, `SCK=12`, `MISO=13`) e adiciona apenas 4 fios I²C (3,3 V). Consulte também o guia completo em [docs/tof-sensor-guide.md](docs/tof-sensor-guide.md).

**[Abrir o guia de montagem e instalação no WebFlash](https://duillio.github.io/ESP32-S3-N16R8-TFT-Tester/#hardware-tof)** · [Consultar tabelas, diagramas e diagnóstico no GitHub](docs/guia-tof.md)

- **Identificação automática via registradores oficiais ST (não apenas endereço `0x29`):**
  - **VL53L0X (até ~200 cm):** leitura de 8 bits nos registradores `0xC0` (`0xEE`) e `0xC1` (`0xAA`).
  - **VL53L1X (até ~400 cm):** leitura de 16 bits nos registradores `0x010F..0x0110` (`0xEACC`).
- **Observação:** o sensor ToF mede distância de **objetos** à sua frente (≤ 60 cm ativa presença; ≥ 65 cm retorna à espera), não distinguindo pessoas de objetos.

#### Diagramas Visuais (ToF + ILI9341 + Protoboard + Smiley)

![ESP32-S3 + Sensor ToF](docs/images/esp32s3-tof-wiring.svg)
![ESP32-S3 + ILI9341 + Sensor ToF](docs/images/esp32s3-ili9341-tof-wiring.svg)
![Referência Lógica ESP32-S3 + ILI9341 + ToF](docs/images/esp32s3-ili9341-tof-reference.png)
![Montagem Completa em Protoboard](docs/images/esp32s3-breadboard-complete.svg)
![Estados Visuais do Smiley](docs/images/smiley-states-preview.svg)

---

### Projeto Mark I — Firmware 11 (`11. ILI9341 Standard + Sensor VL53L0X/VL53L1X + Smiley + Voz`)

O **Firmware 11 (`ili9341-mark1-voice`)** evolui o Smiley para um robô falante em **Português Brasileiro (pt-BR)** com conectividade **Wi-Fi**, interface web embarcada (`MARK I — AI Robot Control`) e **API REST local**.

#### Pinagem do Amplificador I²S MAX98357A (Firmware 11)

| MAX98357A | ESP32-S3 | Função |
|---|---|---|
| `BCLK` | `GPIO4` | Bit Clock I²S |
| `LRC` (`WS`) | `GPIO5` | Word Select / Left-Right Clock |
| `DIN` | `GPIO6` | Dados de áudio I²S |
| `GAIN` / `SD` | *N/C* | Padrão 9 dB / Sempre ativo |
| `GND` | `GND` | Terra comum com ESP32-S3 |
| `VIN` | `5V` | **Barramento 5 V separado do 3,3 V** do TFT/ToF |
| `SPK+` / `SPK-` | Alto-falante 4 Ω / 8 Ω | Saída ponte-H — **nunca ligar ao GND** |

![Diagrama Completo Projeto Mark I](docs/images/esp32s3-mark1-complete.svg)

#### Configuração Segura de Wi-Fi e Voz (Zero Credenciais no Código)

1. **Wi-Fi Manager integrado na WebFlash (Web Serial — sem ferramentas externas):**
   - Conecte a porta COM no **ESP32 Control Center** no topo da WebFlash.
   - O painel **Wi-Fi Manager — ESP32-S3** identifica automaticamente o Firmware 11 (`v2.5.0+`), exibe SSID, IP, MAC, gateway, máscara, RSSI/qualidade, canal e mDNS reais, executa scanner de redes sem bloquear o Smiley/ToF/áudio e permite conectar, salvar na NVS ou restaurar o padrão (`Casa`) sem gravar senhas no navegador nem nos logs.
   - Alternativamente, configure via Serial (`wifi Casa SUA_SENHA` e `tts http://IP_DO_SERVIDOR/tts`) ou pelo portal AP automático `Mark-I-Setup` (`http://192.168.4.1/`).
2. **Servidor TTS Local / Cloud (custo zero, pt-BR neural):** rode o servidor em [tts-backend/](tts-backend/README.md) no seu PC, Raspberry Pi ou VM Linux (`python server.py` na porta `5050`, com `edge-tts` + fallback `gTTS` / Piper).
3. **API REST Local do Mark I:** `GET /api/status`, `GET /api/sensor`, `POST /api/speak`, `POST /api/stop`, `POST /api/volume`, `GET /api/config`, `POST /api/config`, `POST /api/test-audio` (com suporte opcional a `X-MarkI-Token` / `Authorization: Bearer`).

### Conector FPC da Câmera OV5640 e Resolução de Conflitos de GPIO

Na placa **ESP32-S3-CAM N16R8 Dual USB-C**, o conector FPC interno da câmera usa os pinos `GPIO4–13` e `GPIO15–18` (`XCLK=15, PCLK=13, VSYNC=6, HREF=7, SIOD=4, SIOC=5, Y2..Y9=11,9,8,10,12,18,17,16`). Isso conflita com `GPIO9–13` da pinagem original somente-TFT.

Para operar **câmera + display simultaneamente** no perfil **`ov5640-tft-live`**, mova apenas **4 jumpers** (mantendo `VCC`, `GND`, `LED` e `RESET=GPIO14`):

| Display TFT | Somente TFT (Perfis 1–5) | OV5640 + TFT Live View (Perfil 7) | Posição na Placa |
|---|---|---|---|
| `VCC / LED` | `3V3` | `3V3` *(manter)* | Esq. Pos 01 |
| `GND` | `GND` | `GND` *(manter)* | Dir. Pos 20 |
| `RESET` | `GPIO14` | `GPIO14` *(manter)* | Esq. Pos 19 |
| `CS` | `GPIO10` (conflito `Y5`) | **`GPIO21`** | Dir. Pos 17 |
| `DC` | `GPIO9` (conflito `Y3`) | **`GPIO47`** | Dir. Pos 16 |
| `SDI(MOSI)` | `GPIO11` (conflito `Y2`) | **`GPIO41`** | Dir. Pos 06 |
| `SCK` | `GPIO12` (conflito `Y6`) | **`GPIO42`** | Dir. Pos 05 |
| `SDO(MISO)` | `GPIO13` (conflito `PCLK`) | **Desconectar** (ou `GPIO1`) | Dir. Pos 03 |

> **Atenção:** Nos perfis `ov5640-diagnostic` e `ov5640-wifi`, desconecte quaisquer jumpers ligados em `GPIO9–13` para não interferir no barramento DVP da OV5640.

---

## 6. Instalação

### Opção A — WebFlash pelo Navegador (Mais Fácil, Zero Instalação)
1. Conecte o ESP32-S3 ao computador Windows 11 via cabo USB-C de dados (preferencialmente na porta **USB-UART**).
2. Abra **[https://duillio.github.io/ESP32-S3-N16R8-TFT-Tester/](https://duillio.github.io/ESP32-S3-N16R8-TFT-Tester/)** no **Google Chrome** ou **Microsoft Edge**.
3. Selecione **ILI9341 Standard**.
4. Clique em **Instalar Firmware no ESP32-S3** e selecione a porta COM.
5. Ao finalizar, pressione **EN/RST** na placa e observe o display e o monitor serial integrado.

> A WebFlash **não apaga a Flash inteira** por padrão.

### Opção B — Ferramenta PowerShell para Windows 11
```powershell
.\scripts\flash_firmware.ps1
```
O script identifica automaticamente as portas COM, dispositivos USB seriais (CH340/CP210x/Espressif), Python e `esptool`, consulta o chip/Flash e grava o perfil selecionado após confirmação explícita.

### Opção C — PlatformIO (Compilação Local)
```bash
# Compilar e gravar o perfil padrão
pio run -e standard -t upload
pio device monitor -b 115200

# Compilar todos os 5 perfis, mesclar binários e gerar manifests
python scripts/build_firmware.py
python scripts/validate_firmware.py
```

### Opção D — `esptool` (Linha de Comando)
```bash
python -m esptool --chip esp32s3 --port COM5 --baud 460800 write-flash -z \
  --flash-mode dio --flash-freq 80m --flash-size 16MB \
  0x0 docs/firmware/standard/firmware-merged.bin
```
Endereços individuais validados no build do ESP32-S3:
- `0x0`: `bootloader.bin`
- `0x8000`: `partitions.bin`
- `0xe000`: `boot_app0.bin`
- `0x10000`: `firmware.bin`

### Opção E — Arduino IDE
1. Instale o pacote **esp32 by Espressif Systems** (v3.x+) no Gerenciador de Placas.
2. Selecione a placa **ESP32S3 Dev Module** com:
   - Flash Size: `16MB (128Mb)` | Flash Mode: `QIO 80MHz`
   - PSRAM: `OPI PSRAM`
   - Partition Scheme: `Default 4MB` ou `16M Flash (3MB APP/9.9MB FATFS)`
   - Upload Speed: `460800`
3. Instale as bibliotecas: `Adafruit GFX Library`, `Adafruit ILI9341`, `Adafruit BusIO`, `Adafruit ST7735 and ST7789 Library`, `XPT2046_Touchscreen`.
4. Copie os arquivos de `include/` e `src/` para uma pasta de sketch, renomeie `main.cpp` para `<pasta>.ino` e compile.

---

## 7. Comandos do Monitor Serial (115200 bps)

| Comando | Ação |
|---|---|
| `help` | Lista todos os comandos disponíveis |
| `info` | Exibe modelo do chip, revisão, CPU, Flash, PSRAM, Heap e status |
| `pins` | Mostra o mapeamento obrigatório de GPIOs |
| `test` / `loop` | Inicia ou alterna o loop automático dos 9 testes |
| `rgb` | Tela dividida R / G / B para conferência rápida |
| `red`, `green`, `blue`, `white`, `black` | Exibe cor sólida para inspeção |
| `bars` | Barras de cores padrão SMPTE (RGB/BGR e inversão) |
| `gradient` | Gradientes suaves de R, G, B e escala de cinza |
| `text` | Tela de tipografia e especificações de hardware |
| `shapes` | Formas geométricas, grade de pixels e gradientes |
| `rotation` | Testa rotações 0°, 90°, 180° e 270° |
| `deadpixel` | Padrões para inspeção visual de dead/stuck pixels |
| `benchmark` | Animação com medição de FPS e tempo de preenchimento |
| `dashboard` | Dashboard tecnológico de diagnóstico (320×240) |
| `invert` | Alterna inversão de cores em tempo real |
| `bgr` | Alterna ordem de cores BGR ↔ RGB (registrador MADCTL) |
| `driver` | Exibe perfil ativo e sonda registradores SPI via MISO |
| `spi 1` \| `4` \| `10` \| `20` \| `40` | Altera a frequência do barramento SPI (MHz) em tempo real |
| `altinit` | Envia sequência alternativa de inicialização para tela branca |
| `touch` | Abre tela interativa do XPT2046 (desenho + calibração NVS) |
| `sd` | Executa teste não-destrutivo no cartão microSD |
| `reset` | Executa reset físico no `GPIO14` e reinicializa o controlador |

---

## 8. Troubleshooting e Tela Branca

Consulte o guia técnico completo em **[docs/troubleshooting.md](docs/troubleshooting.md)** para:
- Sequência de recuperação de tela branca (`Safe Mode 1 MHz` → `driver` → `altinit` → `ST7789 Experimental`).
- Verificação do jumper `J1` e do regulador 3,3 V do módulo TFT.
- Procedimento de entrada em modo Download pelo botão `BOOT` + `EN/RST`.

---

## 9. Limitações Conhecidas e Notas Técnicas

- **Confirmação eletrônica vs. visual:** Sem `SDO(MISO)` conectado (ou em painéis sem leitura SPI habilitada), o ESP32-S3 apenas envia comandos unidirecionalmente. O firmware nunca declara "DISPLAY OK" automaticamente nesses casos — ele distingue `SPI:SENT`, `MISO:READ / N/C` e `VISUAL:USER CHECK`.
- **Inspeção de pixels defeituosos:** Dead pixels, stuck pixels e uniformidade de backlight exigem inspeção visual humana.
- **Testes físicos:** Os binários foram compilados e validados estruturalmente (headers ESP32-S3, endereços de Flash, manifests e checksums SHA-256), porém a validação visual final depende da gravação na placa física do usuário.

---

## 10. Referências Oficiais

- [Documentação Oficial Espressif ESP32-S3](https://docs.espressif.com/)
- [Documentação PlatformIO](https://docs.platformio.org/)
- [Adafruit ILI9341](https://github.com/adafruit/Adafruit_ILI9341) & [Adafruit GFX Library](https://github.com/adafruit/Adafruit-GFX-Library)
- [XPT2046_Touchscreen](https://github.com/PaulStoffregen/XPT2046_Touchscreen)
- [TFT_eSPI (referência alternativa)](https://github.com/Bodmer/TFT_eSPI)
- [ESP Web Tools](https://esphome.github.io/esp-web-tools/)
- [LCD Wiki — MSP2402 2.4" SPI Module](https://www.lcdwiki.com/)
