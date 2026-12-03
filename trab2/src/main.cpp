// =============================================================================
//  main.cpp - Simulacao de gerenciamento de arquivos abertos e acesso concorrente
//
//  Trabalho M3 - Sistemas Operacionais - Ciencia da Computacao - UNIVALI
//  Equipe: Daniel Goncalves, Vinicius Grisa, Enzo Schork
//
//  Uso: ./simulador [-a] [-b] [-e] [-i inicial] [-1 inc] [-2 inc] [-o roteiro] [-p]
// =============================================================================
#include "escalonador.hpp"

#include <cstdlib>
#include <iostream>
#include <string>
#include <unistd.h>

namespace {

const std::string LINHA_DUPLA(100, '=');
const std::string LINHA(100, '-');

void uso(const char* programa) {
    std::cout
        << "Uso: " << programa << " [opções]\n"
        << "  -a          executa somente a Situação A (sem sincronização)\n"
        << "  -b          executa somente a Situação B (com exclusão mútua)\n"
        << "  -e          executa somente o experimento com todas as intercalações\n"
        << "              (sem -a, -b ou -e, executa tudo)\n"
        << "  -i VALOR    valor inicial gravado em dados.txt        (padrão 100)\n"
        << "  -1 VALOR    incremento de Proc1                        (padrão 50)\n"
        << "  -2 VALOR    incremento de Proc2                        (padrão 30)\n"
        << "  -o ROTEIRO  ordem de escalonamento, repetida ciclicamente; cada dígito\n"
        << "              (1 ou 2) concede uma etapa ao processo     (padrão 12)\n"
        << "              ex.: -o 12 alterna P1/P2; -o 1111122222 executa em série\n"
        << "  -p          pausa a cada etapa (pressione ENTER para avançar)\n"
        << "  -h          mostra esta ajuda\n";
}

int lerNaoNegativo(const char* texto, char opcao) {
    char* fim = nullptr;
    const long valor = std::strtol(texto, &fim, 10);
    if (*texto == '\0' || *fim != '\0' || valor < 0 || valor > 100000000) {
        std::cerr << "Valor inválido para -" << opcao << ": " << texto
                  << " (use um inteiro entre 0 e 100000000)\n";
        std::exit(1);
    }
    return static_cast<int>(valor);
}

void titulo(const std::string& texto) {
    std::cout << "\n" << LINHA << "\n " << texto << "\n" << LINHA << "\n";
}

void conclusao(const so::ResultadoCenario& r, int esperado, const so::OpcoesCenario& op) {
    std::cout << "\n  VALOR FINAL em " << op.arquivo << ": " << r.valor_final
              << "   (esperado: " << esperado << ")  ->  ";
    if (r.valor_final == esperado) {
        std::cout << "CONSISTENTE\n";
        return;
    }
    std::cout << "INCONSISTENTE (condição de corrida)\n";
    const int perdido = esperado - r.valor_final;
    if (perdido == op.incremento1 && perdido != op.incremento2)
        std::cout << "  A atualização de Proc1 (+" << op.incremento1
                  << ") foi sobrescrita por Proc2: atualização perdida (lost update).\n";
    else if (perdido == op.incremento2 && perdido != op.incremento1)
        std::cout << "  A atualização de Proc2 (+" << op.incremento2
                  << ") foi sobrescrita por Proc1: atualização perdida (lost update).\n";
    else
        std::cout << "  Diferença de " << perdido << " em relação ao esperado.\n";
}

void imprimirExploracao(const std::string& nome, const so::ResultadoExploracao& r, int esperado) {
    std::cout << "  " << nome << ": " << r.total << " intercalações completas";
    if (r.impasses) std::cout << " (+" << r.impasses << " em impasse)";
    std::cout << "\n";
    for (const auto& [valor, quantidade] : r.por_valor) {
        const double pct = 100.0 * quantidade / r.total;
        std::cout << "      valor final " << valor << (valor == esperado ? " (correto)  " : " (incorreto)")
                  << ": " << quantidade << " (" << static_cast<int>(pct * 10 + 0.5) / 10.0
                  << "%)   ex.: " << r.exemplo.at(valor) << "\n";
    }
}

}  // namespace

int main(int argc, char* argv[]) {
    so::OpcoesCenario op;
    bool a = false, b = false, e = false;

    int c;
    while ((c = getopt(argc, argv, "abei:1:2:o:ph")) != -1) {
        switch (c) {
            case 'a': a = true; break;
            case 'b': b = true; break;
            case 'e': e = true; break;
            case 'i': op.valor_inicial = lerNaoNegativo(optarg, 'i'); break;
            case '1': op.incremento1   = lerNaoNegativo(optarg, '1'); break;
            case '2': op.incremento2   = lerNaoNegativo(optarg, '2'); break;
            case 'o': op.roteiro = optarg; break;
            case 'p': op.pausar = true; break;
            case 'h': uso(argv[0]); return 0;
            default:  uso(argv[0]); return 1;
        }
    }
    if (op.roteiro.empty() || op.roteiro.find_first_not_of("12") != std::string::npos) {
        std::cerr << "Roteiro inválido: \"" << op.roteiro << "\" (use apenas os dígitos 1 e 2)\n";
        return 1;
    }
    if (!a && !b && !e) a = b = e = true;

    const int esperado = op.valor_inicial + op.incremento1 + op.incremento2;

    std::cout << LINHA_DUPLA << "\n"
              << " SIMULAÇÃO DE GERENCIAMENTO DE ARQUIVOS ABERTOS E ACESSO CONCORRENTE\n"
              << " Sistemas Operacionais - UNIVALI - Trabalho M3\n"
              << " Equipe: Daniel Gonçalves, Vinicius Grisa, Enzo Schork\n"
              << LINHA_DUPLA << "\n"
              << " Programa simulador: PID real " << getpid() << "\n"
              << " Arquivo compartilhado: " << op.arquivo << " | valor inicial " << op.valor_inicial
              << " | Proc1 +" << op.incremento1 << " | Proc2 +" << op.incremento2 << "\n"
              << " Resultado esperado de uma execução correta: " << op.valor_inicial << " + "
              << op.incremento1 << " + " << op.incremento2 << " = " << esperado << "\n";

    try {
        so::ResultadoCenario ra, rb;
        if (a) {
            titulo("SITUAÇÃO A - Acesso SEM sincronização");
            op.com_exclusao = false;
            ra = so::executarCenario(op);
            conclusao(ra, esperado, op);
        }
        if (b) {
            titulo("SITUAÇÃO B - Acesso COM exclusão mútua (bloqueio do arquivo)");
            op.com_exclusao = true;
            rb = so::executarCenario(op);
            conclusao(rb, esperado, op);
        }
        if (e) {
            titulo("EXPERIMENTO - Todas as intercalações possíveis das etapas de P1 e P2");
            std::cout << "  Cada sequência indica qual processo executou cada etapa "
                         "(ex.: 1122... = P1, P1, P2, P2, ...).\n\n";
            op.com_exclusao = false;
            imprimirExploracao("Sem sincronização  ", so::explorarIntercalacoes(op), esperado);
            op.com_exclusao = true;
            imprimirExploracao("Com exclusão mútua ", so::explorarIntercalacoes(op), esperado);
        }
        if (a && b) {
            std::cout << "\n" << LINHA_DUPLA << "\n RESUMO\n"
                      << "   Situação A (sem sincronização): " << ra.valor_final
                      << (ra.valor_final == esperado ? "  CONSISTENTE" : "  INCONSISTENTE") << "\n"
                      << "   Situação B (exclusão mútua)   : " << rb.valor_final
                      << (rb.valor_final == esperado ? "  CONSISTENTE" : "  INCONSISTENTE") << "\n"
                      << "   Valor esperado                : " << esperado << "\n"
                      << LINHA_DUPLA << "\n";
        }
    } catch (const std::exception& ex) {
        std::cerr << "\nErro na simulação: " << ex.what() << "\n";
        return 1;
    }
    return 0;
}
