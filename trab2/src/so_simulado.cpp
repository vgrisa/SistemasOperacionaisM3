// =============================================================================
//  so_simulado.cpp - Implementacao do nucleo simulado
// =============================================================================
#include "so_simulado.hpp"

#include <algorithm>
#include <cstdlib>
#include <fstream>
#include <iomanip>
#include <sstream>
#include <stdexcept>
#include <unistd.h>

namespace so {

// ============================================================ processos ====

Processo& Nucleo::criarProcesso(const std::string& nome, const std::string& arquivo,
                                int incremento) {
    Processo p;
    p.pid        = proximo_pid_++;
    p.ppid       = static_cast<Pid>(::getpid());
    p.nome       = nome;
    p.arquivo    = arquivo;
    p.incremento = incremento;
    p.tabela_fd.fill(FD_LIVRE);
    // Todo processo nasce com stdin (0), stdout (1) e stderr (2) abertos.
    p.tabela_fd[0] = p.tabela_fd[1] = p.tabela_fd[2] = FD_TERMINAL;
    processos_.push_back(p);
    return processos_.back();
}

Processo& Nucleo::processo(Pid pid) {
    for (auto& p : processos_)
        if (p.pid == pid) return p;
    throw std::out_of_range("PID inexistente: " + std::to_string(pid));
}

// ===================================================== open() / close() ====

int Nucleo::sim_open(Processo& p, const std::string& caminho, Modo modo) {
    if (!std::ifstream(caminho)) {
        erro_ = "ENOENT: o arquivo " + caminho + " nao existe";
        return -1;
    }
    // 1) Entrada livre na tabela global de arquivos abertos.
    auto global = std::find_if(tabela_global_.begin(), tabela_global_.end(),
                               [](const ArquivoAberto& a) { return !a.em_uso; });
    if (global == tabela_global_.end()) {
        erro_ = "ENFILE: tabela global de arquivos abertos cheia";
        return -1;
    }
    // 2) Menor descritor livre na tabela do processo (regra do POSIX).
    auto livre = std::find(p.tabela_fd.begin(), p.tabela_fd.end(), FD_LIVRE);
    if (livre == p.tabela_fd.end()) {
        erro_ = "EMFILE: processo " + std::to_string(p.pid) + " sem descritores livres";
        return -1;
    }
    // 3) Liga o descritor do processo a nova entrada global (offset = 0).
    *global = ArquivoAberto{true, caminho, modo, 0, 1, p.pid};
    *livre  = static_cast<int>(global - tabela_global_.begin());
    return static_cast<int>(livre - p.tabela_fd.begin());
}

int Nucleo::sim_close(Processo& p, int fd) {
    ArquivoAberto* a = entradaDe(p, fd);
    if (!a) return -1;
    if (--a->referencias == 0) *a = ArquivoAberto{};  // libera a entrada global
    p.tabela_fd[fd] = FD_LIVRE;                        // libera o descritor
    return 0;
}

ArquivoAberto* Nucleo::entradaDe(Processo& p, int fd) {
    if (fd < 0 || fd >= MAX_DESCRITORES || p.tabela_fd[fd] < 0) {
        erro_ = "EBADF: descritor " + std::to_string(fd) + " invalido para o PID " +
                std::to_string(p.pid);
        return nullptr;
    }
    return &tabela_global_[p.tabela_fd[fd]];
}

// ============================================== read() / write() / lseek() ====

long Nucleo::sim_read(Processo& p, int fd, char* buffer, std::size_t n) {
    ArquivoAberto* a = entradaDe(p, fd);
    if (!a) return -1;
    if (a->modo == Modo::SOMENTE_ESCRITA) {
        erro_ = "EBADF: descritor " + std::to_string(fd) + " aberto somente para escrita";
        return -1;
    }
    std::ifstream arq(a->caminho, std::ios::binary);
    arq.seekg(a->offset);
    arq.read(buffer, static_cast<std::streamsize>(n));
    const long lidos = static_cast<long>(arq.gcount());
    a->offset += lidos;  // como no read() real, o offset avanca
    return lidos;
}

long Nucleo::sim_write(Processo& p, int fd, const char* buffer, std::size_t n) {
    ArquivoAberto* a = entradaDe(p, fd);
    if (!a) return -1;
    if (a->modo == Modo::SOMENTE_LEITURA) {
        erro_ = "EBADF: descritor " + std::to_string(fd) + " aberto somente para leitura";
        return -1;
    }
    std::fstream arq(a->caminho, std::ios::in | std::ios::out | std::ios::binary);
    arq.seekp(a->offset);
    arq.write(buffer, static_cast<std::streamsize>(n));
    arq.flush();
    if (!arq) {
        erro_ = "EIO: falha ao gravar em " + a->caminho;
        return -1;
    }
    a->offset += static_cast<long>(n);
    return static_cast<long>(n);
}

long Nucleo::sim_lseek(Processo& p, int fd, long deslocamento, Origem origem) {
    ArquivoAberto* a = entradaDe(p, fd);
    if (!a) return -1;
    long base = 0;
    if (origem == Origem::ATUAL) base = a->offset;
    if (origem == Origem::FIM)   base = static_cast<long>(lerArquivo(a->caminho).size());
    if (base + deslocamento < 0) {
        erro_ = "EINVAL: deslocamento negativo";
        return -1;
    }
    a->offset = base + deslocamento;
    return a->offset;
}

// ===================================================== exclusao mutua ====

bool Nucleo::adquirirBloqueio(Processo& p, int fd) {
    ArquivoAberto* a = entradaDe(p, fd);
    if (!a) throw std::runtime_error(erro_);
    Bloqueio& b = bloqueios_[a->caminho];
    if (!b.ocupado) {          // livre: o processo entra na secao critica
        b.ocupado = true;
        b.dono    = p.pid;
        return true;
    }
    if (b.dono == p.pid) return true;  // ja recebeu o bloqueio na liberacao
    // Ocupado por outro processo: entra na fila e fica BLOQUEADO.
    if (std::find(b.fila_espera.begin(), b.fila_espera.end(), p.pid) == b.fila_espera.end())
        b.fila_espera.push_back(p.pid);
    p.estado = Estado::BLOQUEADO;
    return false;
}

Pid Nucleo::liberarBloqueio(Processo& p, int fd) {
    ArquivoAberto* a = entradaDe(p, fd);
    if (!a) throw std::runtime_error(erro_);
    Bloqueio& b = bloqueios_[a->caminho];
    if (!b.ocupado || b.dono != p.pid)
        throw std::runtime_error("EPERM: PID " + std::to_string(p.pid) +
                                 " nao e o dono do bloqueio");
    if (b.fila_espera.empty()) {
        b.ocupado = false;
        b.dono    = 0;
        return 0;
    }
    const Pid proximo = b.fila_espera.front();  // repasse em ordem de chegada
    b.fila_espera.pop_front();
    b.dono = proximo;
    processo(proximo).estado = Estado::PRONTO;  // BLOQUEADO -> PRONTO
    return proximo;
}

const Bloqueio* Nucleo::bloqueioDe(const std::string& caminho) const {
    auto it = bloqueios_.find(caminho);
    return it == bloqueios_.end() ? nullptr : &it->second;
}

// ============================================================ inspecao ====

std::string Nucleo::descreverTabelas() const {
    std::ostringstream s;
    s << "  Tabela de processos (PCBs)\n"
      << "    PID   PPID    Nome   Estado      Próxima etapa  fd  valor_local  novo_valor\n";
    for (const auto& p : processos_)
        s << "    " << std::left << std::setw(6) << p.pid << std::setw(8) << p.ppid
          << std::setw(7) << p.nome << std::setw(12) << nomeEstado(p.estado)
          << std::setw(15) << nomeEtapa(p.etapa) << std::setw(4)
          << (p.fd >= 0 ? std::to_string(p.fd) : "-") << std::setw(13) << p.valor_local
          << p.novo_valor << "\n";

    s << "  Tabelas de descritores de arquivo (uma por processo)\n";
    for (const auto& p : processos_) {
        s << "    " << p.nome << " (PID " << p.pid << "):";
        for (int fd = 0; fd < MAX_DESCRITORES; ++fd) {
            const int v = p.tabela_fd[fd];
            if (v == FD_TERMINAL)
                s << "  fd" << fd << "=" << (fd == 0 ? "stdin" : fd == 1 ? "stdout" : "stderr");
            else if (v >= 0)
                s << "  fd" << fd << "->global[" << v << "]";
        }
        s << "\n";
    }

    s << "  Tabela global de arquivos abertos (núcleo)\n"
      << "    idx  arquivo      modo     offset  refs  aberto por\n";
    bool alguma = false;
    for (std::size_t i = 0; i < tabela_global_.size(); ++i) {
        const ArquivoAberto& a = tabela_global_[i];
        if (!a.em_uso) continue;
        alguma = true;
        s << "    [" << i << "]  " << std::left << std::setw(13) << a.caminho
          << std::setw(9) << nomeModo(a.modo) << std::right << std::setw(6) << a.offset
          << std::setw(6) << a.referencias << "  PID " << a.aberto_por << std::left << "\n";
    }
    if (!alguma) s << "    (vazia - nenhum arquivo aberto)\n";

    for (const auto& [caminho, b] : bloqueios_) {
        s << "  Bloqueio de " << caminho << ": ";
        if (!b.ocupado) {
            s << "livre\n";
            continue;
        }
        s << "ocupado por PID " << b.dono << ", fila de espera: [";
        for (std::size_t i = 0; i < b.fila_espera.size(); ++i)
            s << (i ? ", " : "") << b.fila_espera[i];
        s << "]\n";
    }
    return s.str();
}

// ======================================================= disco (direto) ====

void gravarArquivo(const std::string& caminho, const std::string& conteudo) {
    std::ofstream arq(caminho, std::ios::binary | std::ios::trunc);
    arq << conteudo;
    if (!arq) throw std::runtime_error("nao foi possivel gravar " + caminho);
}

std::string lerArquivo(const std::string& caminho) {
    std::ifstream arq(caminho, std::ios::binary);
    std::ostringstream conteudo;
    conteudo << arq.rdbuf();
    return conteudo.str();
}

int lerValor(const std::string& caminho) {
    const std::string texto = lerArquivo(caminho);
    char* fim = nullptr;
    const long valor = std::strtol(texto.c_str(), &fim, 10);
    if (fim == texto.c_str())
        throw std::runtime_error("conteudo invalido em " + caminho + ": \"" + texto + "\"");
    return static_cast<int>(valor);
}

// ============================================================== nomes ====

std::string nomeEtapa(Etapa e) {
    switch (e) {
        case Etapa::ABERTURA:    return "ABERTURA";
        case Etapa::AQUISICAO:   return "AQUISICAO";
        case Etapa::LEITURA:     return "LEITURA";
        case Etapa::ATUALIZACAO: return "ATUALIZACAO";
        case Etapa::ESCRITA:     return "ESCRITA";
        case Etapa::LIBERACAO:   return "LIBERACAO";
        case Etapa::FINALIZACAO: return "FINALIZACAO";
        case Etapa::CONCLUIDA:   return "CONCLUIDA";
    }
    return "?";
}

std::string nomeEstado(Estado e) {
    switch (e) {
        case Estado::PRONTO:     return "PRONTO";
        case Estado::EXECUTANDO: return "EXECUTANDO";
        case Estado::BLOQUEADO:  return "BLOQUEADO";
        case Estado::TERMINADO:  return "TERMINADO";
    }
    return "?";
}

std::string nomeModo(Modo m) {
    switch (m) {
        case Modo::SOMENTE_LEITURA: return "O_RDONLY";
        case Modo::SOMENTE_ESCRITA: return "O_WRONLY";
        case Modo::LEITURA_ESCRITA: return "O_RDWR";
    }
    return "?";
}

}  // namespace so
