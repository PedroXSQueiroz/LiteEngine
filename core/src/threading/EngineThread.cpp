#include <core/threading/EngineThread.h>

#include <cassert>
#include <chrono>
#include <iterator>

#include <core/data/assets/Node.h>

namespace lite {

namespace {

// [DECISAO D2] Thread corrente: consulta sem trava.
thread_local EngineThread* t_currentThread = nullptr;

// Move os comandos de 'from' para o fim de 'to'.
template <typename Command>
void appendMoved(std::vector<Command>& to, std::vector<Command>& from) {
    to.insert(to.end(), std::make_move_iterator(from.begin()), std::make_move_iterator(from.end()));
    from.clear();
}

} // namespace

// ===================== Handle =====================

EngineThreadBounded* Handle::resolve() const {
    // [DECISAO D22] Só a dona resolve.
    assert(owner && owner->isOwnerThread() && "Handle::resolve fora da thread dona");
    return owner->findObject(id);
}

// ===================== ThreadRegistry =====================

std::atomic<bool> ThreadRegistry::s_launched{false};

std::vector<EngineThread*>& ThreadRegistry::entries() {
    static std::vector<EngineThread*> s_entries;   // entradas mortas nunca são apagadas
    return s_entries;
}

int ThreadRegistry::add(EngineThread* thread) {
    // [DV-02] Toda EngineThread nasce antes do primeiro launch (§3.3, passo 2):
    // os slots de produtor só são criados aqui, com nenhuma thread rodando.
    assert(!s_launched.load() && "EngineThread criada depois do primeiro launch");

    std::vector<EngineThread*>& threads = entries();
    const int index = static_cast<int>(threads.size());

    // O slot da nova em cada thread já registrada, e o de cada uma na nova.
    for (EngineThread* existing : threads) {
        existing->addProducer(index);
        thread->addProducer(existing->index());
    }
    thread->addProducer(index);   // a dona também enfileira para si mesma [D23]

    threads.push_back(thread);
    return index;
}

EngineThread* ThreadRegistry::current() {
    return t_currentThread;
}

void ThreadRegistry::bindCurrent(EngineThread* thread) {
    t_currentThread = thread;
}

void ThreadRegistry::markLaunched() {
    s_launched.store(true);
}

// ===================== EngineThread =====================

EngineThread::EngineThread(std::string name)
    : m_name(std::move(name)) {
    m_index = ThreadRegistry::add(this);
}

EngineThread::~EngineThread() = default;

int EngineThread::index() const {
    return m_index;
}

bool EngineThread::isOwnerThread() const {
    return ThreadRegistry::current() == this;
}

void EngineThread::addProducer(int producerIndex) {
    m_producerMutexes.try_emplace(producerIndex);
    m_commitQueues[producerIndex];
    m_createQueues[producerIndex];
    m_destroyQueues[producerIndex];
    m_eventQueues[producerIndex];
    m_findQueues[producerIndex];
}

template <typename Command>
int EngineThread::pushCommand(std::map<int, std::vector<Command>>& queues, Command command) {
    // INDEFINIDO: enqueue fora de uma EngineThread (caller nulo) (ver DESVIOS.md)
    EngineThread* caller = ThreadRegistry::current();
    command.caller = caller;
    command.id = m_nextCommandId.fetch_add(1);
    const int commandId = command.id;

    std::lock_guard<std::mutex> lock(m_producerMutexes.at(caller->index()));
    // [DECISAO D54] Depois do stop, descartado (assert em Debug). Lido sob o
    // mutex do produtor, o mesmo da troca do flush: nada escapa do flush final.
    if (!m_acceptingCommands.load()) {
        assert(false && "enqueue numa EngineThread que ja parou");
        return commandId;
    }
    queues.at(caller->index()).push_back(std::move(command));
    return commandId;
}

int EngineThread::enqueue(CommitCommand command)  { return pushCommand(m_commitQueues,  std::move(command)); }
int EngineThread::enqueue(CreateCommand command)  { return pushCommand(m_createQueues,  std::move(command)); }
int EngineThread::enqueue(DestroyCommand command) { return pushCommand(m_destroyQueues, std::move(command)); }
int EngineThread::enqueue(FindCommand command)    { return pushCommand(m_findQueues,    std::move(command)); }
int EngineThread::enqueue(EventCommand command)   { return pushCommand(m_eventQueues,   std::move(command)); }

void EngineThread::enqueueBatch(CommandBatch batch) {
    // INDEFINIDO: enqueue fora de uma EngineThread (caller nulo) (ver DESVIOS.md)
    EngineThread* caller = ThreadRegistry::current();
    const int producer = caller->index();

    auto stamp = [&](CommandBase& command) {
        command.caller = caller;
        command.id = m_nextCommandId.fetch_add(1);
    };
    for (CommitCommand& command : batch.commits)   stamp(command);
    for (CreateCommand& command : batch.creates)   stamp(command);
    for (DestroyCommand& command : batch.destroys) stamp(command);
    for (EventCommand& command : batch.events)     stamp(command);
    for (FindCommand& command : batch.finds)       stamp(command);

    // [DECISAO D43] O lote inteiro sob UMA trava do produtor: o flush nunca
    // enxerga só parte das mudanças de um update.
    std::lock_guard<std::mutex> lock(m_producerMutexes.at(producer));
    if (!m_acceptingCommands.load()) {   // [D54]
        assert(false && "enqueueBatch numa EngineThread que ja parou");
        return;
    }
    appendMoved(m_commitQueues.at(producer),  batch.commits);
    appendMoved(m_createQueues.at(producer),  batch.creates);
    appendMoved(m_destroyQueues.at(producer), batch.destroys);
    appendMoved(m_eventQueues.at(producer),   batch.events);
    appendMoved(m_findQueues.at(producer),    batch.finds);
}

void EngineThread::invoke(std::function<void(const EventType&)> handler,
                          std::shared_ptr<const EventType> event) {
    // [DECISAO D42] Adiado: o handler roda nesta thread (a dona dele), no passo 5 do flush.
    EventCommand command;
    command.handler = std::move(handler);
    command.event = std::move(event);
    enqueue(std::move(command));
}

void EngineThread::queueCommit(const EngineThreadBounded& copy) {
    // [D43, DV-32] Só a própria thread enche o lote dela: sem trava.
    assert(isOwnerThread() && "queueCommit fora da propria thread");
    // INDEFINIDO: commitSync/commitAsync chamados num original (ver DESVIOS.md)
    // [D13] Como o commitAsync: o comando leva uma cópia própria, então quem
    // chamou pode editar ou destruir a sua antes do envio.
    CommitCommand command;
    command.target = Handle{ copy.getOwnerThread(), copy.getId() };
    command.ownedCopy = std::shared_ptr<EngineThreadBounded>(copy.copy());
    m_outgoingBatches[copy.getOwnerThread()].commits.push_back(std::move(command));
}

void EngineThread::sendQueuedCommits() {
    assert(isOwnerThread() && "sendQueuedCommits fora da propria thread");
    // [D43] Um enqueueBatch por thread dona: cada uma recebe o lote sob uma
    // trava só, e o flush dela nunca enxerga só parte das mudanças.
    for (auto& [owner, batch] : m_outgoingBatches) {
        owner->enqueueBatch(std::move(batch));
    }
    m_outgoingBatches.clear();
}

void EngineThread::addSystem(std::unique_ptr<SceneScopeSystem> system) {
    m_systems.push_back(std::move(system));
}

void EngineThread::addSetupTask(std::function<void()> task) {
    m_setupTasks.push_back(std::move(task));
}

int EngineThread::allocateId() {
    // [DV-03] O primeiro id é 0 (o -1 continua sendo "sem id").
    return m_nextObjectId.fetch_add(1);
}

EngineThreadBounded* EngineThread::findObject(int id) const {
    auto it = m_objects.find(id);
    return it != m_objects.end() ? it->second : nullptr;
}

const std::vector<int>& EngineThread::markedForDeletion() const {
    // No update N: o que o flush N marcou (o passo 7 já o passou para a lista antiga).
    return m_markedLastFlush;
}

void EngineThread::runSetupTasks() {
    for (std::function<void()>& task : m_setupTasks) {
        task();
    }
}

const std::vector<std::unique_ptr<SceneScopeSystem>>& EngineThread::systems() const {
    return m_systems;
}

void EngineThread::destroySystems() {
    // [DV-07] Chamado pelo cleanup() da filha, nesta thread: os systems com
    // recurso de backend (wireframe, render do gizmo) morrem antes do Engine.
    m_systems.clear();
}

void EngineThread::stopAcceptingCommands() {
    m_acceptingCommands.store(false);
}

void EngineThread::breakPendingPromises() {
    // [DECISAO D54] Descarta o que sobrou nas filas: as promises morrem sem valor
    // e quem espera recebe std::future_error (broken_promise) em vez de travar.
    for (auto& [producer, mutex] : m_producerMutexes) {
        std::lock_guard<std::mutex> lock(mutex);
        m_commitQueues.at(producer).clear();
        m_createQueues.at(producer).clear();
        m_destroyQueues.at(producer).clear();
        m_eventQueues.at(producer).clear();
        m_findQueues.at(producer).clear();
    }
}

int EngineThread::registerObject(EngineThreadBounded* object) {
    const int id = allocateId();
    m_objects[id] = object;
    return id;
}

void EngineThread::registerObject(EngineThreadBounded* object, int id) {
    // [D51, DV-06] A raiz criada pelo create entra com o id que o create já devolveu.
    m_objects[id] = object;
}

void EngineThread::unregisterObject(int id) {
    m_objects.erase(id);
}

void EngineThread::markSubtree(EngineThreadBounded* root) {
    // [DECISAO D53] Marca a raiz e percorre os children de Node, com dynamic_cast
    // para EngineThreadBounded: o wireframe segura ponteiros para meshes FILHOS,
    // que também precisam entrar na lista de carência.
    std::function<void(Node&)> markChildren = [&](Node& node) {
        for (std::unique_ptr<Node>& child : node.children) {
            if (EngineThreadBounded* bounded = dynamic_cast<EngineThreadBounded*>(child.get())) {
                bounded->markDeleted();
                m_markedThisFlush.push_back(bounded->getId());
            }
            markChildren(*child);
        }
    };

    root->markDeleted();
    m_markedThisFlush.push_back(root->getId());
    if (Node* node = dynamic_cast<Node*>(root)) {
        markChildren(*node);
    }
}

void EngineThread::flush() {
    // ---- 1. Por produtor, na ordem do registro: sob o mutex DELE, troca os 5 mapas [D9, D28]
    std::vector<CommitCommand>  commits;
    std::vector<CreateCommand>  creates;
    std::vector<DestroyCommand> destroys;
    std::vector<EventCommand>   events;
    std::vector<FindCommand>    finds;
    for (auto& [producer, mutex] : m_producerMutexes) {
        std::vector<CommitCommand>  producerCommits;
        std::vector<CreateCommand>  producerCreates;
        std::vector<DestroyCommand> producerDestroys;
        std::vector<EventCommand>   producerEvents;
        std::vector<FindCommand>    producerFinds;
        {
            std::lock_guard<std::mutex> lock(mutex);
            producerCommits.swap(m_commitQueues.at(producer));
            producerCreates.swap(m_createQueues.at(producer));
            producerDestroys.swap(m_destroyQueues.at(producer));
            producerEvents.swap(m_eventQueues.at(producer));
            producerFinds.swap(m_findQueues.at(producer));
        }
        appendMoved(commits,  producerCommits);
        appendMoved(creates,  producerCreates);
        appendMoved(destroys, producerDestroys);
        appendMoved(events,   producerEvents);
        appendMoved(finds,    producerFinds);
    }

    // ---- 2. Destrói o que o flush anterior marcou: GPU + erase, roteado pela Scene dona [D25, D69]
    finalizeDeletion(m_markedLastFlush);

    // ---- 3. In: commits (handle nulo ou marcado ⇒ descarta), depois creates
    for (CommitCommand& command : commits) {
        EngineThreadBounded* original = command.target.resolve();
        const EngineThreadBounded* source = command.borrowedCopy ? command.borrowedCopy : command.ownedCopy.get();
        const bool applied = original && !original->isDeleted();
        if (applied) {
            original->applyChanges(*source, FlushAccess());
        }
        if (command.promise) {
            command.promise->set_value(applied);   // o commitSync recebe false quando descartado
        }
        command.executed = true;
    }
    for (CreateCommand& command : creates) {
        command.instantiate();
        command.executed = true;
    }

    // ---- 4. Destroy: nulo ou já marcado ⇒ ignora; senão marca a raiz + a subárvore [D23, D25, D53, D57]
    for (DestroyCommand& command : destroys) {
        EngineThreadBounded* target = command.target.resolve();
        if (target && !target->isDeleted()) {
            markSubtree(target);
        }
        command.executed = true;
    }

    // ---- 5. Events: o handler roda aqui, na dona dele [D42]
    for (EventCommand& command : events) {
        command.handler(*command.event);
        command.executed = true;
    }

    // ---- 6. Out: cópias para os finds [D10, D15, D52]
    // [DV-05, DV-55] A afinidade de quem pediu vai para a subárvore copiada
    // inteira, pelos children de Node, como a marcação da D53 (Pedro:
    // "Subárvore, sem afinidade livre").
    std::function<void(Node&, EngineThread*)> bindSubtreeAffinity = [&bindSubtreeAffinity](Node& node, EngineThread* affinity) {
        for (std::unique_ptr<Node>& child : node.children) {
            if (EngineThreadBounded* bounded = dynamic_cast<EngineThreadBounded*>(child.get())) {
                bounded->m_affinityThread = affinity;
            }
            bindSubtreeAffinity(*child, affinity);
        }
    };
    for (FindCommand& command : finds) {
        m_copies[command.id];   // a entrada existe sempre, mesmo vazia [D10]
    }
    for (auto& entry : m_objects) {
        EngineThreadBounded* object = entry.second;
        for (FindCommand& command : finds) {
            // [D52, DV-04] Filtro da Scene dona antes do predicado (nullptr = sem filtro).
            if (command.sceneFilter && object->getOwnerScene() != command.sceneFilter) {
                continue;
            }
            if (!command.match(object)) {
                continue;
            }
            std::unique_ptr<EngineThreadBounded> copy = object->copy();
            copy->m_affinityThread = command.caller;
            if (Node* copiedNode = dynamic_cast<Node*>(copy.get())) {
                bindSubtreeAffinity(*copiedNode, command.caller);
            }
            m_copies[command.id].push_back(std::move(copy));
        }
    }
    for (FindCommand& command : finds) {
        command.promise->set_value(std::move(m_copies[command.id]));
        command.executed = true;
    }
    m_copies.clear();

    // ---- 7. O que esta passada marcou vira a carência do próximo update
    m_markedLastFlush = m_markedThisFlush;
    m_markedThisFlush.clear();
}

// ===================== ManagedEngineThread =====================

ManagedEngineThread::ManagedEngineThread(std::string name)
    : EngineThread(std::move(name))
    , m_readyFuture(m_readyPromise.get_future()) {}

void ManagedEngineThread::launch() {
    ThreadRegistry::markLaunched();   // [DV-02] daqui em diante, criar EngineThread é assert
    m_thread = std::thread(&ManagedEngineThread::threadMain, this);
}

void ManagedEngineThread::waitReady() {
    m_readyFuture.wait();
}

void ManagedEngineThread::start() {
    m_started.store(true);
}

void ManagedEngineThread::stop() {
    // [DECISAO D54] 1. Para de aceitar comandos; os passos 2 a 5 rodam na própria
    // thread, no fim do threadMain. Idempotente, como o SceneRenderer::stop() de hoje.
    stopAcceptingCommands();
    m_running.store(false);
    m_started.store(true);   // como hoje: destrava o laço de pré-início se start() nunca foi chamado
    if (m_thread.joinable()) {
        m_thread.join();
    }
}

void ManagedEngineThread::threadMain() {
    ThreadRegistry::bindCurrent(this);

    if (setup()) {
        runSetupTasks();
        m_running.store(true);
        m_readyPromise.set_value();

        // [DECISAO D67] Laço de pré-início com flush: as tarefas de setup das
        // outras threads fazem find aqui e esperam; sem o flush, a subida trava.
        while (!m_started.load() && m_running.load()) {
            flush();
            std::this_thread::sleep_for(std::chrono::milliseconds(1));
        }

        // [DECISAO D1, D8] flush → update(dt) → espera de 1 ms: o laço do
        // SceneRenderer de hoje, generalizado.
        auto prevTime = std::chrono::high_resolution_clock::now();
        while (m_running.load()) {
            auto now = std::chrono::high_resolution_clock::now();
            float dt = std::chrono::duration<float>(now - prevTime).count();
            prevTime = now;

            flush();
            update(dt);

            std::this_thread::sleep_for(std::chrono::milliseconds(1));
        }

        // [DECISAO D54] 2. Flush final (o cleanup drena, R7); 3. promises pendentes quebradas.
        flush();
        breakPendingPromises();
    } else {
        // INDEFINIDO: na falha do setup, parar de aceitar comandos e quebrar as promises (ver DESVIOS.md)
        m_readyPromise.set_value();   // como hoje: destrava o waitReady mesmo em falha
    }

    // [DECISAO D54] 4. cleanup na própria thread; 5. a entrada no registro fica morta, nunca apagada.
    cleanup();
    ThreadRegistry::bindCurrent(nullptr);
}

// ===================== UnmanagedEngineThread =====================

UnmanagedEngineThread::UnmanagedEngineThread(std::string name)
    : EngineThread(std::move(name)) {}

void UnmanagedEngineThread::pump(float dt) {
    // [R6] Laço alheio: flush e depois update, sempre.
    flush();
    update(dt);
}

} // namespace lite
