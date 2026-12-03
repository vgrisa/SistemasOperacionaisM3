// =============================================================================
//  etapas.hpp - Funcao obrigatoria de controle das etapas de execucao
// =============================================================================
#pragma once

#include "so_simulado.hpp"

#include <string>

namespace so {

// Registro de uma etapa executada (uma linha do log de execucao).
struct Registro {
    int         passo = 0;
    Pid         pid = 0;
    std::string processo;
    Etapa       etapa = Etapa::ABERTURA;   // etapa que foi executada
    std::string operacao;                  // descricao da operacao realizada
    std::string valor = "-";               // valor lido, calculado ou gravado
    std::string arquivo;                   // conteudo do arquivo apos a etapa
    Estado      estado_apos = Estado::PRONTO;
    bool        cedido = false;            // CPU cedida (o processo indicado nao podia executar)
};

// Executa UMA unica etapa do processo p - a indicada por p.etapa - e deixa
// salvo no proprio PCB o ponto em que parou. Chamadas sucessivas continuam de
// onde a anterior terminou, o que permite intercalar P1 e P2 em qualquer ordem.
// com_exclusao = false -> ABERTURA, LEITURA, ATUALIZACAO, ESCRITA, FINALIZACAO
// com_exclusao = true  -> ABERTURA, AQUISICAO, LEITURA, ATUALIZACAO, ESCRITA,
//                         LIBERACAO, FINALIZACAO
Registro executarEtapa(Nucleo& nucleo, Processo& p, bool com_exclusao);

}  // namespace so
