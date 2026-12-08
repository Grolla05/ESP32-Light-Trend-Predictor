#include "unity.h"
#include "ring_buffer.h"

void setUp() {}
void tearDown() {}

static void test_comeca_vazio() {
  RingBuffer<float, 4> b;
  TEST_ASSERT_TRUE(b.empty());
  TEST_ASSERT_FALSE(b.full());
  TEST_ASSERT_EQUAL_UINT32(0, b.size());
  TEST_ASSERT_EQUAL_UINT32(4, b.capacity());
  TEST_ASSERT_EQUAL_FLOAT(0.0f, b.newest());   // vazio devolve T{}
  TEST_ASSERT_EQUAL_FLOAT(0.0f, b.at(0));
}

static void test_enche_ate_capacidade() {
  RingBuffer<int, 3> b;
  b.push(10); b.push(20);
  TEST_ASSERT_FALSE(b.full());
  TEST_ASSERT_EQUAL_UINT32(2, b.size());
  b.push(30);
  TEST_ASSERT_TRUE(b.full());
  TEST_ASSERT_EQUAL_INT(10, b.oldest());
  TEST_ASSERT_EQUAL_INT(30, b.newest());
}

static void test_wrap_sobrescreve_mais_antiga() {
  RingBuffer<int, 3> b;
  for (int v = 1; v <= 5; v++) b.push(v);   // sobra 3,4,5
  TEST_ASSERT_EQUAL_UINT32(3, b.size());
  TEST_ASSERT_EQUAL_INT(3, b.at(0));
  TEST_ASSERT_EQUAL_INT(4, b.at(1));
  TEST_ASSERT_EQUAL_INT(5, b.at(2));
}

static void test_muitas_voltas_sem_overflow_de_indice() {
  RingBuffer<int, 120> b;
  for (int v = 0; v < 120 * 1000 + 7; v++) b.push(v);
  TEST_ASSERT_TRUE(b.full());
  TEST_ASSERT_EQUAL_INT(120 * 1000 + 7 - 120, b.oldest());
  TEST_ASSERT_EQUAL_INT(120 * 1000 + 6, b.newest());
  for (size_t i = 1; i < b.size(); i++) TEST_ASSERT_EQUAL_INT(b.at(i - 1) + 1, b.at(i));
}

static void test_indice_fora_do_intervalo() {
  RingBuffer<int, 4> b;
  b.push(7);
  TEST_ASSERT_EQUAL_INT(7, b.at(0));
  TEST_ASSERT_EQUAL_INT(0, b.at(1));
  TEST_ASSERT_EQUAL_INT(0, b.at(1000));
}

static void test_copy_to_ordem_cronologica() {
  RingBuffer<int, 4> b;
  for (int v = 1; v <= 6; v++) b.push(v);   // 3,4,5,6
  int out[4] = {0};
  TEST_ASSERT_EQUAL_UINT32(4, b.copyTo(out, 4));
  int esperado[4] = {3, 4, 5, 6};
  TEST_ASSERT_EQUAL_INT_ARRAY(esperado, out, 4);
}

static void test_copy_to_destino_menor_fica_com_recentes() {
  RingBuffer<int, 5> b;
  for (int v = 1; v <= 5; v++) b.push(v);
  int out[2] = {0};
  TEST_ASSERT_EQUAL_UINT32(2, b.copyTo(out, 2));
  TEST_ASSERT_EQUAL_INT(4, out[0]);
  TEST_ASSERT_EQUAL_INT(5, out[1]);
}

static void test_clear() {
  RingBuffer<int, 3> b;
  b.push(1); b.push(2); b.push(3); b.push(4);
  b.clear();
  TEST_ASSERT_TRUE(b.empty());
  b.push(9);
  TEST_ASSERT_EQUAL_INT(9, b.oldest());
  TEST_ASSERT_EQUAL_INT(9, b.newest());
}

int main() {
  UNITY_BEGIN();
  RUN_TEST(test_comeca_vazio);
  RUN_TEST(test_enche_ate_capacidade);
  RUN_TEST(test_wrap_sobrescreve_mais_antiga);
  RUN_TEST(test_muitas_voltas_sem_overflow_de_indice);
  RUN_TEST(test_indice_fora_do_intervalo);
  RUN_TEST(test_copy_to_ordem_cronologica);
  RUN_TEST(test_copy_to_destino_menor_fica_com_recentes);
  RUN_TEST(test_clear);
  return UNITY_END();
}
