#include "trend.h"

#include <math.h>
#include <stdio.h>

static float limita(float v, float lo, float hi) { return v < lo ? lo : (v > hi ? hi : v); }

float luminosidadePercent(uint32_t milivolts, uint32_t fundoEscalaMv) {
  if (fundoEscalaMv == 0) return 0.0f;
  return limita(100.0f * (float)milivolts / (float)fundoEscalaMv, 0.0f, 100.0f);
}

float bandaDoPot(uint32_t milivolts, float bandaMin, float bandaMax, uint32_t fundoEscalaMv) {
  if (fundoEscalaMv == 0) return bandaMin;
  float f = limita((float)milivolts / (float)fundoEscalaMv, 0.0f, 1.0f);
  return bandaMin + f * (bandaMax - bandaMin);
}

// ---------- EMA ----------
Ema::Ema(float alpha) : alpha_(limita(alpha, 0.0f, 1.0f)) {}

float Ema::atualiza(float x) {
  if (!iniciado_) {
    valor_ = x;
    iniciado_ = true;
  } else {
    valor_ += alpha_ * (x - valor_);
  }
  return valor_;
}

// ---------- regressão ----------
Reta regressaoLinear(const float* y, size_t n, float dtS) {
  Reta r = {false, 0.0f, 0.0f, 0.0f};
  if (y == nullptr || n < 2 || dtS <= 0.0f) {
    if (y != nullptr && n == 1) { r.intercepto = y[0]; r.ajustadoFim = y[0]; }
    return r;
  }
  // x_i = i * dt; média de x = (n-1)/2 * dt. Acumula em double (barato no ESP32 p/ 120 pts).
  double xm = (double)(n - 1) * 0.5 * dtS;
  double ym = 0.0;
  for (size_t i = 0; i < n; i++) ym += y[i];
  ym /= (double)n;
  double sxy = 0.0, sxx = 0.0;
  for (size_t i = 0; i < n; i++) {
    double dx = (double)i * dtS - xm;
    sxy += dx * ((double)y[i] - ym);
    sxx += dx * dx;
  }
  double b = sxy / sxx;   // sxx > 0 porque n >= 2 e dt > 0
  double a = ym - b * xm;
  r.valida = true;
  r.slopePorS = (float)b;
  r.intercepto = (float)a;
  r.ajustadoFim = (float)(a + b * (double)(n - 1) * dtS);
  return r;
}

Extremos extremos(const float* y, size_t n) {
  Extremos e = {0.0f, 0.0f};
  if (y == nullptr || n == 0) return e;
  e.minimo = e.maximo = y[0];
  for (size_t i = 1; i < n; i++) {
    if (y[i] < e.minimo) e.minimo = y[i];
    if (y[i] > e.maximo) e.maximo = y[i];
  }
  return e;
}

// ---------- classificação ----------
const char* nomeTendencia(Tendencia t) {
  switch (t) {
    case Tendencia::Subindo: return "subindo";
    case Tendencia::Descendo: return "descendo";
    default: return "estavel";
  }
}

Classificador::Classificador(float fatorSaida) : fatorSaida_(limita(fatorSaida, 0.0f, 0.99f)) {}

Tendencia Classificador::atualiza(float slopePorMin, float banda) {
  if (banda < 0.0f) banda = -banda;
  float saida = banda * fatorSaida_;
  // Reversão direta: um slope forte para o outro lado vence qualquer estado.
  if (slopePorMin > banda) {
    estado_ = Tendencia::Subindo;
  } else if (slopePorMin < -banda) {
    estado_ = Tendencia::Descendo;
  } else if (estado_ == Tendencia::Subindo && slopePorMin < saida) {
    estado_ = Tendencia::Estavel;
  } else if (estado_ == Tendencia::Descendo && slopePorMin > -saida) {
    estado_ = Tendencia::Estavel;
  }
  return estado_;
}

// ---------- previsão ----------
float etaSegundos(float atual, float slopePorS, float limiar, float maxS) {
  const float EPS = 1e-6f;
  if (fabsf(slopePorS) < EPS) return -1.0f;
  float t = (limiar - atual) / slopePorS;
  if (t < 0.0f || t > maxS) return -1.0f;   // lado errado/já passou, ou longe demais
  return t;
}

float etaPorTendencia(Tendencia t, float atual, float slopePorS,
                      float limiarBaixo, float limiarAlto, float maxS) {
  switch (t) {
    case Tendencia::Descendo: return etaSegundos(atual, slopePorS, limiarBaixo, maxS);
    case Tendencia::Subindo: return etaSegundos(atual, slopePorS, limiarAlto, maxS);
    default: return -1.0f;
  }
}

// ---------- JSON ----------
// Escreve número com 2 casas, ou null se não for finito.
static int numero(char* buf, size_t cap, float v) {
  if (!isfinite(v)) return snprintf(buf, cap, "null");
  return snprintf(buf, cap, "%.2f", (double)v);
}

namespace {
struct Escritor {
  char* buf;
  size_t cap;
  size_t pos = 0;
  bool ok = true;
  void avanca(int n) {
    if (n < 0 || (size_t)n >= cap - pos) { ok = false; return; }
    pos += (size_t)n;
  }
  void txt(const char* s) { if (ok) avanca(snprintf(buf + pos, cap - pos, "%s", s)); }
  void num(float v) { if (ok) avanca(numero(buf + pos, cap - pos, v)); }
  void u32(uint32_t v) { if (ok) avanca(snprintf(buf + pos, cap - pos, "%lu", (unsigned long)v)); }
  size_t fim() {
    if (!ok) { if (cap) buf[0] = '\0'; return 0; }
    return pos;
  }
};
}  // namespace

size_t formataJsonTrend(char* buf, size_t cap, const TrendSnapshot& s) {
  if (buf == nullptr || cap == 0) return 0;
  Escritor w{buf, cap};
  bool temEta = s.etaS >= 0.0f && isfinite(s.etaS);
  w.txt("{\"slope\":"); w.num(s.slopePorMin);
  w.txt(",\"trend\":\""); w.txt(nomeTendencia(s.tendencia)); w.txt("\"");
  w.txt(",\"last\":"); w.num(s.ultimo);
  w.txt(",\"min\":"); w.num(s.minimo);
  w.txt(",\"max\":"); w.num(s.maximo);
  w.txt(",\"eta_s\":"); if (temEta) w.num(s.etaS); else w.txt("null");
  w.txt(",\"band\":"); w.num(s.banda);
  w.txt(",\"threshold\":"); if (temEta) w.num(s.limiar); else w.txt("null");
  w.txt(",\"n\":"); w.u32(s.amostras);
  w.txt("}");
  return w.fim();
}

size_t formataJsonSerie(char* buf, size_t cap, const float* y, size_t n, float dtS) {
  if (buf == nullptr || cap == 0) return 0;
  Escritor w{buf, cap};
  w.txt("{\"dt\":"); w.num(dtS);
  w.txt(",\"y\":[");
  for (size_t i = 0; i < n && y != nullptr; i++) {
    if (i) w.txt(",");
    w.num(y[i]);
  }
  w.txt("]}");
  return w.fim();
}
