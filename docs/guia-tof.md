## Montagem com ESP32-S3, ILI9341 e sensor ToF

Os perfis 9 e 10 usam a mesma montagem. Separe um ESP32-S3 N16R8 (16 MB de flash e 8 MB de PSRAM), um TFT SPI ILI9341 de 240 × 320 pixels, um módulo VL53L0X ou VL53L1X compatível com alimentação de 3,3 V, protoboard, jumpers e cabo USB de dados.

[![Montagem lógica com protoboard, alimentação compartilhada, display SPI e sensor I²C](images/montagem-tof.png)](images/montagem-tof.png)

### Monte com a placa desligada

1. Leve 3V3 ao barramento positivo e GND ao negativo da protoboard. Verifique a continuidade de cada trilho com a alimentação desligada. Se houver uma interrupção entre dois trechos utilizados, una positivo a positivo e terra a terra.
2. Conecte o display conforme a tabela. Distribua 3,3 V para VCC e LED e ligue GND ao terra comum. Confira os nomes impressos nos módulos, pois a posição física pode variar.
3. Use quatro jumpers para o ToF. O GPIO1 **do ESP32-S3** recebe SDA. O GPIO1 **do módulo ToF** é uma saída de interrupção e fica livre, assim como XSHUT.
4. Confira os dois barramentos e a polaridade antes de conectar o USB. O display usa SPI e o sensor usa I²C a 100 kHz.

#### Display ILI9341

| Pino | Terminal | ESP32-S3 | Cor sugerida |
| --- | --- | --- | --- |
| 01 | VCC | 3V3 | Vermelho |
| 02 | GND | GND | Preto |
| 03 | CS | GPIO10 | Amarelo |
| 04 | RESET | GPIO14 | Roxo |
| 05 | DC | GPIO9 | Laranja |
| 06 | SDI/MOSI | GPIO11 | Verde |
| 07 | SCK | GPIO12 | Azul |
| 08 | LED | 3V3 | Vermelho |
| 09 | SDO/MISO | GPIO13 | Turquesa |

#### Sensor VL53L0X ou VL53L1X

| Pino | Terminal | ESP32-S3 | Cor sugerida |
| --- | --- | --- | --- |
| 01 | VIN | 3V3 | Vermelho |
| 02 | GND | GND | Preto |
| 03 | SCL | GPIO2 | Amarelo |
| 04 | SDA | GPIO1 | Verde |
| 05 | GPIO1 | Livre | — |
| 06 | XSHUT | Livre | — |

[Diagrama do display](wiring.svg) · [Sensor e quatro jumpers](images/esp32s3-tof-wiring.svg) · [Display e sensor juntos](images/esp32s3-ili9341-tof-wiring.svg) · [Montagem com protoboard](images/montagem-tof.png)

### Escolha e instale o firmware

1. Abra o [WebFlash](https://duillio.github.io/ESP32-S3-N16R8-TFT-Tester/#flasher) no Chrome ou Edge em um computador. Conecte a placa com o cabo de dados e feche outros monitores que estejam usando a porta serial.
2. Selecione **9. ILI9341 Standard + Sensor VL53L0X/VL53L1X** para conferir a montagem. Clique em **Instalar Firmware no ESP32-S3**, escolha a porta da placa e acompanhe a gravação até o fim.
3. Aproxime um objeto a menos de 60 cm. O painel mostra distância em centímetros, medidor semicircular e estado de presença. Afaste o objeto além de 65 cm e aguarde a atualização. Entre os limiares, o estado anterior é preservado.
4. Para usar o personagem, repita a instalação com **10. ILI9341 Standard + Sensor VL53L0X/VL53L1X + Smiley**. Sobre fundo preto, o rosto amarelo pisca e exibe “Estou sozinho” em branco. Ao detectar proximidade, ele sorri, acena e exibe “OIeeee” em verde-menta.

![Prévia ilustrativa das duas expressões do perfil 10](images/smiley.svg)

### Como a distância vira presença

O sensor emite luz laser infravermelha e estima a distância pelo tempo de ida e volta da luz refletida (Time of Flight). Os dois modelos respondem normalmente em `0x29` no I²C. O firmware lê os registradores de identificação e inicia o driver correspondente. O alcance nominal é de até 2 m para o VL53L0X e até 4 m para o VL53L1X. Luz ambiente intensa, inclinação e refletividade do alvo podem reduzir o alcance útil.

Qualquer objeto próximo pode acionar a presença. Ambos os perfis filtram as medidas e exigem leituras consecutivas para mudar de estado. Com os limites padrão, a aproximação conta a partir de 60 cm inclusive e o afastamento acima de 65 cm ou fora de alcance. Uma leitura inválida isolada não equivale a afastamento.

### Diagnóstico com o perfil 9

Abra o monitor serial a **115200 baud** e clique em **Conectar Porta COM**. Reinicie a placa para acompanhar a sequência de inicialização. Use `info` para consultar o modelo identificado e os registradores. No perfil 9, `scan` solicita uma nova busca e `reinit` reinicializa o sensor.

| Sintoma | O que conferir |
| --- | --- |
| Display branco | Verifique VCC, LED e GND, depois CS, RESET, DC e os sinais SPI. Use a tabela do ILI9341 dos perfis 9 e 10. |
| Sensor ausente ou sem resposta em 0x29 | Confira 3,3 V, terra comum, continuidade dos trilhos e SDA/SCL. Verifique os pull-ups do módulo para 3,3 V. Procure `[I2C] Found 0x29` após a varredura. |
| Há resposta, mas o modelo é desconhecido | Confira a identificação no log. No VL53L0X, os registradores 0xC0 e 0xC1 retornam 0xEE e 0xAA. No VL53L1X, 0x010F e 0x0110 retornam 0xEA e 0xCC. |
| Distância instável | Teste com um alvo fixo de frente para o sensor, em luz indireta. Compare as mensagens `[DISTANCE]` e `[PRESENCE]` com o painel. |
| Presença oscila | Teste primeiro bem abaixo de 60 cm e depois acima de 65 cm. Confira os limites configurados e mantenha o alvo parado por várias leituras. |
| Firmware antigo após a instalação | Confira o perfil selecionado e a versão em **Ver manifest.json**. Recarregue o WebFlash sem cache, reinstale e confira a identificação no log de inicialização. |

Se a comunicação cair, o firmware volta a procurar o sensor em intervalos de cerca de três segundos. A ordem de diagnóstico é alimentação, endereço I²C, identificação do modelo e, por fim, leituras válidas de distância.
