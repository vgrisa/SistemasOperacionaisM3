CXX      ?= g++
CXXFLAGS ?= -std=c++17 -Wall -Wextra -pedantic -O2
SRC      := src/main.cpp src/so_simulado.cpp src/etapas.cpp src/escalonador.cpp
HDR      := src/so_simulado.hpp src/etapas.hpp src/escalonador.hpp
BIN      := simulador

all: $(BIN)

$(BIN): $(SRC) $(HDR)
	$(CXX) $(CXXFLAGS) -o $@ $(SRC)

run: $(BIN)
	./$(BIN)

clean:
	rm -f $(BIN) dados.txt

.PHONY: all run clean
