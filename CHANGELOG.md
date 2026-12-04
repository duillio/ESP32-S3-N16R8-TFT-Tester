# Changelog

Todas as alterações relevantes deste projeto serão documentadas neste arquivo.

O formato segue [Keep a Changelog](https://keepachangelog.com/pt-BR/1.1.0/) e este projeto adota [Versionamento Semântico](https://semver.org/lang/pt-BR/).

## [2.5.0] - 2026-12-04

### Adicionado / Refatorado
- **WebFlash — ESP32 Control Center & Wi-Fi Manager no topo da página:**
  - Layout reorganizado com duas colunas no topo em computadores (**60%** `Monitor Serial Integrado — ESP32 Control Center` à esquerda e **40%** `Wi-Fi Manager — ESP32-S3` à direita) e empilhamento responsivo em smartphones.
  - Monitor Serial aprimorado com 9 categorias coloridas (`BOOT`, `WIFI`, `IP`, `TFT`, `TOF`, `AUDIO`, `ERROR`, `WARN`, `SUCCESS`), filtro por categoria, timestamps opcionais, rolagem automática, pausa, copiar logs, exportar `.txt`, expansão de tela, contadores de mensagens/info/avisos/erros e limite de memória (`1200` entradas).
  - Novo painel **Wi-Fi Manager — ESP32-S3** usando a **mesma conexão Web Serial**: detecção automática de capacidades do firmware (`sys.info`), exibição de dados reais (status, SSID, IP, MAC, gateway, máscara, RSSI + qualidade % com barras gráficas, canal, hostname, mDNS, servidor web), acesso rápido à interface web local (`http://<IP>` e `http://mark-i.local`) e configuração wireless completa (scanner de redes, SSID, senha oculta/não logada/não salva no `localStorage`, conectar, desconectar, reconectar, salvar na NVS e restaurar Wi-Fi padrão).
  - Liberação automática da porta COM do Monitor Serial antes de iniciar o WebFlash (`esp-web-install-button`) com botão para reconectar após a gravação.
- **Firmware 11 (`ili9341-mark1-voice` v2.5.0):**
  - Protocolo serial estruturado JSON (`sys.info`, `wifi.status`, `wifi.scan` assíncrono não-bloqueante, `wifi.connect`, `wifi.disconnect`, `wifi.reconnect`, `wifi.save`, `wifi.reset`) + comandos textuais (`wifi status`, `wifi scan`, `wifi disconnect`, `wifi reconnect`, `wifi save`, `wifi reset`, `wifi ip`, `wifi info`), preservando integralmente os perfis 1 a 10.
- **Backend TTS (`tts-backend/`):**
  - Atualizado `edge-tts>=7.2.0` e adicionado fallback automático para `gTTS` (pt-BR) em ambientes cloud/GCP.

## [2.4.0] - 2026-12-04

### Adicionado
- **Projeto Mark I — Perfil 11 (`ili9341-mark1-voice` — `11. ILI9341 Standard + Sensor VL53L0X/VL53L1X + Smiley + Voz`):**
  - Arquitetura modular completa em 8 gerenciadores (`DisplayManager`, `SmileyAnimationManager`, `ToFSensorManager`, `AudioManager`, `TTSManager`, `WiFiManager`, `WebServerManager`, `ConfigurationManager`).
  - Áudio digital I²S via **MAX98357A** (`BCLK=GPIO4`, `LRC=GPIO5`, `DIN=GPIO6`, 24 kHz 16-bit mono PCM) com controle de volume digital, interrupção imediata, sinal de teste e animação da boca do Smiley sincronizada com a amplitude RMS do áudio.
  - Wi-Fi STA com SSID padrão `Casa` (senha configurável apenas localmente via NVS/Serial/Portal AP `Mark-I-Setup`, sem credenciais no repositório), mDNS `http://mark-i.local`, reconexão automática e operação offline segura.
  - Interface Web embarcada **`MARK I — AI Robot Control`** (status, envio de fala até 500 caracteres, 7 frases rápidas, histórico das últimas 10 falas, configurações persistidas em NVS) e API REST local (`/api/status`, `/api/sensor`, `/api/speak`, `/api/stop`, `/api/volume`, `/api/config`, `/api/test-audio`).
  - Backend TTS local em português brasileiro (`tts-backend/`: FastAPI + `edge-tts`/Piper + `ffmpeg` + Dockerfile) com custo zero e cache local.
- **Documentação Técnica & Diagramas Visuais (ToF + Mark I):**
  - Novo guia técnico completo [docs/tof-sensor-guide.md](docs/tof-sensor-guide.md) e nova seção **Hardware & Wiring Guide** na WebFlash (`docs/index.html`) com 6 diagramas (5 SVGs vetoriais + referência lógica PNG) ampliáveis e baixáveis.
  - Todos os 10 perfis anteriores preservados intactos.

## [2.3.0] - 2026-12-03

### Adicionado
- **Perfil 10 (`ili9341-tof-smiley` — `10. ILI9341 Standard + Sensor VL53L0X/VL53L1X + Smiley`):**
  - Personagem original de rosto de robô amarelo desenhado com primitivas `Adafruit_GFX` sobre fundo preto (sem depender de emojis Unicode, sem flickering).
  - Estado de espera: expressão séria/simpática com piscada suave a cada ~3,4 s e texto branco **`Estou sozinho`**.
  - Estado de presença (`<= 60 cm`, histerese `65 cm` + filtro de mediana): sorriso alegre, bochechas rosadas, olhos expressivos, mãozinha acenando animada e destaque **`OIeeee`**.
  - Autodetecção automática de `VL53L0X` / `VL53L1X` via I²C (`GPIO1`/`GPIO2`, `0x29`), preservando integralmente a pinagem e os perfis 1 a 9.

## [2.2.0] - 2026-12-03

### Corrigido / Reconstruído
- **Firmware 9 (`ili9341-tof` — `9. ILI9341 Standard + Sensor VL53L0X/VL53L1X`) reconstruído do zero:**
  - Removida alocação dinâmica de sprite `GFXcanvas16` (~56 KB) e tela de splash bloqueante antes do I²C; desenho direto e incremental no display sem depender de PSRAM.
  - Reproduzida fielmente a sequência comprovadamente funcional de inicialização do perfil `1. ILI9341 Standard` (reset físico 20/25/120 ms, `SPI.begin(12, 13, 11, -1)`, `begin(10 MHz)`, registradores `0x3A/0x33/0x37/0x13/0x29`, `delay(50)`, limpeza da GRAM em `rot 0` e retrato `240×320` em `rot 1`).
  - Nova arquitetura em 2 etapas: o dashboard estático (`#151A23`, gauge, card de presença, grade 2×2 e rodapé) é renderizado **antes** de inicializar o I²C (`GPIO1`/`GPIO2`), impedindo tela branca mesmo sem sensor conectado.
  - Adicionado *cache-busting* (`?v=<timestamp>`) no carregamento dos manifests da WebFlash (`docs/app.js`).

## [2.1.0] - 2026-12-03

### Adicionado
- **Perfil 9 (`ili9341-tof` — `9. ILI9341 Standard + Sensor VL53L0X/VL53L1X`):**
  - Firmware independente de medição de distância e detecção de presença com autodetecção automática via registradores oficiais STMicroelectronics (`0xC0/0xC1 = 0xEE/0xAA` para `VL53L0X` até 200 cm; `0x010F..0x0110 = 0xEACC` para `VL53L1X` até 400 cm) no barramento I²C (`SDA=GPIO1`, `SCL=GPIO2`, `0x29`, 100 kHz).
  - Dashboard escuro 240×320 em modo retrato com tela de boot de 8 etapas reais, cabeçalho com LED de status e modelo identificado, velocímetro semicircular animado sem flickering (`GFXcanvas16` off-screen sprite), card de presença com histerese (`<= 60 cm` detectada / `> 65 cm` ausente) e filtro de mediana de 5 amostras, grade 2×2 de metadados e reconexão automática a cada 3 segundos.
  - Integração completa na WebFlash, `README.md` e `scripts/flash_firmware.ps1`, preservando integralmente os 8 perfis anteriores.

## [2.0.0] - 2026-12-02

### Adicionado
- Suporte completo à câmera **OmniVision OV5640 (5 MP DVP)** conectada ao conector FPC interno da placa ESP32-S3-CAM N16R8 Dual USB-C (`XCLK=15, PCLK=13, VSYNC=6, HREF=7, SIOD=4, SIOC=5, Y2..Y9=11,9,8,10,12,18,17,16`).
- 3 novos perfis pré-compilados na WebFlash (preservando os 5 perfis TFT anteriores):
  - `ov5640-diagnostic`: diagnóstico exclusivo da câmera via SCCB/PID e validação de framebuffers na PSRAM (sem inicializar o TFT).
  - `ov5640-tft-live`: visualização ao vivo da OV5640 no display TFT 2,4" (320×240 RGB565, 40 MHz SPI, splash screen, HUD LIVE/FPS ocultável, mira central opcional e controles de imagem via serial), usando pinagem livre de conflitos (`CS=21, DC=47, RST=14, MOSI=41, SCK=42, MISO=1`).
  - `ov5640-wifi`: servidor web local (SoftAP `ESP32-S3-OV5640-CAM` em `192.168.4.1` + suporte STA via serial) com streaming MJPEG, captura de fotografias `.JPG` e ajustes de resolução/qualidade.
- Proteção em tempo de compilação (`static_assert` em `include/camera_config.h`) e validação automatizada em `scripts/validate_firmware.py` impedindo qualquer sobreposição entre pinos da câmera FPC e pinos do TFT.

## [1.0.1] - 2026-12-02

### Corrigido
- Habilitado `ARDUINO_USB_CDC_ON_BOOT=1` para saída Serial nativa via porta USB-OTG (VID `303A`).
- Inicialização manual do Chip Select (`ss=-1`) no barramento `FSPI`.

## [1.0.0] - 2026-12-02

### Adicionado
- Firmware completo de diagnóstico para ESP32-S3 N16R8 (16 MB Flash QIO, 8 MB PSRAM OPI) e display TFT SPI 2,4" 240×320 V1.2.
- 5 perfis pré-compilados com pinagem preservada:
  - `standard`: ILI9341 Standard (10 MHz SPI, recomendado).
  - `safe-mode`: ILI9341 Safe Mode (1 MHz SPI, temporização estendida para recuperação de tela branca).
  - `inverted`: ILI9341 Inverted Colors (inversão de cores ativada por padrão).
  - `st7789`: ST7789 Experimental (driver alternativo na mesma pinagem).
  - `full-diagnostic`: Diagnóstico completo incluindo sondagem opcional de touchscreen XPT2046 e microSD.
- 9 testes automáticos em loop: Inicialização, Cores Sólidas, Barras de Cores SMPTE, Textos e Especificações, Formas Geométricas e Gradientes, Rotação (0°/90°/180°/270°), Inspeção Visual de Pixels Defeituosos, Animação & Benchmark (FPS/Fill), e Dashboard Tecnológico 320×240.
- Monitor serial interativo (115200 bps) com 27+ comandos de diagnóstico, troca dinâmica de frequência SPI (1/4/10/20/40 MHz), inversão, ordem RGB/BGR, leitura de registradores via MISO e sequência alternativa de inicialização.
- Suporte opcional não-bloqueante ao touchscreen resistivo XPT2046 com desenho, botões virtuais e calibração em 4 pontos salva na NVS.
- Suporte opcional não-bloqueante e não-destrutivo ao leitor de cartão microSD.
- Aplicação WebFlash moderna (ESP Web Tools + Web Serial API) em dark mode com monitor serial integrado, prévia interativa das telas de teste, diagrama SVG de ligação e guia de recuperação de tela branca.
- Scripts de automação em Python (`build_firmware.py`, `generate_manifest.py`, `validate_firmware.py`) e ferramenta de diagnóstico/gravação para Windows 11 em PowerShell (`flash_firmware.ps1`).
- Pipelines GitHub Actions para compilação contínua, validação de artefatos, publicação da WebFlash no GitHub Pages e geração de releases.
