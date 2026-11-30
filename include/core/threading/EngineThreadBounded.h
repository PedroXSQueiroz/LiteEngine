#pragma once

#include <atomic>
#include <memory>
#include <optional>

#include <core/threading/Handle.h>

namespace lite {

class EngineThread;

// Marca o construtor de cópia: a cópia NÃO entra no registro da dona.
struct CopyTag {};

// [DECISAO D40] Passkey: só a EngineThread (flush) a constrói. Libera os
// acessos legítimos do applyChanges (lê, na dona, uma cópia cuja afinidade é
// de quem pediu) e da destruição (lê um objeto já marcado).
class FlushAccess {
    friend class EngineThread;
    FlushAccess() = default;
};

// [DECISAO D3/D62] Base, por herança, dos objetos de runtime com thread dona
// (no 3D, a base de Asset3dInstance; também UIElement, configs, câmera,
// HighlightSet, UISurface e binds).
//   - Original: registrado na thread dona; só ela o toca (R1).
//   - Cópia: sai pelo find (ou pelo commitAsync); guarda o handle do original
//     e volta para ele por commit (D6). Numa cópia nada toca o backend (R19).
class EngineThreadBounded {
public:
    explicit EngineThreadBounded(EngineThread* owner);   // original: registra na dona (id do contador, D51);
                                                         // cria o flag compartilhado [D57]
    EngineThreadBounded(EngineThread* owner, int id);    // original com o id pré-alocado pelo create (a raiz) [D51, DV-06]
    virtual ~EngineThreadBounded();                      // original: desregistra; cópia: nada

    int  getId() const;
    EngineThread* getOwnerThread() const;
    bool isCopy() const;                                 // = m_original.has_value()
    bool isDeleted() const;                              // [R4] nunca dispara assert; cópia: local || compartilhado

    // [DECISAO D52] Scene dona, lida pelo filtro do find no passo 6 do flush.
    // nullptr = fora de uma Scene (câmera, configs...). [DV-04]
    virtual const void* getOwnerScene() const { return nullptr; }

    void destroy();                                      // [D23] sempre comando; na cópia liga o flag local na hora
    bool commitSync();                                   // [D13] assert(caller != dona)
    void commitAsync();                                  // [D13] o comando leva uma cópia própria

    virtual std::unique_ptr<EngineThreadBounded> copy() const = 0;                       // [D15] roda na dona
    virtual void applyChanges(const EngineThreadBounded& src, const FlushAccess&) = 0;    // [D37]

protected:
    EngineThreadBounded(const EngineThreadBounded& original, CopyTag);  // cópia: NÃO registra; guarda o handle;
                                                                        // compartilha o flag [D57];
                                                                        // a afinidade é ajustada pelo flush

    // [D58; DV-55] Debug: afinidade e deleção, inclusive nas cópias. Chamada
    // pelo LITE_CHECK_ACCESS() nos acessores de estado das filhas. Uma cópia
    // ainda sem afinidade (em montagem no copy() ou a cópia própria de um
    // commit) só tem a deleção verificada (Pedro: "Subárvore, sem afinidade
    // livre"). Sem isenção por enquanto: nenhum acessor tem a versão com
    // FlushAccess (ver DESVIOS.md).
    void checkAccess() const;

private:
    friend class EngineThread;
    void markDeleted();                                  // liga o local e o compartilhado (só o flush chama)

    EngineThread* m_ownerThread = nullptr;               // original: a dona; cópia: a dona do original
    EngineThread* m_affinityThread = nullptr;            // original: a dona; cópia: quem pediu
    int  m_id = -1;
    bool m_isDeletedLocal = false;
    std::shared_ptr<std::atomic<bool>> m_deletedShared;  // [D57]
    std::optional<Handle> m_original;                    // só nas cópias
};

// [D58] Só em Debug; usa o NDEBUG que o CMake já define na Release. Sem mudança no CMake.
#ifndef NDEBUG
  #define LITE_CHECK_ACCESS() this->checkAccess()
#else
  #define LITE_CHECK_ACCESS() ((void)0)
#endif

} // namespace lite
