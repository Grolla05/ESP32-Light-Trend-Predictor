/*
 * Estação de Luminosidade com Predição de Tendência — ESP32 + LDR + OLED SSD1306
 * Autor: Felipe Grolla
 *
 *   GPIO34 (ADC1_CH6) <- divisor 3V3 - LDR - GPIO34 - 10k - GND   (mais luz = mais tensão)
 *   GPIO35 (ADC1_CH7) <- cursor do potenciômetro 10k (pontas em 3V3 e GND): banda morta
 *   GPIO4             <- botão para GND (INPUT_PULLUP): troca a tela da OLED
 *   GPIO21 -> SDA da OLED          GPIO22 -> SCL da OLED          3V3 / GND comuns
 *
 * Pipeline (a cada 100 ms = 10 Hz):
 *   analogReadMilliVolts -> % de luz -> EMA -> buffer circular (120 amostras = 12 s)
 *   -> regressão linear (slope) -> classificador com banda morta (pot) + histerese
 *   -> previsão "atinge o limiar em X min".
 *
 * HTTP:  GET /             dashboard com gráfico (canvas, sem internet)
 *        GET /api/trend    {slope, trend, last, min, max, eta_s, band, threshold, n}
 *        GET /api/series   {dt, y:[...]} janela atual para o gráfico
 *
 * Toda a lógica está em trend.h / ring_buffer.h (C++ puro, testada em tests/).
 * Este .ino só cuida de hardware, rede e desenho.
 * Credenciais: copie secrets_example.h para secrets.h e preencha.
 */

#include <WiFi.h>
#include <WebServer.h>
#include <ESPmDNS.h>
#include <Wire.h>
#include <Adafruit_GFX.h>
#include <Adafruit_SSD1306.h>
#include "secrets.h"
#include "debounce.h"
#include "ring_buffer.h"
#include "trend.h"
#include "dashboard_html.h"

#define OLED_LARGURA   128
#define OLED_ALTURA     64
#define OLED_ENDERECO 0x3C

const uint8_t PIN_SDA   = 21;
const uint8_t PIN_SCL   = 22;
const uint8_t PIN_LDR   = 34;   // ADC1: continua funcionando com Wi-Fi ligado
const uint8_t PIN_POT   = 35;   // ADC1
const uint8_t PIN_BOTAO = 4;

#define WIFI_RETRY_MS    10000UL
#define AMOSTRA_MS         100UL   // 10 Hz
#define FRAME_MS           200UL
#define OVERSAMPLE           8     // leituras médias por amostra (reduz ruído do ADC)
#define JANELA             120     // amostras no buffer circular
#define MIN_AMOSTRAS        20     // abaixo disso não classifica
#define EMA_ALPHA         0.2f
#define BANDA_MIN_PMIN    1.0f     // banda morta mínima (%/min), pot no zero
#define BANDA_MAX_PMIN   30.0f     // banda morta máxima (%/min), pot no máximo
#define HISTERESE_SAIDA   0.5f     // sai da tendência quando |slope| < banda * 0,5
#define LIMIAR_ESCURO    20.0f     // % — previsão quando está escurecendo
#define LIMIAR_CLARO     80.0f     // % — previsão quando está clareando
#define ETA_MAX_S      86400.0f

const float DT_S = AMOSTRA_MS / 1000.0f;

Adafruit_SSD1306 display(OLED_LARGURA, OLED_ALTURA, &Wire, -1);
WebServer server(80);
Debounce botao(40, true);

Ema filtroLuz(EMA_ALPHA);
Ema filtroPot(0.1f);
RingBuffer<float, JANELA> janela;
Classificador classificador(HISTERESE_SAIDA);

// Estado calculado a cada amostra (lido pela API e pela OLED)
TrendSnapshot snap = {0, Tendencia::Estavel, 0, 0, 0, -1, BANDA_MIN_PMIN, 0, 0};
float serie[JANELA];
size_t nSerie = 0;

uint32_t ultimaTentativaWiFi = 0;
uint32_t ultimaAmostra       = 0;
uint32_t ultimoFrame         = 0;
uint8_t  tela                = 0;   // 0 = resumo, 1 = gráfico
bool     mdnsOk              = false;

// ---------------------------------------------------------------- rede
void garantirWiFi() {
  if (WiFi.status() == WL_CONNECTED) {
    if (!mdnsOk) mdnsOk = MDNS.begin("tendencia");   // http://tendencia.local
    return;
  }
  mdnsOk = false;
  if (ultimaTentativaWiFi != 0 && millis() - ultimaTentativaWiFi < WIFI_RETRY_MS) return;
  ultimaTentativaWiFi = millis();
  WiFi.disconnect();
  WiFi.begin(WIFI_SSID, WIFI_SENHA);
}

void rotaDashboard() { server.send(200, "text/html; charset=utf-8", DASHBOARD_HTML); }

void rotaTrend() {
  char buf[256];
  size_t n = formataJsonTrend(buf, sizeof buf, snap);
  server.sendHeader("Access-Control-Allow-Origin", "*");
  if (n == 0) { server.send(500, "application/json", "{\"erro\":\"json\"}"); return; }
  server.send(200, "application/json", buf);
}

void rotaSerie() {
  static char buf[1024];   // 120 pontos * "100.00," cabe com folga (testado)
  size_t n = formataJsonSerie(buf, sizeof buf, serie, nSerie, DT_S);
  server.sendHeader("Access-Control-Allow-Origin", "*");
  if (n == 0) { server.send(500, "application/json", "{\"erro\":\"json\"}"); return; }
  server.send(200, "application/json", buf);
}

// ---------------------------------------------------------------- amostragem
uint32_t lerMilivolts(uint8_t pino) {
  uint32_t soma = 0;
  for (int i = 0; i < OVERSAMPLE; i++) soma += analogReadMilliVolts(pino);
  return soma / OVERSAMPLE;
}

void amostrar() {
  float luz = filtroLuz.atualiza(luminosidadePercent(lerMilivolts(PIN_LDR)));
  float pot = filtroPot.atualiza((float)lerMilivolts(PIN_POT));
  janela.push(luz);

  nSerie = janela.copyTo(serie, JANELA);
  Extremos e = extremos(serie, nSerie);
  Reta r = regressaoLinear(serie, nSerie, DT_S);
  float banda = bandaDoPot((uint32_t)pot, BANDA_MIN_PMIN, BANDA_MAX_PMIN);
  float slopeMin = r.valida ? r.slopePorS * 60.0f : 0.0f;

  Tendencia t = Tendencia::Estavel;
  if (nSerie >= MIN_AMOSTRAS) t = classificador.atualiza(slopeMin, banda);

  float atual = r.valida ? r.ajustadoFim : luz;
  float eta = etaPorTendencia(t, atual, r.slopePorS, LIMIAR_ESCURO, LIMIAR_CLARO, ETA_MAX_S);

  snap.slopePorMin = slopeMin;
  snap.tendencia = t;
  snap.ultimo = luz;
  snap.minimo = e.minimo;
  snap.maximo = e.maximo;
  snap.etaS = eta;
  snap.banda = banda;
  snap.limiar = (t == Tendencia::Subindo) ? LIMIAR_CLARO : LIMIAR_ESCURO;
  snap.amostras = (uint32_t)nSerie;
}

// ---------------------------------------------------------------- OLED
void desenharSeta(int cx, int cy, Tendencia t) {
  if (t == Tendencia::Subindo) {
    display.fillTriangle(cx - 10, cy + 8, cx + 10, cy + 8, cx, cy - 10, WHITE);
  } else if (t == Tendencia::Descendo) {
    display.fillTriangle(cx - 10, cy - 8, cx + 10, cy - 8, cx, cy + 10, WHITE);
  } else {
    display.fillRect(cx - 10, cy - 2, 20, 5, WHITE);
  }
}

void escreverEta(char* out, size_t cap) {
  if (snap.etaS < 0) { snprintf(out, cap, "sem previsao"); return; }
  const char* alvo = snap.tendencia == Tendencia::Subindo ? "claro" : "escuro";
  if (snap.etaS < 60) snprintf(out, cap, "%s em %ds", alvo, (int)snap.etaS);
  else snprintf(out, cap, "%s em %.1fmin", alvo, snap.etaS / 60.0f);
}

void telaResumo() {
  display.setTextSize(3);
  display.setCursor(0, 0);
  display.printf("%3d%%", (int)(snap.ultimo + 0.5f));
  desenharSeta(112, 11, snap.tendencia);

  display.setTextSize(1);
  display.setCursor(0, 28);
  display.printf("%+.1f %%/min  %s", snap.slopePorMin, nomeTendencia(snap.tendencia));
  char eta[24];
  escreverEta(eta, sizeof eta);
  display.setCursor(0, 38);
  display.print(eta);
  display.setCursor(0, 48);
  display.printf("banda +-%.1f", snap.banda);
  display.setCursor(0, 56);
  if (WiFi.status() == WL_CONNECTED) display.print(WiFi.localIP());
  else display.print("conectando Wi-Fi...");
}

void telaGrafico() {
  // 120 amostras -> 120 px de largura; eixo Y 0..100 % em 52 px
  const int topo = 10, alt = 52;
  display.setTextSize(1);
  display.setCursor(0, 0);
  display.printf("%d%% %+.1f/min", (int)(snap.ultimo + 0.5f), snap.slopePorMin);
  if (snap.tendencia == Tendencia::Subindo) display.fillTriangle(114, 8, 124, 8, 119, 1, WHITE);
  else if (snap.tendencia == Tendencia::Descendo) display.fillTriangle(114, 1, 124, 1, 119, 8, WHITE);
  else display.fillRect(114, 4, 10, 2, WHITE);

  int yEsc = topo + alt - (int)(LIMIAR_ESCURO / 100.0f * alt);
  int yCla = topo + alt - (int)(LIMIAR_CLARO / 100.0f * alt);
  for (int x = 0; x < 128; x += 4) { display.drawPixel(x, yEsc, WHITE); display.drawPixel(x, yCla, WHITE); }
  int xAnt = -1, yAnt = 0;
  int base = 128 - (int)nSerie;
  for (size_t i = 0; i < nSerie; i++) {
    int x = base + (int)i;
    int y = topo + alt - 1 - (int)(serie[i] / 100.0f * (alt - 1));
    if (xAnt >= 0) display.drawLine(xAnt, yAnt, x, y, WHITE);
    xAnt = x; yAnt = y;
  }
}

void desenhar() {
  display.clearDisplay();
  display.setTextColor(WHITE);
  if (tela == 0) telaResumo(); else telaGrafico();
  display.display();
}

// ---------------------------------------------------------------- setup / loop
void setup() {
  Serial.begin(115200);
  pinMode(PIN_BOTAO, INPUT_PULLUP);
  analogReadResolution(12);
  analogSetPinAttenuation(PIN_LDR, ADC_11db);   // faixa ~0..3,1 V
  analogSetPinAttenuation(PIN_POT, ADC_11db);

  Wire.begin(PIN_SDA, PIN_SCL);
  Wire.setClock(400000);
  if (!display.begin(SSD1306_SWITCHCAPVCC, OLED_ENDERECO)) {
    Serial.println(F("OLED nao encontrada (confira fios e endereco)."));
    for (;;) delay(1000);
  }
  display.clearDisplay();
  display.display();

  WiFi.mode(WIFI_STA);
  server.on("/", HTTP_GET, rotaDashboard);
  server.on("/api/trend", HTTP_GET, rotaTrend);
  server.on("/api/series", HTTP_GET, rotaSerie);
  server.onNotFound([]() { server.send(404, "text/plain", "nao encontrado"); });
  server.begin();
}

void loop() {
  garantirWiFi();
  server.handleClient();

  botao.atualiza(digitalRead(PIN_BOTAO), millis());
  if (botao.pressionou()) tela = (tela + 1) % 2;

  uint32_t agora = millis();
  if (agora - ultimaAmostra >= AMOSTRA_MS) {
    ultimaAmostra += AMOSTRA_MS;
    if (agora - ultimaAmostra > 5 * AMOSTRA_MS) ultimaAmostra = agora;   // não acumula atraso
    amostrar();
  }

  if (agora - ultimoFrame >= FRAME_MS) {
    ultimoFrame = agora;
    desenhar();
  }
}
