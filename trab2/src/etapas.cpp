// =============================================================================
//  etapas.cpp - Funcao obrigatoria de controle das etapas de execucao
// =============================================================================
#include "etapas.hpp"

#include <stdexcept>
#include <string>

namespace so {

namespace {

// Interrompe a simulacao se uma chamada de sistema simulada falhar.
long verificar(long retorno, const Nucleo& nucleo) {
    if (retorno < 0) throw std::runtime_error(nucleo.ultimoErro());
    return retorno;
}

std::string primeiraLinha(const std::string& texto) {
    return texto.substr(0, texto.find('\n'));
}

}  // namespace

// Executa UMA etapa de p e guarda no PCB onde ele parou.
Registro executarEtapa(Nucleo& nucleo, Processo& p,
                       bool com_exclusao) {
    using std::to_string;
    if (p.estado == Estado::BLOQUEADO ||
        p.estado == Estado::TERMINADO)
        throw std::logic_error(p.nome + " nao pode executar");

    Registro r;                  // linha do log desta etapa
    r.pid      = p.pid;
    r.processo = p.nome;
    r.etapa    = p.etapa;        // etapa desta chamada
    p.estado   = Estado::EXECUTANDO;
    const std::string fd = to_string(p.fd);

    switch (p.etapa) {
    case Etapa::ABERTURA:        // open(): obtem um descritor
        p.fd = static_cast<int>(verificar(nucleo.sim_open(
            p, p.arquivo, Modo::LEITURA_ESCRITA), nucleo));
        r.operacao = "open(\"" + p.arquivo + "\", O_RDWR) = fd "
                   + to_string(p.fd);
        p.etapa = com_exclusao ? Etapa::AQUISICAO
                               : Etapa::LEITURA;
        break;

    case Etapa::AQUISICAO:       // entrada na secao critica
        if (nucleo.adquirirBloqueio(p, p.fd)) {
            r.operacao = "Obtém o bloqueio de " + p.arquivo;
            p.etapa = Etapa::LEITURA;
        } else {                 // fica BLOQUEADO em AQUISICAO
            r.operacao = "Bloqueio ocupado (PID " + to_string(
                nucleo.bloqueioDe(p.arquivo)->dono) +
                "): BLOQUEADO na fila";
        }
        break;

    case Etapa::LEITURA: {       // read() -> valor_local
        char buf[32] = {};
        const long n = verificar(nucleo.sim_read(
            p, p.fd, buf, sizeof buf - 1), nucleo);
        p.valor_local = std::stoi(
            std::string(buf, static_cast<std::size_t>(n)));
        r.operacao = "read(fd " + fd + ") -> valor_local = "
                   + to_string(p.valor_local);
        r.valor = to_string(p.valor_local);
        p.etapa = Etapa::ATUALIZACAO;
        break;
    }

    case Etapa::ATUALIZACAO:     // calculo so na memoria local
        p.novo_valor = p.valor_local + p.incremento;
        r.operacao = "Adiciona " + to_string(p.incremento)
                   + ": " + to_string(p.valor_local)
                   + " + " + to_string(p.incremento)
                   + " = " + to_string(p.novo_valor);
        r.valor = to_string(p.novo_valor);
        p.etapa = Etapa::ESCRITA;
        break;

    case Etapa::ESCRITA: {       // lseek() ao inicio + write()
        const std::string txt = to_string(p.novo_valor) + "\n";
        verificar(nucleo.sim_lseek(p, p.fd, 0, Origem::INICIO),
                  nucleo);
        verificar(nucleo.sim_write(p, p.fd, txt.data(),
                                   txt.size()), nucleo);
        r.operacao = "lseek(fd " + fd + ", 0) + write(fd " + fd
                   + ", \"" + to_string(p.novo_valor) + "\")";
        r.valor = to_string(p.novo_valor);
        p.etapa = com_exclusao ? Etapa::LIBERACAO
                               : Etapa::FINALIZACAO;
        break;
    }

    case Etapa::LIBERACAO: {     // saida da secao critica
        const Pid acordado = nucleo.liberarBloqueio(p, p.fd);
        r.operacao = "Libera o bloqueio";
        if (acordado != 0)
            r.operacao += " e acorda PID "
                        + to_string(acordado);
        p.etapa = Etapa::FINALIZACAO;
        break;
    }

    case Etapa::FINALIZACAO:     // close() e fim do processo
        verificar(nucleo.sim_close(p, p.fd), nucleo);
        r.operacao = "close(fd " + fd + "); processo concluído";
        p.fd     = -1;
        p.etapa  = Etapa::CONCLUIDA;
        p.estado = Estado::TERMINADO;
        break;

    case Etapa::CONCLUIDA:
        p.estado = Estado::TERMINADO;
        break;
    }

    if (p.estado == Estado::EXECUTANDO)  // nao bloqueou nem
        p.estado = Estado::PRONTO;       // terminou: pronto
    r.estado_apos = p.estado;
    r.arquivo     = primeiraLinha(lerArquivo(p.arquivo));
    return r;
}

}  // namespace so
