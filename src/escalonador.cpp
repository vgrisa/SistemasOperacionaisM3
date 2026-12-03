// =============================================================================
//  escalonador.cpp - Execucao dos cenarios (intercalacao de P1 e P2)
// =============================================================================
#include "escalonador.hpp"

#include <fstream>
#include <iomanip>
#include <iostream>
#include <stdexcept>

namespace so {

namespace {

// Completa a string com espacos contando caracteres UTF-8 (e nao bytes).
std::string ajustar(const std::string& s, std::size_t largura) {
    std::size_t visiveis = 0;
    for (unsigned char c : s)
        if ((c & 0xC0) != 0x80) ++visiveis;
    return visiveis >= largura ? s : s + std::string(largura - visiveis, ' ');
}

bool todosTerminados(const std::deque<Processo>& ps) {
    for (const auto& p : ps)
        if (p.estado != Estado::TERMINADO) return false;
    return true;
}

bool todosAbriram(const std::deque<Processo>& ps) {
    for (const auto& p : ps)
        if (p.etapa == Etapa::ABERTURA) return false;
    return true;
}

// Escolhe quem executa no tique: o processo indicado pelo
// roteiro ou, se ele estiver BLOQUEADO/TERMINADO, o proximo
// PRONTO (a CPU e cedida, como no escalonador de um SO real).
Processo* escolher(std::deque<Processo>& ps,
                   std::size_t indicado, bool& cedido) {
    for (std::size_t k = 0; k < ps.size(); ++k) {
        Processo& p = ps[(indicado + k) % ps.size()];
        if (p.estado == Estado::PRONTO) {
            cedido = (k != 0);
            return &p;
        }
    }
    return nullptr;
}

void imprimirCabecalho(const std::string& arquivo) {
    std::cout << "  " << ajustar("Passo", 6) << ajustar("PID", 6) << ajustar("Proc.", 7)
              << ajustar("Etapa", 13) << ajustar("Operação", 48) << ajustar("Valor", 7)
              << arquivo << "\n  " << std::string(96, '-') << "\n";
}

void imprimirRegistro(const Registro& r) {
    const std::string passo = (r.cedido ? "*" : "") + std::to_string(r.passo);
    std::cout << "  " << std::right << std::setw(4) << passo << "  " << std::left
              << ajustar(std::to_string(r.pid), 6) << ajustar(r.processo, 7)
              << ajustar(nomeEtapa(r.etapa), 13) << ajustar(r.operacao, 48)
              << ajustar(r.valor, 7) << r.arquivo << "\n";
}

// Busca em profundidade: em cada ponto, ramifica para cada
// processo PRONTO, executando UMA etapa dele sobre uma copia.
void explorar(const Nucleo& nucleo, const OpcoesCenario& op,
              std::string& escolhas, ResultadoExploracao& res) {
    const auto& ps = nucleo.processos();
    std::vector<std::size_t> prontos;
    for (std::size_t i = 0; i < ps.size(); ++i)
        if (ps[i].estado == Estado::PRONTO)
            prontos.push_back(i);

    if (prontos.empty()) {       // folha: execucao completa
        if (todosTerminados(ps)) {
            const int valor = lerValor(op.arquivo);
            ++res.total;
            ++res.por_valor[valor];
            res.exemplo.emplace(valor, escolhas);
        } else {
            ++res.impasses;      // todos bloqueados
        }
        return;
    }
    const std::string disco = lerArquivo(op.arquivo);
    for (std::size_t i : prontos) {
        Nucleo copia = nucleo;            // fotografia do estado
        gravarArquivo(op.arquivo, disco); // restaura o arquivo
        executarEtapa(copia, copia.processos()[i],
                      op.com_exclusao);
        escolhas.push_back(static_cast<char>('1' + i));
        explorar(copia, op, escolhas, res);
        escolhas.pop_back();
    }
}

}  // namespace

ResultadoCenario executarCenario(const OpcoesCenario& op) {
    gravarArquivo(op.arquivo, std::to_string(op.valor_inicial) + "\n");
    Nucleo nucleo;
    nucleo.criarProcesso("Proc1", op.arquivo, op.incremento1);
    nucleo.criarProcesso("Proc2", op.arquivo, op.incremento2);
    auto& ps = nucleo.processos();

    std::cout << "  " << op.arquivo << " inicializado com o valor " << op.valor_inicial << "\n";
    for (const auto& p : ps)
        std::cout << "  " << p.nome << ": PID " << p.pid << " (PPID " << p.ppid
                  << " = simulador), incremento +" << p.incremento << "\n";
    std::cout << "  Roteiro do escalonador: ";
    for (char c : op.roteiro) std::cout << "P" << c << " -> ";
    std::cout << "(repete)  |  quantum = 1 etapa\n\n";

    imprimirCabecalho(op.arquivo);
    ResultadoCenario res;
    std::string fotos;
    bool foto_abertura = false, foto_escrita = false, houve_cessao = false;

    // Laco do escalonador: UMA etapa de UM processo por tique
    for (std::size_t tique = 0; !todosTerminados(ps); ++tique) {
        const char c = op.roteiro[tique % op.roteiro.size()];
        bool cedido = false;
        const auto indicado = static_cast<std::size_t>(c - '1');
        Processo* p = escolher(ps, indicado, cedido);
        if (!p) throw std::runtime_error("impasse");

        Registro r = executarEtapa(nucleo, *p, op.com_exclusao);
        r.passo  = static_cast<int>(res.registros.size()) + 1;
        r.cedido = cedido;
        houve_cessao = houve_cessao || cedido;
        res.registros.push_back(r);
        imprimirRegistro(r);

        if (!foto_abertura && todosAbriram(ps)) {
            foto_abertura = true;
            fotos += "\n  >> Núcleo após as chamadas open() (passo " + std::to_string(r.passo) +
                     ")\n" + nucleo.descreverTabelas();
        }
        if (!foto_escrita && r.etapa == Etapa::ESCRITA) {
            foto_escrita = true;
            fotos += "\n  >> Núcleo após a primeira escrita (passo " + std::to_string(r.passo) +
                     ")\n" + nucleo.descreverTabelas();
        }
        if (op.pausar) {
            std::cout << "         [ENTER] próxima etapa..." << std::flush;
            std::string linha;
            std::getline(std::cin, linha);
        }
    }
    res.valor_final = lerValor(op.arquivo);

    if (houve_cessao)
        std::cout << "  (*) o processo indicado pelo roteiro estava BLOQUEADO ou TERMINADO;"
                     " a CPU foi cedida ao outro processo.\n";
    std::cout << fotos << "\n  >> Núcleo ao final (após as chamadas close())\n"
              << nucleo.descreverTabelas();
    return res;
}

ResultadoExploracao explorarIntercalacoes(const OpcoesCenario& op) {
    const bool existia = static_cast<bool>(std::ifstream(op.arquivo));
    const std::string original = lerArquivo(op.arquivo);

    gravarArquivo(op.arquivo, std::to_string(op.valor_inicial) + "\n");
    Nucleo nucleo;
    nucleo.criarProcesso("Proc1", op.arquivo, op.incremento1);
    nucleo.criarProcesso("Proc2", op.arquivo, op.incremento2);

    ResultadoExploracao res;
    std::string escolhas;
    explorar(nucleo, op, escolhas, res);

    if (existia) gravarArquivo(op.arquivo, original);  // devolve o arquivo como estava
    return res;
}

}  // namespace so
