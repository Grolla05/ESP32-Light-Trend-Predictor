#pragma once
// Debounce de botão em C++ puro (sem Arduino.h): testável no host.
// O tempo entra como parâmetro (millis() no firmware, valor fixo nos testes).
#include <stdint.h>

class Debounce {
 public:
  explicit Debounce(uint32_t janelaMs = 40, bool nivelInicial = true);

  // Entrega a leitura crua do pino. Retorna true quando o estado estável muda.
  bool atualiza(bool leitura, uint32_t agora);

  bool estado() const { return estavel_; }
  // true só no ciclo em que o estado estável passou para LOW (INPUT_PULLUP: apertou).
  bool pressionou() const { return pressionou_; }

 private:
  uint32_t janela_;
  bool     estavel_;
  bool     ultimaLeitura_;
  uint32_t mudouEm_;
  bool     pressionou_ = false;
};
