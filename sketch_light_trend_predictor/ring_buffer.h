#pragma once
// Buffer circular de tamanho fixo em C++ puro (sem Arduino.h): testável no host.
// Guarda as N amostras mais recentes; quando cheio, a mais antiga é sobrescrita.
// Índices lógicos: 0 = mais antiga, size()-1 = mais recente.
#include <stddef.h>

template <typename T, size_t N>
class RingBuffer {
  static_assert(N > 0, "RingBuffer precisa de capacidade > 0");

 public:
  void push(T valor) {
    dados_[cabeca_] = valor;
    cabeca_ = (cabeca_ + 1) % N;   // nunca passa de N-1: sem overflow de índice
    if (tamanho_ < N) tamanho_++;
  }

  size_t size() const { return tamanho_; }
  static constexpr size_t capacity() { return N; }
  bool empty() const { return tamanho_ == 0; }
  bool full() const { return tamanho_ == N; }
  void clear() { cabeca_ = 0; tamanho_ = 0; }

  // i fora do intervalo devolve T{} (nunca lê memória fora do array).
  T at(size_t i) const {
    if (i >= tamanho_) return T{};
    size_t inicio = (cabeca_ + N - tamanho_) % N;
    return dados_[(inicio + i) % N];
  }

  T newest() const { return empty() ? T{} : at(tamanho_ - 1); }
  T oldest() const { return at(0); }

  // Copia em ordem cronológica (antiga -> recente). Retorna quantas copiou.
  size_t copyTo(T* destino, size_t capacidadeDestino) const {
    size_t n = tamanho_ < capacidadeDestino ? tamanho_ : capacidadeDestino;
    size_t pulo = tamanho_ - n;   // se o destino é menor, fica com as mais recentes
    for (size_t i = 0; i < n; i++) destino[i] = at(pulo + i);
    return n;
  }

 private:
  T dados_[N] = {};
  size_t cabeca_ = 0;    // próxima posição de escrita
  size_t tamanho_ = 0;
};
