#include <math.h>
#include <string.h>

#include "unity.h"
#include "ring_buffer.h"
#include "trend.h"

void setUp() {}
void tearDown() {}

static const float DT = 0.1f;   // 10 Hz
static const size_t N = 120;

// Ruído determinístico (LCG) em [-amp, +amp].
static uint32_t semente = 12345;
static float ruido(float amp) {
  semente = semente * 1664525u + 1013904223u;
  return amp * (2.0f * (float)(semente >> 8) / 16777215.0f - 1.0f);
}

// ---------- conversões ----------
static void test_luminosidade_percent() {
  TEST_ASSERT_EQUAL_FLOAT(0.0f, luminosidadePercent(0));
  TEST_ASSERT_EQUAL_FLOAT(50.0f, luminosidadePercent(1650));
  TEST_ASSERT_EQUAL_FLOAT(100.0f, luminosidadePercent(3300));
  TEST_ASSERT_EQUAL_FLOAT(100.0f, luminosidadePercent(4000));   // satura
  TEST_ASSERT_EQUAL_FLOAT(0.0f, luminosidadePercent(100, 0));    // fundo de escala inválido
}

static void test_banda_do_pot() {
  TEST_ASSERT_EQUAL_FLOAT(0.5f, bandaDoPot(0, 0.5f, 10.0f));
  TEST_ASSERT_EQUAL_FLOAT(10.0f, bandaDoPot(3300, 0.5f, 10.0f));
  TEST_ASSERT_FLOAT_WITHIN(1e-4f, 5.25f, bandaDoPot(1650, 0.5f, 10.0f));
  TEST_ASSERT_EQUAL_FLOAT(10.0f, bandaDoPot(9999, 0.5f, 10.0f));
}

// ---------- EMA ----------
static void test_ema_primeira_amostra_inicializa() {
  Ema f(0.2f);
  TEST_ASSERT_FALSE(f.iniciado());
  TEST_ASSERT_EQUAL_FLOAT(42.0f, f.atualiza(42.0f));
  TEST_ASSERT_TRUE(f.iniciado());
}

static void test_ema_passo() {
  Ema f(0.25f);
  f.atualiza(0.0f);
  TEST_ASSERT_EQUAL_FLOAT(25.0f, f.atualiza(100.0f));
  TEST_ASSERT_EQUAL_FLOAT(43.75f, f.atualiza(100.0f));
}

static void test_ema_converge_para_degrau() {
  Ema f(0.2f);
  f.atualiza(0.0f);
  for (int i = 0; i < 100; i++) f.atualiza(80.0f);
  TEST_ASSERT_FLOAT_WITHIN(0.01f, 80.0f, f.valor());
}

static void test_ema_reduz_ruido() {
  Ema f(0.1f);
  float maxDesvio = 0.0f;
  for (int i = 0; i < 500; i++) {
    float y = f.atualiza(50.0f + ruido(10.0f));
    if (i > 50 && fabsf(y - 50.0f) > maxDesvio) maxDesvio = fabsf(y - 50.0f);
  }
  TEST_ASSERT_TRUE(maxDesvio < 4.0f);   // entrada varia ±10
}

static void test_ema_reinicia() {
  Ema f(0.5f);
  f.atualiza(10.0f); f.reinicia();
  TEST_ASSERT_EQUAL_FLOAT(90.0f, f.atualiza(90.0f));
}

// ---------- regressão ----------
static void test_regressao_rampa_exata() {
  float y[N];
  for (size_t i = 0; i < N; i++) y[i] = 20.0f + 0.5f * (float)i * DT;   // 0,5 %/s
  Reta r = regressaoLinear(y, N, DT);
  TEST_ASSERT_TRUE(r.valida);
  TEST_ASSERT_FLOAT_WITHIN(1e-4f, 0.5f, r.slopePorS);
  TEST_ASSERT_FLOAT_WITHIN(1e-3f, 20.0f, r.intercepto);
  TEST_ASSERT_FLOAT_WITHIN(1e-3f, y[N - 1], r.ajustadoFim);
}

static void test_regressao_rampa_descendo() {
  float y[N];
  for (size_t i = 0; i < N; i++) y[i] = 90.0f - 2.0f * (float)i * DT;
  Reta r = regressaoLinear(y, N, DT);
  TEST_ASSERT_FLOAT_WITHIN(1e-4f, -2.0f, r.slopePorS);
}

static void test_regressao_constante() {
  float y[N];
  for (size_t i = 0; i < N; i++) y[i] = 63.0f;
  Reta r = regressaoLinear(y, N, DT);
  TEST_ASSERT_TRUE(r.valida);
  TEST_ASSERT_FLOAT_WITHIN(1e-6f, 0.0f, r.slopePorS);
  TEST_ASSERT_FLOAT_WITHIN(1e-4f, 63.0f, r.ajustadoFim);
}

static void test_regressao_rampa_com_ruido() {
  float y[N];
  semente = 777;
  for (size_t i = 0; i < N; i++) y[i] = 40.0f + 0.2f * (float)i * DT + ruido(3.0f);
  Reta r = regressaoLinear(y, N, DT);
  TEST_ASSERT_FLOAT_WITHIN(0.15f, 0.2f, r.slopePorS);
}

static void test_regressao_ruido_puro_slope_pequeno() {
  float y[N];
  semente = 4242;
  for (size_t i = 0; i < N; i++) y[i] = 50.0f + ruido(5.0f);
  Reta r = regressaoLinear(y, N, DT);
  TEST_ASSERT_TRUE(fabsf(r.slopePorS * 60.0f) < 30.0f);   // nada perto de uma rampa real
  TEST_ASSERT_FLOAT_WITHIN(0.5f, 0.0f, r.slopePorS);
}

static void test_regressao_poucos_pontos() {
  float y[2] = {1.0f, 3.0f};
  TEST_ASSERT_FALSE(regressaoLinear(y, 1, DT).valida);
  TEST_ASSERT_FALSE(regressaoLinear(y, 0, DT).valida);
  TEST_ASSERT_FALSE(regressaoLinear(nullptr, 5, DT).valida);
  TEST_ASSERT_FALSE(regressaoLinear(y, 2, 0.0f).valida);
  Reta r = regressaoLinear(y, 2, 1.0f);
  TEST_ASSERT_TRUE(r.valida);
  TEST_ASSERT_FLOAT_WITHIN(1e-6f, 2.0f, r.slopePorS);
}

static void test_regressao_sobre_buffer_circular_com_wrap() {
  RingBuffer<float, N> b;
  for (int i = 0; i < 500; i++) b.push(10.0f + 0.1f * (float)i * DT);
  float y[N];
  size_t n = b.copyTo(y, N);
  Reta r = regressaoLinear(y, n, DT);
  TEST_ASSERT_FLOAT_WITHIN(1e-3f, 0.1f, r.slopePorS);
  TEST_ASSERT_FLOAT_WITHIN(1e-2f, 10.0f + 0.1f * 499.0f * DT, r.ajustadoFim);
}

static void test_extremos() {
  float y[5] = {3.0f, -1.0f, 8.5f, 2.0f, 8.0f};
  Extremos e = extremos(y, 5);
  TEST_ASSERT_EQUAL_FLOAT(-1.0f, e.minimo);
  TEST_ASSERT_EQUAL_FLOAT(8.5f, e.maximo);
  Extremos v = extremos(y, 0);
  TEST_ASSERT_EQUAL_FLOAT(0.0f, v.minimo);
  TEST_ASSERT_EQUAL_FLOAT(0.0f, v.maximo);
}

// ---------- classificador ----------
static void test_classificador_dentro_da_banda_fica_estavel() {
  Classificador c(0.5f);
  TEST_ASSERT_EQUAL_INT((int)Tendencia::Estavel, (int)c.atualiza(1.9f, 2.0f));
  TEST_ASSERT_EQUAL_INT((int)Tendencia::Estavel, (int)c.atualiza(-1.9f, 2.0f));
}

static void test_classificador_entra_subindo_e_histerese() {
  Classificador c(0.5f);
  TEST_ASSERT_EQUAL_INT((int)Tendencia::Subindo, (int)c.atualiza(2.5f, 2.0f));
  // caiu para dentro da banda, mas acima de banda*0.5 = 1.0: continua subindo
  TEST_ASSERT_EQUAL_INT((int)Tendencia::Subindo, (int)c.atualiza(1.5f, 2.0f));
  TEST_ASSERT_EQUAL_INT((int)Tendencia::Subindo, (int)c.atualiza(1.01f, 2.0f));
  TEST_ASSERT_EQUAL_INT((int)Tendencia::Estavel, (int)c.atualiza(0.9f, 2.0f));
  // para voltar a subir precisa passar a banda inteira de novo
  TEST_ASSERT_EQUAL_INT((int)Tendencia::Estavel, (int)c.atualiza(1.5f, 2.0f));
}

static void test_classificador_descendo_e_histerese() {
  Classificador c(0.5f);
  TEST_ASSERT_EQUAL_INT((int)Tendencia::Descendo, (int)c.atualiza(-3.0f, 2.0f));
  TEST_ASSERT_EQUAL_INT((int)Tendencia::Descendo, (int)c.atualiza(-1.2f, 2.0f));
  TEST_ASSERT_EQUAL_INT((int)Tendencia::Estavel, (int)c.atualiza(-0.5f, 2.0f));
}

static void test_classificador_reversao_direta() {
  Classificador c(0.5f);
  c.atualiza(5.0f, 2.0f);
  TEST_ASSERT_EQUAL_INT((int)Tendencia::Descendo, (int)c.atualiza(-5.0f, 2.0f));
}

static void test_classificador_nao_oscila_com_ruido_na_borda() {
  // slope oscilando em torno da banda (2 ± 0,6): sem histerese trocaria a cada amostra
  Classificador c(0.5f);
  int trocas = 0;
  Tendencia ant = c.estado();
  semente = 99;
  for (int i = 0; i < 200; i++) {
    Tendencia t = c.atualiza(2.0f + ruido(0.6f), 2.0f);
    if (t != ant) trocas++;
    ant = t;
  }
  TEST_ASSERT_TRUE(trocas <= 1);
}

static void test_classificador_banda_negativa_usa_modulo() {
  Classificador c(0.5f);
  TEST_ASSERT_EQUAL_INT((int)Tendencia::Subindo, (int)c.atualiza(3.0f, -2.0f));
}

static void test_nome_tendencia() {
  TEST_ASSERT_EQUAL_STRING("subindo", nomeTendencia(Tendencia::Subindo));
  TEST_ASSERT_EQUAL_STRING("estavel", nomeTendencia(Tendencia::Estavel));
  TEST_ASSERT_EQUAL_STRING("descendo", nomeTendencia(Tendencia::Descendo));
}

// ---------- ETA ----------
static void test_eta_descendo_ate_limiar() {
  // 50 % caindo 0,1 %/s -> 20 % em 300 s
  TEST_ASSERT_FLOAT_WITHIN(1e-3f, 300.0f, etaSegundos(50.0f, -0.1f, 20.0f));
}

static void test_eta_subindo_ate_limiar() {
  TEST_ASSERT_FLOAT_WITHIN(1e-3f, 60.0f, etaSegundos(70.0f, 1.0f / 6.0f, 80.0f));
}

static void test_eta_lado_errado_ou_parado() {
  TEST_ASSERT_EQUAL_FLOAT(-1.0f, etaSegundos(50.0f, 0.1f, 20.0f));   // subindo, limiar abaixo
  TEST_ASSERT_EQUAL_FLOAT(-1.0f, etaSegundos(50.0f, 0.0f, 20.0f));   // parado
  TEST_ASSERT_EQUAL_FLOAT(-1.0f, etaSegundos(10.0f, -0.1f, 20.0f));  // já passou
}

static void test_eta_longe_demais() {
  TEST_ASSERT_EQUAL_FLOAT(-1.0f, etaSegundos(50.0f, -0.0001f, 20.0f, 3600.0f));
}

static void test_eta_no_limiar_eh_zero() {
  TEST_ASSERT_EQUAL_FLOAT(0.0f, etaSegundos(20.0f, -0.1f, 20.0f));
}

static void test_eta_por_tendencia() {
  TEST_ASSERT_FLOAT_WITHIN(1e-3f, 300.0f,
                           etaPorTendencia(Tendencia::Descendo, 50.0f, -0.1f, 20.0f, 80.0f));
  TEST_ASSERT_FLOAT_WITHIN(1e-3f, 300.0f,
                           etaPorTendencia(Tendencia::Subindo, 50.0f, 0.1f, 20.0f, 80.0f));
  TEST_ASSERT_EQUAL_FLOAT(-1.0f, etaPorTendencia(Tendencia::Estavel, 50.0f, 0.1f, 20.0f, 80.0f));
}

// ---------- pipeline completo (série sintética) ----------
static void test_pipeline_cortina_fechando() {
  Ema f(0.2f);
  Classificador c(0.5f);
  RingBuffer<float, N> b;
  semente = 2024;
  Tendencia t = Tendencia::Estavel;
  Reta r = {false, 0, 0, 0};
  // 30 s de luz caindo 0,5 %/s (30 %/min) com ruído de ±2 %
  for (int i = 0; i < 300; i++) {
    float bruto = 80.0f - 0.5f * (float)i * DT + ruido(2.0f);
    b.push(f.atualiza(bruto));
    if (b.full()) {
      float y[N];
      b.copyTo(y, N);
      r = regressaoLinear(y, N, DT);
      t = c.atualiza(r.slopePorS * 60.0f, 5.0f);
    }
  }
  TEST_ASSERT_EQUAL_INT((int)Tendencia::Descendo, (int)t);
  TEST_ASSERT_FLOAT_WITHIN(5.0f, -30.0f, r.slopePorS * 60.0f);
  float eta = etaPorTendencia(t, r.ajustadoFim, r.slopePorS, 20.0f, 80.0f);
  // ~65 % agora, caindo 0,5 %/s -> ~90 s até 20 %
  TEST_ASSERT_TRUE(eta > 60.0f && eta < 130.0f);
}

// ---------- JSON ----------
static void test_json_trend_completo() {
  TrendSnapshot s = {-12.345f, Tendencia::Descendo, 55.5f, 40.0f, 70.25f, 123.4f, 3.0f, 20.0f, 120};
  char buf[256];
  size_t n = formataJsonTrend(buf, sizeof buf, s);
  TEST_ASSERT_EQUAL_STRING(
      "{\"slope\":-12.35,\"trend\":\"descendo\",\"last\":55.50,\"min\":40.00,\"max\":70.25,"
      "\"eta_s\":123.40,\"band\":3.00,\"threshold\":20.00,\"n\":120}",
      buf);
  TEST_ASSERT_EQUAL_UINT32(strlen(buf), n);
}

static void test_json_trend_sem_eta_vira_null() {
  TrendSnapshot s = {0.0f, Tendencia::Estavel, 50.0f, 49.0f, 51.0f, -1.0f, 2.0f, 80.0f, 7};
  char buf[256];
  formataJsonTrend(buf, sizeof buf, s);
  TEST_ASSERT_NOT_NULL(strstr(buf, "\"eta_s\":null"));
  TEST_ASSERT_NOT_NULL(strstr(buf, "\"threshold\":null"));
  TEST_ASSERT_NOT_NULL(strstr(buf, "\"trend\":\"estavel\""));
}

static void test_json_nan_vira_null() {
  TrendSnapshot s = {NAN, Tendencia::Subindo, INFINITY, 0, 0, NAN, 1, 80, 0};
  char buf[256];
  formataJsonTrend(buf, sizeof buf, s);
  TEST_ASSERT_NOT_NULL(strstr(buf, "\"slope\":null"));
  TEST_ASSERT_NOT_NULL(strstr(buf, "\"last\":null"));
  TEST_ASSERT_NOT_NULL(strstr(buf, "\"eta_s\":null"));
}

static void test_json_buffer_pequeno_retorna_zero() {
  TrendSnapshot s = {1, Tendencia::Subindo, 1, 1, 1, 1, 1, 1, 1};
  char buf[20];
  TEST_ASSERT_EQUAL_UINT32(0, formataJsonTrend(buf, sizeof buf, s));
  TEST_ASSERT_EQUAL_STRING("", buf);
  TEST_ASSERT_EQUAL_UINT32(0, formataJsonTrend(nullptr, 100, s));
}

static void test_json_serie() {
  float y[3] = {1.0f, 2.5f, 3.25f};
  char buf[64];
  formataJsonSerie(buf, sizeof buf, y, 3, 0.1f);
  TEST_ASSERT_EQUAL_STRING("{\"dt\":0.10,\"y\":[1.00,2.50,3.25]}", buf);
  formataJsonSerie(buf, sizeof buf, y, 0, 0.1f);
  TEST_ASSERT_EQUAL_STRING("{\"dt\":0.10,\"y\":[]}", buf);
}

static void test_json_serie_120_pontos_cabe_em_1k() {
  float y[N];
  for (size_t i = 0; i < N; i++) y[i] = 100.0f;   // pior caso: "100.00" em todos
  char buf[1024];
  TEST_ASSERT_TRUE(formataJsonSerie(buf, sizeof buf, y, N, DT) > 0);
}

int main() {
  UNITY_BEGIN();
  RUN_TEST(test_luminosidade_percent);
  RUN_TEST(test_banda_do_pot);
  RUN_TEST(test_ema_primeira_amostra_inicializa);
  RUN_TEST(test_ema_passo);
  RUN_TEST(test_ema_converge_para_degrau);
  RUN_TEST(test_ema_reduz_ruido);
  RUN_TEST(test_ema_reinicia);
  RUN_TEST(test_regressao_rampa_exata);
  RUN_TEST(test_regressao_rampa_descendo);
  RUN_TEST(test_regressao_constante);
  RUN_TEST(test_regressao_rampa_com_ruido);
  RUN_TEST(test_regressao_ruido_puro_slope_pequeno);
  RUN_TEST(test_regressao_poucos_pontos);
  RUN_TEST(test_regressao_sobre_buffer_circular_com_wrap);
  RUN_TEST(test_extremos);
  RUN_TEST(test_classificador_dentro_da_banda_fica_estavel);
  RUN_TEST(test_classificador_entra_subindo_e_histerese);
  RUN_TEST(test_classificador_descendo_e_histerese);
  RUN_TEST(test_classificador_reversao_direta);
  RUN_TEST(test_classificador_nao_oscila_com_ruido_na_borda);
  RUN_TEST(test_classificador_banda_negativa_usa_modulo);
  RUN_TEST(test_nome_tendencia);
  RUN_TEST(test_eta_descendo_ate_limiar);
  RUN_TEST(test_eta_subindo_ate_limiar);
  RUN_TEST(test_eta_lado_errado_ou_parado);
  RUN_TEST(test_eta_longe_demais);
  RUN_TEST(test_eta_no_limiar_eh_zero);
  RUN_TEST(test_eta_por_tendencia);
  RUN_TEST(test_pipeline_cortina_fechando);
  RUN_TEST(test_json_trend_completo);
  RUN_TEST(test_json_trend_sem_eta_vira_null);
  RUN_TEST(test_json_nan_vira_null);
  RUN_TEST(test_json_buffer_pequeno_retorna_zero);
  RUN_TEST(test_json_serie);
  RUN_TEST(test_json_serie_120_pontos_cabe_em_1k);
  return UNITY_END();
}
