// =============================================================================
//  escalonador.hpp - Execucao dos cenarios (intercalacao de P1 e P2)
// =============================================================================
#pragma once

#include "etapas.hpp"

#include <map>
#include <string>
#include <vector>

namespace so {

struct OpcoesCenario {
    std::string arquivo       = "dados.txt";
    int         valor_inicial = 100;
    int         incremento1   = 50;    // Proc1
    int         incremento2   = 30;    // Proc2
    std::string roteiro       = "12";  // ordem de escalonamento, repetida ciclicamente
    bool        com_exclusao  = false; // false = Situacao A, true = Situacao B
    bool        pausar        = false; // espera ENTER a cada etapa
};

struct ResultadoCenario {
    std::vector<Registro> registros;
    int                   valor_final = 0;
};

// Cria Proc1 e Proc2, grava o valor inicial no arquivo e executa as etapas
// dos dois processos, uma por vez, na ordem definida pelo roteiro. Imprime o
// log de execucao e as tabelas do nucleo.
ResultadoCenario executarCenario(const OpcoesCenario& op);

struct ResultadoExploracao {
    int                        total = 0;  // intercalacoes completas exploradas
    int                        impasses = 0;
    std::map<int, int>         por_valor;  // valor final -> ocorrencias
    std::map<int, std::string> exemplo;    // valor final -> primeira intercalacao
};

// Explora TODAS as intercalacoes possiveis das etapas de P1 e P2 (busca em
// profundidade) e conta o valor final obtido em cada uma.
ResultadoExploracao explorarIntercalacoes(const OpcoesCenario& op);

}  // namespace so
