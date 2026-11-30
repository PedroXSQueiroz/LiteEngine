#include <core/threading/EngineThreadBounded.h>

#include <cassert>
#include <future>

#include <core/threading/EngineThread.h>

namespace lite {

EngineThreadBounded::EngineThreadBounded(EngineThread* owner)
    : m_ownerThread(owner)
    , m_affinityThread(owner)
    , m_deletedShared(std::make_shared<std::atomic<bool>>(false)) {   // [D57]
    m_id = owner->registerObject(this);                                // [D51]
}

EngineThreadBounded::EngineThreadBounded(EngineThread* owner, int id)
    : m_ownerThread(owner)
    , m_affinityThread(owner)
    , m_id(id)
    , m_deletedShared(std::make_shared<std::atomic<bool>>(false)) {   // [D57]
    owner->registerObject(this, id);                                   // [D51, DV-06] o id pré-alocado pelo create
}

EngineThreadBounded::EngineThreadBounded(const EngineThreadBounded& original, CopyTag)
    : m_ownerThread(original.m_ownerThread)
    , m_id(original.m_id)
    , m_deletedShared(original.m_deletedShared)   // o mesmo atomic do original: o shared_ptr não copia o bool [D57]
    // Vale também para a cópia de uma cópia (commitAsync): dona e id já são os do original.
    , m_original(Handle{ original.m_ownerThread, original.m_id }) {}

EngineThreadBounded::~EngineThreadBounded() {
    if (!isCopy()) {
        m_ownerThread->unregisterObject(m_id);
    }
}

int EngineThreadBounded::getId() const {
    return m_id;
}

EngineThread* EngineThreadBounded::getOwnerThread() const {
    return m_ownerThread;
}

bool EngineThreadBounded::isCopy() const {
    return m_original.has_value();
}

bool EngineThreadBounded::isDeleted() const {
    return m_isDeletedLocal || m_deletedShared->load();
}

void EngineThreadBounded::destroy() {
    // [DECISAO D23] Sempre comando, até na dona: o flag do original só muda no
    // flush (R3), para que todos os systems vejam a marca durante um update inteiro.
    if (isCopy()) {
        m_isDeletedLocal = true;   // na cópia, o flag local liga na hora
    }
    DestroyCommand command;
    command.target = Handle{ m_ownerThread, m_id };
    m_ownerThread->enqueue(std::move(command));
}

bool EngineThreadBounded::commitSync() {
    // INDEFINIDO: commitSync/commitAsync chamados num original (ver DESVIOS.md)
    // [DECISAO D13] Quem chama espera o flush da dona, então o comando só empresta
    // esta cópia (sem cópia extra). A dona nunca faz commitSync em si mesma (R11).
    assert(ThreadRegistry::current() != m_ownerThread && "commitSync na propria thread dona");

    CommitCommand command;
    command.target = Handle{ m_ownerThread, m_id };
    command.borrowedCopy = this;
    command.promise = std::make_shared<std::promise<bool>>();
    std::future<bool> applied = command.promise->get_future();

    m_ownerThread->enqueue(std::move(command));
    return applied.get();
}

void EngineThreadBounded::commitAsync() {
    // INDEFINIDO: commitSync/commitAsync chamados num original (ver DESVIOS.md)
    // [DECISAO D13] O comando leva uma cópia própria: quem chamou pode editar ou
    // destruir a sua antes do flush sem corrida nem uso depois de liberar.
    CommitCommand command;
    command.target = Handle{ m_ownerThread, m_id };
    command.ownedCopy = std::shared_ptr<EngineThreadBounded>(copy());
    m_ownerThread->enqueue(std::move(command));
}

void EngineThreadBounded::markDeleted() {
    m_isDeletedLocal = true;
    m_deletedShared->store(true);
}

void EngineThreadBounded::checkAccess() const {
    // [D58; DV-55] Afinidade: o objeto é usado na thread de afinidade dele (no
    // original, a dona; na cópia, quem pediu o find, na subárvore inteira). Uma
    // cópia sem afinidade só tem a deleção verificada (Pedro: "Subárvore, sem
    // afinidade livre").
    assert((m_affinityThread == nullptr || ThreadRegistry::current() == m_affinityThread)
           && "acesso fora da thread de afinidade");

    // Deleção, inclusive nas cópias. Numa cópia, o flag compartilhado (D57) muda
    // de forma assíncrona; o falso positivo foi aceito (D58).
    assert(!isDeleted() && "acesso a objeto marcado para delecao");
}

} // namespace lite
