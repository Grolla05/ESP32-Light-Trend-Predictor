#include "debounce.h"

Debounce::Debounce(uint32_t janelaMs, bool nivelInicial)
    : janela_(janelaMs), estavel_(nivelInicial), ultimaLeitura_(nivelInicial), mudouEm_(0) {}

bool Debounce::atualiza(bool leitura, uint32_t agora) {
  pressionou_ = false;
  if (leitura != ultimaLeitura_) {
    ultimaLeitura_ = leitura;
    mudouEm_ = agora;
    return false;
  }
  if (leitura != estavel_ && (uint32_t)(agora - mudouEm_) >= janela_) {
    estavel_ = leitura;
    pressionou_ = !leitura;
    return true;
  }
  return false;
}
