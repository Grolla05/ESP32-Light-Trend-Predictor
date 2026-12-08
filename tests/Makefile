# Suíte de testes no host (sem placa). Uso: make -C tests
CXX      := g++
CC       := gcc
SKETCH   := $(firstword $(wildcard ../sketch_*))
UNITY    := vendor/unity
BUILD    := build
INCLUDES := -I$(SKETCH) -I$(UNITY) -Iinclude -Ivendor
CXXFLAGS := -std=c++17 -Wall -Wextra -Werror -DUNIT_TEST $(INCLUDES)
CFLAGS   := -std=c11 -Wall -I$(UNITY)

# Windows (MSYS2): o make do MSYS descarta TMP/TEMP e o gcc tenta escrever em C:\WINDOWS.
ifeq ($(OS),Windows_NT)
export TMP  := $(shell cygpath -m "$(CURDIR)")/$(BUILD)
export TEMP := $(TMP)
endif

SRC   := $(wildcard $(SKETCH)/*.cpp)
TESTS := $(wildcard test_*.cpp)
BINS  := $(patsubst %.cpp,$(BUILD)/%,$(TESTS))

.PHONY: all test clean
all: test

test: $(BINS)
	@set -e; for t in $(BINS); do echo "== $$t"; ./$$t; done
	@echo "Todos os testes passaram."

$(BUILD)/unity.o: $(UNITY)/unity.c | $(BUILD)
	$(CC) $(CFLAGS) -c $< -o $@

$(BUILD)/%: %.cpp $(SRC) $(wildcard $(SKETCH)/*.h) $(BUILD)/unity.o | $(BUILD)
	$(CXX) $(CXXFLAGS) $< $(SRC) $(BUILD)/unity.o -o $@

$(BUILD):
	mkdir -p $(BUILD)

clean:
	rm -rf $(BUILD)
