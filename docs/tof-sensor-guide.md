# Guia Técnico Completo — ESP32-S3 + ILI9341 + Sensor ToF (VL53L0X / VL53L1X) + Mark I

Este documento detalha a teoria de funcionamento, pinagem validada, diagramas de montagem, configuração de rede/TTS e solução de problemas para os firmwares **9 (Dashboard ToF)**, **10 (Smiley Interativo)** e **11 (Mark I — Smiley + Voz + Wi-Fi + Web Control)**.

---

## 1. Componentes Utilizados

| Componente | Especificação | Observação |
|---|---|---|
| **ESP32-S3 N16R8** | Flash 16 MB QIO • PSRAM 8 MB OPI • Dual-Core 240 MHz | Nível lógico 3,3 V estrito |
| **Display TFT ILI9341** | 2,4" • 240 × 320 pixels • SPI | 9 conexões (8 básicas + MISO opcional) |
| **Sensor ToF VL53L0X / VL53L1X** | STMicroelectronics • Laser IR 940 nm • I²C `0x29` | Apenas 4 jumpers (3,3 V) |
| **Amplificador I²S MAX98357A** *(Firmware 11)* | Classe D 3 W mono • 5 V | Alto-falante 4 Ω ou 8 Ω em `SPK+ / SPK-` |
| **Protoboard & Jumpers** | 830 pontos + fios Dupont | Verificar continuidade dos trilhos laterais |
| **Cabo USB-C de dados** | Alimentação + programação + monitor serial | Preferir porta com boa corrente para o áudio |

---

## 2. O que é a Tecnologia Time of Flight (ToF)?

A tecnologia **Time of Flight (Tempo de Voo)** mede a distância calculando o tempo exato que um pulso de **laser infravermelho invisível (940 nm, Classe 1 seguro para os olhos)** leva para sair do emissor VCSEL, atingir um objeto e retornar ao sensor SPAD (*Single Photon Avalanche Diode*):

$$d = \frac{c \cdot \Delta t}{2}$$

Diferente de sensores ultrassônicos (HC-SR04) ou infravermelhos analógicos (Sharp), o ToF mede diretamente o tempo de propagação da luz — o que garante medições estáveis em milímetros e independentes da cor do objeto na maior parte dos cenários.

### Diferenças entre VL53L0X e VL53L1X

| Característica | VL53L0X | VL53L1X |
|---|---|---|
| **Alcance nominal máximo** | até **200 cm** (2 m) | até **400 cm** (4 m) |
| **Endereço I²C padrão** | `0x29` | `0x29` |
| **Tamanho do endereço de registrador** | 8 bits | 16 bits |
| **Registrador oficial de ID (ST)** | `0xC0 = 0xEE`, `0xC1 = 0xAA` | `0x010F..0x0110 = 0xEACC` |
| **Identificação nos firmwares 9, 10 e 11** | Automática | Automática |
| **Driver selecionado automaticamente** | `pololu/VL53L0X @ 1.3.1` | `pololu/VL53L1X @ 1.3.1` (`Long`) |

### Detecção de Presença e Limitações Importantes
- **O sensor mede distância de objetos, não identifica pessoas exclusivamente:** qualquer objeto físico (mão, parede, cadeira, animal) dentro do cone de medição (~25°–27°) a até **60 cm** acionará o estado de presença.
- **Histerese anti-oscilação:** presença é ativada em `<= 60 cm` (confirmada por 2 leituras consecutivas filtradas por mediana de 5 amostras) e desativada apenas acima de `> 65 cm`. Entre `60` e `65 cm`, o estado anterior é mantido.
- **Limitações ambientais:** luz solar direta intensa (rica em infravermelho 940 nm), superfícies pretas foscas altamente absorventes ou espelhos inclinados reduzem o alcance efetivo e podem gerar leituras fora de alcance (`OUT_OF_RANGE`).

---

## 3. Pinagem Validada

### Display TFT ILI9341 (SPI — 10 MHz)

| Pino | Display ILI9341 | ESP32-S3 | Cor sugerida |
|---|---|---|---|
| 01 | `VCC` | `3V3` | Vermelho |
| 02 | `GND` | `GND` | Preto |
| 03 | `CS` | `GPIO10` | Amarelo |
| 04 | `RESET` | `GPIO14` | Roxo |
| 05 | `DC` | `GPIO9` | Laranja |
| 06 | `SDI/MOSI` | `GPIO11` | Verde |
| 07 | `SCK` | `GPIO12` | Azul |
| 08 | `LED` | `3V3` | Vermelho |
| 09 | `SDO/MISO` | `GPIO13` | Turquesa |

### Sensor ToF VL53L0X / VL53L1X (I²C — 100 kHz, `0x29`)

São necessários **apenas 4 jumpers**:

| Pino | Sensor VL53L0X/VL53L1X | ESP32-S3 | Cor sugerida |
|---|---|---|---|
| 01 | `VIN` | `3V3` | Vermelho |
| 02 | `GND` | `GND` | Preto |
| 03 | `SCL` | `GPIO2` | Amarelo |
| 04 | `SDA` | `GPIO1` | Verde |
| 05 | `GPIO1` | *Não conectado* | — |
| 06 | `XSHUT` | *Não conectado* | — |

> **Atenção:** o pino `GPIO1` impresso no módulo roxo do sensor ToF é uma saída de interrupção do próprio chip VL53L0X/VL53L1X e **deve ficar desconectado** — não o confunda com o `GPIO1` (`SDA`) do ESP32-S3!

### Amplificador I²S MAX98357A *(exclusivo do Firmware 11 — Mark I)*

Ordem física dos pinos da esquerda para a direita:

| Pino | MAX98357A | ESP32-S3 | Observação |
|---|---|---|---|
| 01 | `LRC / WS` | `GPIO5` | Word Select I²S |
| 02 | `BCLK` | `GPIO4` | Bit Clock I²S |
| 03 | `DIN` | `GPIO6` | Dados I²S (`DOUT` do ESP32) |
| 04 | `GAIN` | *Não conectado* | Ganho padrão 9 dB |
| 05 | `SD` | *Não conectado* | Habilitação integrada |
| 06 | `GND` | `GND` | Terra comum |
| 07 | `VIN` | `5V` | Barramento 5 V separado do 3,3 V |

> Conecte o alto-falante (4 Ω ou 8 Ω) diretamente aos terminais **`SPK+` e `SPK−`**. Nunca conecte nenhum terminal do alto-falante ao `GND`.

---

## 4. Diagramas de Conexão

### Diagrama A — ESP32-S3 + Sensor ToF (4 Jumpers)
![Diagrama A: ESP32-S3 + Sensor ToF](images/esp32s3-tof-wiring.svg)

### Diagrama B — ESP32-S3 + Display ILI9341 + Sensor ToF
![Diagrama B: ESP32-S3 + ILI9341 + ToF](images/esp32s3-ili9341-tof-wiring.svg)

### Referência Lógica de Montagem
![Referência lógica de montagem ESP32-S3 + ILI9341 + ToF](images/esp32s3-ili9341-tof-reference.png)

### Diagrama C — Montagem Completa em Protoboard
![Diagrama C: Montagem completa em protoboard](images/esp32s3-breadboard-complete.svg)

### Diagrama Completo Mark I (Firmware 11 — com MAX98357A)
![Diagrama Mark I completo](images/esp32s3-mark1-complete.svg)

### Prévia dos Estados do Personagem Smiley (Firmwares 10 e 11)
![Estados do personagem Smiley](images/smiley-states-preview.svg)

---

## 5. Guia de Solução de Problemas (Troubleshooting)

| Problema | Verificação recomendada |
|---|---|
| **Display branco** | Conferir pinagem SPI (`CS=10`, `DC=9`, `RST=14`, `MOSI=11`, `SCK=12`) e garantir uso da versão mais recente do firmware (Stage 1 renderiza antes do I²C). |
| **Sensor não encontrado** | Medir 3,3 V entre `VIN` e `GND` do módulo ToF; verificar continuidade dos trilhos da protoboard (algumas têm divisão no meio). |
| **Sem resposta em `0x29`** | Conferir `SDA→GPIO1` e `SCL→GPIO2` (sem inverter); garantir que o pino `GPIO1` do módulo ToF está desconectado; enviar `scan` no Monitor Serial. |
| **Modelo não identificado** | Consultar no Monitor Serial os registradores lidos (`0xC0/0xC1` para VL53L0X, `0x010F` para VL53L1X) e confirmar se o módulo é ST original. |
| **Medição instável** | Remover película protetora (amarela/transparente) da lente óptica do sensor; evitar luz solar direta no receptor. |
| **Presença alternando rapidamente** | Conferir a histerese (60 cm ON / 65 cm OFF); ajustar se necessário com `threshold <cm>` no Monitor Serial ou pela interface web do Mark I. |
| **Firmware antigo após instalação** | Atualizar a página WebFlash com `Ctrl + F5` e conferir a versão/SHA-256 exibida antes de clicar em Instalar. |

### Diagnóstico pelo Monitor Serial (`115200 baud`)
Conecte o **Monitor Serial Integrado** na página WebFlash a `115200 bps` e pressione `EN/RST` para acompanhar cada etapa (`[BOOT]`, `[SPI]`, `[TFT]`, `[I2C]`, `[TOF]`, `[DISTANCE]`, `[PRESENCE]`). Comandos úteis: `help`, `info`, `scan`, `reinit`, `threshold 60`, `rot 0|1|2|3`.
