#include "unity.h"
#include "debounce.h"

void setUp() {}
void tearDown() {}

static void test_estado_inicial_solto() {
  Debounce b(40, true);
  TEST_ASSERT_TRUE(b.estado());
  TEST_ASSERT_FALSE(b.pressionou());
}

static void test_ruido_curto_e_ignorado() {
  Debounce b(40, true);
  b.atualiza(false, 0);
  b.atualiza(true, 10);   // voltou antes de 40 ms
  b.atualiza(true, 60);
  TEST_ASSERT_TRUE(b.estado());
}

static void test_pressao_estavel_gera_borda_uma_vez() {
  Debounce b(40, true);
  TEST_ASSERT_FALSE(b.atualiza(false, 0));
  TEST_ASSERT_FALSE(b.atualiza(false, 20));
  TEST_ASSERT_TRUE(b.atualiza(false, 45));
  TEST_ASSERT_TRUE(b.pressionou());
  TEST_ASSERT_FALSE(b.atualiza(false, 100));
  TEST_ASSERT_FALSE(b.pressionou());
}

static void test_soltar_nao_conta_como_pressao() {
  Debounce b(40, true);
  b.atualiza(false, 0); b.atualiza(false, 50);
  b.atualiza(true, 60);
  TEST_ASSERT_TRUE(b.atualiza(true, 110));
  TEST_ASSERT_FALSE(b.pressionou());
  TEST_ASSERT_TRUE(b.estado());
}

static void test_overflow_de_millis() {
  Debounce b(40, true);
  b.atualiza(false, 0xFFFFFFF0u);
  TEST_ASSERT_TRUE(b.atualiza(false, 0x00000030u));  // 0x40 ms depois, passando pelo zero
  TEST_ASSERT_TRUE(b.pressionou());
}

int main() {
  UNITY_BEGIN();
  RUN_TEST(test_estado_inicial_solto);
  RUN_TEST(test_ruido_curto_e_ignorado);
  RUN_TEST(test_pressao_estavel_gera_borda_uma_vez);
  RUN_TEST(test_soltar_nao_conta_como_pressao);
  RUN_TEST(test_overflow_de_millis);
  return UNITY_END();
}
