# Mark I — Servidor Local de Voz TTS em Português Brasileiro (pt-BR)

Este serviço FastAPI acompanha o **Firmware 11 (`11. ILI9341 Standard + Sensor VL53L0X/VL53L1X + Smiley + Voz`)** do **Projeto Mark I**.

Ele converte textos em **Português do Brasil (pt-BR)** em áudio **WAV PCM 24 kHz, 16-bit, mono** sem compressão, pronto para streaming HTTP direto ao ESP32-S3 e reprodução via amplificador I²S **MAX98357A**.

## Por que usar um Backend TTS Local?

- **Custo zero** (sem cartão de crédito, sem chaves pagas e sem limites restritivos).
- **Voz natural pt-BR** (neural via `edge-tts` ou 100% offline via **Piper TTS**).
- **Zero sobrecarga no ESP32-S3:** o microcontrolador recebe PCM pronto para tocar no I²S sem decodificação MP3 pesada, preservando RAM e mantendo a animação do Smiley suave.
- **Segurança:** nenhuma credencial ou chave de API precisa ser gravada no código-fonte ou no ESP32-S3.
- **Cache local:** frases repetidas (como *"Olá! Eu sou o Mark I!"*) são respondidas em poucos milissegundos.

---

## Pré-requisitos

1. **Python 3.10+**
2. **FFmpeg** disponível no `PATH` (para normalizar o áudio em WAV 24 kHz 16-bit mono):
   - **Windows 11:** `winget install Gyan.FFmpeg`
   - **Ubuntu/Debian/Raspberry Pi:** `sudo apt update && sudo apt install -y ffmpeg`

---

## Instalação e Execução Rápida (Windows 11 / Linux / macOS)

```bash
cd tts-backend
python -m venv .venv

# Windows (PowerShell):
.\.venv\Scripts\Activate.ps1

# Linux / macOS:
# source .venv/bin/activate

pip install -r requirements.txt
python server.py
```

O servidor iniciará em:
`http://0.0.0.0:5050`

Descubra o IP local do seu computador na rede Wi-Fi (`ipconfig` no Windows ou `hostname -I` no Linux), por exemplo `192.168.1.50`, e configure na interface web do Mark I (`http://mark-i.local`) em **Configurações → URL do Servidor TTS**:

```text
http://192.168.1.50:5050/tts
```

> **Firewall no Windows 11:** ao iniciar pela primeira vez, permita o acesso do Python na **Rede Privada** (ou libere a porta TCP `5050` no Windows Defender Firewall) para que o ESP32-S3 alcance o servidor na LAN.

---

## Execução com Docker

```bash
cd tts-backend
docker build -t mark1-tts .
docker run -d --name mark1-tts -p 5050:5050 --restart unless-stopped mark1-tts
```

---

## Modo 100% Offline (Opcional — Piper TTS)

Para rodar sem acesso à internet usando síntese neural local:

1. Instale o binário do [Piper TTS](https://github.com/rhasspy/piper/releases) e baixe um modelo pt-BR (ex.: `pt_BR-faber-medium.onnx` + `.json`).
2. Defina as variáveis de ambiente antes de rodar `server.py`:

```powershell
$env:TTS_ENGINE = "piper"
$env:PIPER_BIN = "C:\piper\piper.exe"
$env:PIPER_MODEL = "C:\piper\pt_BR-faber-medium.onnx"
python server.py
```

---

## Endpoints Disponíveis

| Método | Rota | Descrição |
|---|---|---|
| `GET` | `/health` | Verifica status, motor ativo (`edge` ou `piper`) e disponibilidade do `ffmpeg` |
| `GET` | `/voices` | Lista as vozes pt-BR suportadas (`pt-br-friendly`, `pt-br-female`, `pt-br-child`, `pt-br-calm`) |
| `POST` | `/tts` | Recebe JSON `{"text":"...","voice":"pt-br-friendly","speed":1.0}` e retorna `audio/wav` 24 kHz 16-bit mono |

### Teste rápido via PowerShell

```powershell
Invoke-RestMethod http://localhost:5050/health
Invoke-WebRequest -Method Post -Uri http://localhost:5050/tts `
  -ContentType "application/json" `
  -Body '{"text":"Olá! Eu sou o Mark I.","voice":"pt-br-friendly","speed":1.0}' `
  -OutFile teste.wav
```
