# Guia de Troubleshooting — Tela Branca e Diagnóstico SPI (ESP32-S3 N16R8)

Este guia foi elaborado especificamente para o conjunto **ESP32-S3-WROOM-1 (N16R8)** + **Display 2.4" TFT SPI 240×320 V1.2** utilizando a pinagem obrigatória do projeto.

---

## 1. Por que o display acende completamente branco?

Quando o display acende com fundo branco uniforme, o circuito de **backlight (`LED`)** está recebendo alimentação corretamente (3,3 V). Entretanto, o controlador gráfico interno (provavelmente `ILI9341` ou variante compatível) **não recebeu ou não interpretou a sequência de inicialização SPI**.

As causas mais frequentes, em ordem de probabilidade, são:

1. **Frequência SPI muito alta para jumpers longos/protoboard** (ex.: 40 MHz em fios Dupont soltos).
2. **Inversão ou mau contato em um dos 5 sinais críticos**: `CS (GPIO10)`, `RESET (GPIO14)`, `DC (GPIO9)`, `MOSI (GPIO11)` ou `SCK (GPIO12)`.
3. **Pino `RESET` flutuando ou não conectado** — sem pulso físico de reset, muitos módulos V1.2 permanecem em tela branca.
4. **Jumper `J1` na traseira do display** incompatível com alimentação de 3,3 V.
5. **Controlador gráfico diferente do esperado** (por exemplo, `ST7789` em vez de `ILI9341`).
6. **Falta de aterramento comum (`GND`)** ou queda de tensão na linha `3V3`.

---

## 2. Procedimento passo a passo de recuperação (sem trocar jumpers)

### Passo 1 — Testar o perfil `ILI9341 Safe Mode (1 MHz)`
1. Abra a WebFlash e grave o perfil **ILI9341 Safe Mode**.
2. Reinicie o ESP32-S3 pelo botão `EN/RST`.
3. Se a imagem aparecer em 1 MHz mas falhar em 10 MHz, o problema é **integridade de sinal** (jumpers longos, protoboard oxidada ou solda fria).

### Passo 2 — Consultar o Monitor Serial (115200 bps)
Abra o monitor serial integrado na WebFlash (ou PlatformIO) e execute:

```text
info
pins
driver
```

- Se `SDO(MISO)` estiver conectado ao `GPIO13`, o comando `driver` tentará ler os registradores `0x04` (RDDID) e `0xD3` (ID4).
- **Atenção:** Leituras `0x00` ou `0xFF` são **inconclusivas** (ocorrem normalmente quando `SDO(MISO)` não está conectado ou quando o módulo não expõe leitura SPI). Não assuma que o display está queimado apenas por ler `0x00`/`0xFF`.
- Se `0xD3` retornar `00 93 41`, o controlador é confirmado como **ILI9341**.
- Se `0x04` retornar `85 85 52`, o controlador é confirmado como **ST7789**.

### Passo 3 — Testar sequência alternativa e ajustes em tempo real
No monitor serial, execute em ordem:

```text
spi 1
altinit
rgb
invert
bgr
```

- `altinit`: envia uma sequência de inicialização de baixo nível com temporizações estendidas.
- `invert`: corrige cores invertidas (branco virando preto, azul virando amarelo).
- `bgr`: corrige troca entre vermelho e azul (RGB ↔ BGR).

### Passo 4 — Testar o perfil `ST7789 Experimental`
Se a tela continuar completamente branca mesmo em `Safe Mode (1 MHz)` e com ligações conferidas, grave o perfil **ST7789 Experimental** pela WebFlash (mantendo exatamente os mesmos jumpers).

---

## 3. Verificação física de hardware (Checklist)

### Continuidade e conexões obrigatórias

| Pino Display | Pino ESP32-S3 | Verificação |
|---|---|---|
| `01 VCC` | `3V3` | Medir 3,25 V – 3,35 V com multímetro no pino do display |
| `02 GND` | `GND` | Continuidade (< 1 Ω) com o GND do ESP32-S3 |
| `03 CS` | `GPIO10` | Não inverter com `DC` ou `RESET` |
| `04 RESET` | `GPIO14` | Obrigatório estar conectado (não deixar flutuando) |
| `05 DC` | `GPIO9` | Crucial: se `DC` falhar, comandos viram dados e a tela fica branca |
| `06 SDI(MOSI)` | `GPIO11` | Saída de dados do ESP32 para o display |
| `07 SCK` | `GPIO12` | Clock SPI |
| `08 LED` | `3V3` | Backlight (já confirmado se a tela acende branca) |
| `09 SDO(MISO)` | `GPIO13` | Opcional para exibição; necessário apenas para leitura de registradores |

### Jumper `J1` no verso da placa do display (`2.4" TFT SPI V1.2`)

Módulos semelhantes ao **MSP2402** possuem um regulador LDO de 3,3 V (`U1`, geralmente XC6206/662K) e um jumper de solda marcado **`J1`**:

- **`J1` ABERTO:** o pino `VCC` passa pelo regulador LDO (`U1`). Se alimentado com 3,3 V em `VCC`, a tensão após o LDO pode cair para ~2,8–3,0 V, o que em alguns lotes impede o controlador gráfico de inicializar mesmo com o backlight aceso.
- **`J1` FECHADO (em curto com solda):** faz bypass do regulador LDO, enviando a tensão de `VCC` diretamente ao controlador lógico. **Com `J1` fechado, NUNCA alimente `VCC` com 5 V** — utilize exclusivamente **3,3 V**.

> **Aviso de segurança:** Não conecte `VCC` em 5 V sem antes inspecionar visualmente a revisão do módulo, confirmar a presença do regulador `U1` e garantir que `J1` está **aberto**. Os sinais lógicos (`CS`, `RESET`, `DC`, `MOSI`, `SCK`, `MISO`) devem permanecer sempre em **3,3 V** no ESP32-S3.

---

## 4. Recuperação do ESP32-S3 pelo botão `BOOT`

Caso o navegador (WebFlash) ou o `esptool` não consigam conectar automaticamente:

1. Conecte o cabo USB-C na porta **USB-UART** da placa (tente a outra porta USB-C caso nenhuma porta COM apareça).
2. **Pressione e segure** o botão `BOOT` (GPIO0).
3. Enquanto segura `BOOT`, pressione e solte rapidamente o botão `EN/RST`.
4. **Solte** o botão `BOOT`.
5. Clique imediatamente em **Instalar Firmware** na WebFlash e selecione a porta COM.
6. Ao final da gravação, pressione `EN/RST` uma vez para iniciar o firmware.
