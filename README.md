<div align="center">

# ESP32 Light Trend Predictor

**Estação de luminosidade que não só mede a luz, mas diz para onde ela está indo — e quando vai escurecer.**

[![CI](https://github.com/Grolla05/ESP32-Light-Trend-Predictor/actions/workflows/ci.yml/badge.svg)](https://github.com/Grolla05/ESP32-Light-Trend-Predictor/actions/workflows/ci.yml)
![C++](https://img.shields.io/badge/linguagem-C%2B%2B-orange)
![ESP32](https://img.shields.io/badge/plataforma-ESP32-blue)
![Arduino core 3.x](https://img.shields.io/badge/arduino--esp32-3.1.1-teal)

[**🔌 Esquemático**](Esquemático/light_trend_predictor.asc) · [**💾 Firmware**](sketch_light_trend_predictor/) · [**🧪 Testes**](tests/)

</div>

---

## 👋 Bem-vindo

O **Light Trend Predictor** lê um LDR dez vezes por segundo, suaviza o sinal, guarda os últimos 12 segundos num **buffer circular** e ajusta uma reta por **mínimos quadrados**. A inclinação dessa reta vira uma tendência (**subindo**, **estável** ou **descendo**) e uma previsão do tipo *"escurece em 2,5 min"*. Tudo aparece na tela OLED com uma seta e num dashboard web com gráfico, servido pelo próprio ESP32.

É o projeto #11 do roadmap ESP32: o foco é tratar a leitura do sensor como **série temporal**, e não como um número solto.

## 🧠 Como funciona

```
LDR (GPIO34) ── 10 Hz ──► % de luz ──► EMA (α = 0,2) ──► buffer circular (120 amostras = 12 s)
                                                              │
                                    regressão linear ◄────────┘
                                          │ slope (%/min)
     pot (GPIO35) ──► banda morta ──► classificador com histerese ──► subindo / estável / descendo
                                          │
                                          └──► ETA até 20 % (escurecendo) ou 80 % (clareando)
```

- **Filtro EMA** antes da regressão: o LDR é ruidoso e sem ele a tendência pisca.
- **Banda morta ajustável** pelo potenciômetro (1 a 30 %/min): define o que conta como "mudando".
- **Histerese**: para entrar em *subindo* o slope precisa passar da banda inteira; para sair, cair abaixo da metade dela. Sem isso, um slope perto da borda trocaria de estado a cada amostra.
- **Previsão**: com a reta ajustada, calcula em quantos segundos a luz cruza o limiar na direção da tendência. Se estiver estável, indo para o lado errado ou longe demais (> 24 h), não prevê nada.

## ✨ Destaques

- Leitura com `analogReadMilliVolts()` (calibração de fábrica) e média de 8 leituras por amostra
- Buffer circular sem alocação dinâmica e sem overflow de índice, testado com 120 mil voltas
- Regressão com x centrado na média: estável em float mesmo com valores grandes
- `GET /api/trend` em JSON e dashboard em canvas puro, **sem internet e sem bibliotecas externas**
- Acesso por `http://tendencia.local` (mDNS) ou pelo IP mostrado na OLED
- Botão alterna a OLED entre **resumo** (valor grande + seta + ETA) e **gráfico** da janela
- Lógica 100 % separada do hardware, com **48 testes automatizados** rodando no PC

## 🔩 Hardware

| Componente | Qtd | Função |
|---|:---:|---|
| ESP32 DevKit (WROOM-32) | 1 | Amostragem, cálculo, Wi-Fi e servidor web |
| LDR 5 mm (GL5528 ou similar) | 1 | Sensor de luminosidade |
| Resistor 10 kΩ | 1 | Parte de baixo do divisor do LDR |
| Capacitor 100 nF | 1 | Filtro RC na entrada do ADC |
| Potenciômetro 10 kΩ | 1 | Largura da banda morta |
| Botão tátil | 1 | Troca a tela da OLED |
| OLED SSD1306 128×64 I2C | 1 | Valor, seta de tendência, ETA e gráfico |
| Resistor 4,7 kΩ | 2 | Pull-up I2C (opcional, muitos módulos já trazem) |

## 🔌 Ligações

| ESP32 | Componente |
|---|---|
| GPIO34 (ADC1) | Junção LDR / 10 kΩ / 100 nF (LDR no 3V3, 10 kΩ e capacitor no GND) |
| GPIO35 (ADC1) | Cursor do potenciômetro (pontas em 3V3 e GND) |
| GPIO4 | Botão (outro lado no GND, pull-up interno) |
| GPIO21 | SDA da OLED |
| GPIO22 | SCL da OLED |
| 3V3 / GND | VCC / GND da OLED, LDR e potenciômetro |

> LDR e potenciômetro ficam no **ADC1** (GPIO32–39) de propósito: o ADC2 para de funcionar quando o Wi-Fi está ligado.

O esquemático completo está em [`Esquemático/light_trend_predictor.asc`](Esquemático/light_trend_predictor.asc) (LTspice). Ele já vem com `.step` no valor do LDR (200 Ω até 1 MΩ) para ver a tensão no GPIO34 do sol ao escuro.

## 🌐 API

| Rota | Resposta |
|---|---|
| `GET /` | Dashboard com cartões e gráfico da janela + reta de regressão |
| `GET /api/trend` | Tendência atual (abaixo) |
| `GET /api/series` | `{"dt":0.10,"y":[...]}` — as 120 amostras filtradas |

```json
{"slope":-12.35,"trend":"descendo","last":55.50,"min":40.00,"max":70.25,
 "eta_s":123.40,"band":3.00,"threshold":20.00,"n":120}
```

`slope` em %/min, `last`/`min`/`max` em % de luz, `eta_s` em segundos (`null` quando não há previsão), `band` é a banda morta atual e `n` o número de amostras na janela.

## 🚀 Começar

1. Instale o core **esp32 3.1.1** e as bibliotecas listadas em [`sketch.yaml`](sketch_light_trend_predictor/sketch.yaml) (Adafruit SSD1306, GFX e BusIO).
2. Copie `secrets_example.h` para `secrets.h` e preencha SSID e senha (o arquivo não é versionado).
3. Abra `sketch_light_trend_predictor.ino` na Arduino IDE, placa **ESP32 Dev Module**, e envie.
4. Acesse o IP que aparece na OLED (ou `http://tendencia.local`). Teste com uma lanterna ou fechando a cortina.

Via linha de comando: `arduino-cli compile --profile ci sketch_light_trend_predictor`.

## 🧪 Testes

Toda a lógica (buffer circular, EMA, regressão, classificador, ETA e JSON) está em `ring_buffer.h` e `trend.h/.cpp`, em C++ puro, e é testada no PC com [Unity](https://github.com/ThrowTheSwitch/Unity):

```bash
make -C tests            # Linux / macOS / CI
mingw32-make -C tests    # Windows (MSYS2 UCRT64)
```

Os testes usam séries sintéticas (rampa, constante, ruído determinístico e uma "cortina fechando" passando pelo pipeline completo). O CI (GitHub Actions) roda a suíte e compila o firmware para ESP32 em todo push e pull request.

## 📌 Status

- [x] Firmware, testes automatizados, esquemático e documentação
- [ ] Montagem do circuito com base no esquemático LTspice
- [ ] Teste manual na placa (lanterna / cortina) e ajuste de `EMA_ALPHA` e da faixa da banda morta
- [ ] Fotos em `circuit_images/`

## 👤 Autor

| [<img src="https://github.com/Grolla05.png" width="80"><br>**Felipe Grolla Freitas**](https://github.com/Grolla05) |
| :---: |

<div align="center">

Projeto de estudos · ESP32 Projects · Roadmap #11

</div>
