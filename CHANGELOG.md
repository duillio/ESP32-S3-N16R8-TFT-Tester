# Changelog

Todas as alterações relevantes deste projeto serão documentadas neste arquivo.

O formato segue [Keep a Changelog](https://keepachangelog.com/pt-BR/1.1.0/) e este projeto adota [Versionamento Semântico](https://semver.org/lang/pt-BR/).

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
