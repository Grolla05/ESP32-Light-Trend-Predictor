#pragma once
// Lógica de tendência da luminosidade em C++ puro (sem Arduino.h): testável no host.
//   leitura (mV) -> % de luz -> filtro EMA -> buffer circular -> regressão linear
//   -> classificação com banda morta + histerese -> previsão de quando cruza um limiar.
// Unidades: luminosidade em % (0..100), tempo em segundos, slope em %/min.
#include <stddef.h>
#include <stdint.h>

// ---------- conversões de ADC ----------
// LDR no lado de cima do divisor (3V3 - LDR - GPIO34 - 10k - GND):
// mais luz -> menor resistência do LDR -> mais tensão no pino.
float luminosidadePercent(uint32_t milivolts, uint32_t fundoEscalaMv = 3300);

// Potenciômetro (0..fundoEscala mV) -> largura da banda morta em %/min,
// interpolada linearmente entre bandaMin e bandaMax.
float bandaDoPot(uint32_t milivolts, float bandaMin, float bandaMax,
                 uint32_t fundoEscalaMv = 3300);

// ---------- filtro EMA ----------
// y[n] = y[n-1] + alpha * (x - y[n-1]). A primeira amostra inicializa o filtro.
class Ema {
 public:
  explicit Ema(float alpha);
  float atualiza(float x);
  float valor() const { return valor_; }
  bool iniciado() const { return iniciado_; }
  void reinicia() { iniciado_ = false; valor_ = 0.0f; }

 private:
  float alpha_;
  float valor_ = 0.0f;
  bool iniciado_ = false;
};

// ---------- regressão linear (mínimos quadrados) ----------
struct Reta {
  bool valida;        // false se n < 2
  float slopePorS;    // unidades por segundo
  float intercepto;   // valor ajustado em t = 0 (amostra mais antiga)
  float ajustadoFim;  // valor ajustado na amostra mais recente
};
// y[0..n-1] em ordem cronológica, espaçadas de dtS segundos.
// Usa x centrado na média: numericamente estável em float.
Reta regressaoLinear(const float* y, size_t n, float dtS);

// ---------- min / max ----------
struct Extremos {
  float minimo;
  float maximo;
};
Extremos extremos(const float* y, size_t n);   // n == 0 -> {0, 0}

// ---------- classificação ----------
enum class Tendencia : int8_t { Descendo = -1, Estavel = 0, Subindo = 1 };
const char* nomeTendencia(Tendencia t);   // "descendo" / "estavel" / "subindo"

// Banda morta com histerese:
//   entra em Subindo se slope >  banda; sai de Subindo se slope <  banda * fatorSaida
//   entra em Descendo se slope < -banda; sai de Descendo se slope > -banda * fatorSaida
// fatorSaida em [0, 1): quanto menor, mais "teimosa" é a tendência atual.
class Classificador {
 public:
  explicit Classificador(float fatorSaida = 0.5f);
  Tendencia atualiza(float slopePorMin, float banda);
  Tendencia estado() const { return estado_; }
  void reinicia() { estado_ = Tendencia::Estavel; }

 private:
  float fatorSaida_;
  Tendencia estado_ = Tendencia::Estavel;
};

// ---------- previsão ----------
// Segundos até `atual` atingir `limiar` andando a `slopePorS`.
// Retorna -1 se nunca atinge (slope ~0, indo para o lado errado, já passou)
// ou se passaria de maxS.
float etaSegundos(float atual, float slopePorS, float limiar, float maxS = 86400.0f);

// Escolhe o limiar coerente com a tendência: Descendo -> limiarBaixo, Subindo -> limiarAlto,
// Estavel -> sem previsão (-1).
float etaPorTendencia(Tendencia t, float atual, float slopePorS,
                      float limiarBaixo, float limiarAlto, float maxS = 86400.0f);

// ---------- JSON da API ----------
struct TrendSnapshot {
  float slopePorMin;
  Tendencia tendencia;
  float ultimo;
  float minimo;
  float maximo;
  float etaS;       // < 0 -> null
  float banda;      // %/min
  float limiar;     // limiar usado na previsão (ignorado se etaS < 0)
  uint32_t amostras;
};
// {"slope":..,"trend":"..","last":..,"min":..,"max":..,"eta_s":..|null,
//  "band":..,"threshold":..|null,"n":..}
// Retorna o tamanho escrito (sem '\0') ou 0 se não coube em `cap`.
size_t formataJsonTrend(char* buf, size_t cap, const TrendSnapshot& s);

// {"dt":0.1,"y":[v0,v1,...]} — série para o gráfico do dashboard.
size_t formataJsonSerie(char* buf, size_t cap, const float* y, size_t n, float dtS);
