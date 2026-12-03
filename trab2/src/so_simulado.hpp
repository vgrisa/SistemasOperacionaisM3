// =============================================================================
//  so_simulado.hpp - "Nucleo" simplificado de um sistema operacional
//
//  Representa as estruturas que um SO mantem para gerenciar arquivos abertos:
//    * Bloco de controle de processo (PCB), com PID e tabela de descritores;
//    * Tabela global de arquivos abertos (uma entrada por chamada a open());
//    * Bloqueio (lock) de exclusao mutua associado a cada arquivo;
//  e as chamadas de sistema simuladas sim_open, sim_read, sim_write,
//  sim_lseek e sim_close, que operam sobre o arquivo real (dados.txt).
//
//  Trabalho M3 - Sistemas Operacionais - UNIVALI
//  Equipe: Daniel Goncalves, Vinicius Grisa, Enzo Schork
// =============================================================================
#pragma once

#include <array>
#include <cstddef>
#include <deque>
#include <map>
#include <string>

namespace so {

using Pid = int;

constexpr int MAX_DESCRITORES      = 8;   // descritores por processo (fd 0..7)
constexpr int MAX_ARQUIVOS_ABERTOS = 16;  // entradas da tabela global
constexpr int FD_LIVRE    = -1;           // posicao livre na tabela de descritores
constexpr int FD_TERMINAL = -2;           // fd 0, 1 e 2 (stdin, stdout, stderr)

// Modos de abertura - equivalentes a O_RDONLY, O_WRONLY e O_RDWR.
enum class Modo { SOMENTE_LEITURA, SOMENTE_ESCRITA, LEITURA_ESCRITA };

// Origem do reposicionamento - equivalentes a SEEK_SET, SEEK_CUR e SEEK_END.
enum class Origem { INICIO, ATUAL, FIM };

// Estados do ciclo de vida de um processo.
enum class Estado { PRONTO, EXECUTANDO, BLOQUEADO, TERMINADO };

// Etapas da operacao de cada processo (o "contador de programa" simulado).
enum class Etapa {
    ABERTURA,     // open()
    AQUISICAO,    // obtem o bloqueio do arquivo   (somente com exclusao mutua)
    LEITURA,      // read() -> variavel local
    ATUALIZACAO,  // variavel local + incremento
    ESCRITA,      // lseek() + write()
    LIBERACAO,    // libera o bloqueio do arquivo  (somente com exclusao mutua)
    FINALIZACAO,  // close() e termino do processo
    CONCLUIDA     // nada mais a executar
};

// Bloco de controle de processo (PCB) simplificado.
struct Processo {
    Pid         pid  = 0;
    Pid         ppid = 0;                  // PID real do programa simulador
    std::string nome;                      // "Proc1" ou "Proc2"
    std::string arquivo;                   // arquivo que o processo atualiza
    int         incremento = 0;            // valor somado pelo processo
    Estado      estado = Estado::PRONTO;
    Etapa       etapa  = Etapa::ABERTURA;  // proxima etapa a executar
    int         fd = -1;                   // descritor devolvido pelo open()
    int         valor_local = 0;           // valor lido do arquivo
    int         novo_valor  = 0;           // valor calculado na atualizacao
    std::array<int, MAX_DESCRITORES> tabela_fd{};  // fd -> indice na tabela global
};

// Entrada da tabela global de arquivos abertos (open file description).
struct ArquivoAberto {
    bool        em_uso = false;
    std::string caminho;
    Modo        modo = Modo::SOMENTE_LEITURA;
    long        offset = 0;       // posicao corrente de leitura/escrita
    int         referencias = 0;  // quantos descritores apontam para a entrada
    Pid         aberto_por = 0;   // PID que executou o open()
};

// Bloqueio de exclusao mutua (mutex) associado a um arquivo.
struct Bloqueio {
    bool            ocupado = false;
    Pid             dono = 0;
    std::deque<Pid> fila_espera;  // processos bloqueados, em ordem de chegada
};

class Nucleo {
public:
    // ---- Gerencia de processos
    Processo& criarProcesso(const std::string& nome, const std::string& arquivo,
                            int incremento);
    Processo& processo(Pid pid);
    std::deque<Processo>&       processos()       { return processos_; }
    const std::deque<Processo>& processos() const { return processos_; }

    // ---- Chamadas de sistema simuladas (devolvem -1 em caso de erro)
    int  sim_open (Processo& p, const std::string& caminho, Modo modo);
    long sim_read (Processo& p, int fd, char* buffer, std::size_t n);
    long sim_write(Processo& p, int fd, const char* buffer, std::size_t n);
    long sim_lseek(Processo& p, int fd, long deslocamento, Origem origem);
    int  sim_close(Processo& p, int fd);

    // ---- Exclusao mutua sobre o arquivo referenciado por fd
    // true: o processo e o dono do bloqueio.  false: o bloqueio pertence a
    // outro processo; o chamador e posto na fila de espera e fica BLOQUEADO.
    bool adquirirBloqueio(Processo& p, int fd);
    // Libera o bloqueio; havendo fila, repassa-o ao primeiro da fila (FIFO) e
    // o acorda (BLOQUEADO -> PRONTO). Devolve o PID acordado ou 0.
    Pid  liberarBloqueio(Processo& p, int fd);
    const Bloqueio* bloqueioDe(const std::string& caminho) const;

    // ---- Inspecao
    std::string        descreverTabelas() const;
    const std::string& ultimoErro() const { return erro_; }

private:
    ArquivoAberto* entradaDe(Processo& p, int fd);  // valida o descritor

    std::deque<Processo> processos_;  // tabela de processos (PCBs)
    std::array<ArquivoAberto, MAX_ARQUIVOS_ABERTOS> tabela_global_{};
    std::map<std::string, Bloqueio> bloqueios_;     // um bloqueio por arquivo
    Pid         proximo_pid_ = 1001;
    std::string erro_;
};

// Acesso direto ao arquivo real, usado apenas para preparar o cenario e
// conferir o conteudo gravado (nao passa pelas estruturas do nucleo).
void        gravarArquivo(const std::string& caminho, const std::string& conteudo);
std::string lerArquivo(const std::string& caminho);
int         lerValor(const std::string& caminho);

std::string nomeEtapa(Etapa e);
std::string nomeEstado(Estado e);
std::string nomeModo(Modo m);

}  // namespace so
