#pragma once

#include <atomic>
#include <functional>
#include <future>
#include <map>
#include <memory>
#include <mutex>
#include <string>
#include <thread>
#include <unordered_map>
#include <vector>

#include <core/SceneScopeSystem.h>                       // [D39, D63] o tipo de system que já existe
#include <core/threading/EngineThreadBounded.h>
#include <core/threading/EngineThreadCommand.h>
#include <core/threading/EventType.h>

namespace lite {

// [DECISAO D2] Registro global das EngineThreads; current() via thread_local
// (sem trava por consulta). O índice de registro é a chave dos mapas de
// comandos e define a ordem dos produtores no flush. Entradas mortas nunca
// são apagadas.
// [DV-02] Toda EngineThread nasce antes do primeiro launch: o add monta os
// slots de produtor sem nenhuma thread rodando; criar uma depois é assert.
class ThreadRegistry {
public:
    static int add(EngineThread*);                       // devolve o índice (ordem dos produtores)
    static EngineThread* current();                      // thread_local
    static void bindCurrent(EngineThread*);

private:
    friend class ManagedEngineThread;
    static void markLaunched();                          // [DV-02] o primeiro launch fecha o registro
    static std::vector<EngineThread*>& entries();
    static std::atomic<bool> s_launched;
};

// [DECISAO D1, D6] Thread de longa duração padronizada. Só ela toca os
// originais que possui; fora dela circulam cópias (find) e comandos (commit).
// Tudo o que chega é aplicado num único ponto seguro, o flush(), que roda
// ANTES do update() em toda iteração (D8).
class EngineThread {
public:
    explicit EngineThread(std::string name);             // registra no ThreadRegistry
    virtual ~EngineThread();
    int  index() const;
    bool isOwnerThread() const;

    // [D54; DV-51] Se a thread ainda aceita comandos (false depois do stop). Na
    // descida, a ViewThread consulta o destino antes do invoke (Pedro: "Checar
    // quem recebe"). A consulta e o enqueue não são atômicos (ver DESVIOS.md).
    bool isAcceptingCommands() const { return m_acceptingCommands.load(); }

    // Comandos (produtoras). Descartados depois do stop [D54].
    int  enqueue(CommitCommand); int enqueue(CreateCommand); int enqueue(DestroyCommand);
    int  enqueue(FindCommand);   int enqueue(EventCommand);
    void enqueueBatch(CommandBatch);                     // [D43] uma trava só
    void invoke(std::function<void(const EventType&)> handler,
                std::shared_ptr<const EventType> event); // [D42] adiado; caller = current()

    // [D43, DV-32] Lote de saída (Pedro: "Na EngineThread base"): a própria
    // thread junta os commits das cópias que alterou e os manda de uma vez, um
    // enqueueBatch por thread dona. Só na própria thread (sem trava).
    void queueCommit(const EngineThreadBounded& copy);   // o comando leva uma cópia própria, como o commitAsync [D13]
    void sendQueuedCommits();

    // Configuração (antes do início; sem validação) [D39, D49]
    void addSystem(std::unique_ptr<SceneScopeSystem>);   // a base só GUARDA; não chama hook nenhum [D63]
    void addSetupTask(std::function<void()>);

    // Ids (atômico; o create chamado de fora pré-aloca) [D51]
    int  allocateId();

    // Dona
    EngineThreadBounded* findObject(int id) const;       // [D31] usado pelo Handle
    const std::vector<int>& markedForDeletion() const;   // lista de carência [D25]

protected:
    void flush();                                        // §3.4, passos 1–7
    void runSetupTasks();                                // fim do setup (gerenciada) / ui_ready (UI, D65)
    const std::vector<std::unique_ptr<SceneScopeSystem>>& systems() const;   // a thread específica chama os hooks
    void destroySystems();                               // [DV-07] a filha chama no cleanup(), na própria thread, antes de liberar o backend
    virtual void update(float dt) = 0;                   // a lógica específica da thread [D63]
    virtual void finalizeDeletion(const std::vector<int>& ids) = 0;   // [D69] roteia pela Scene
    void stopAcceptingCommands(); void breakPendingPromises();       // [D54]

private:
    friend class EngineThreadBounded;
    friend class ThreadRegistry;

    int  registerObject(EngineThreadBounded*);           // id via allocateId()
    void registerObject(EngineThreadBounded*, int id);   // id pré-alocado pelo create (a raiz) [D51, DV-06]
    void unregisterObject(int id);
    void addProducer(int producerIndex);                 // [DV-02] só o ThreadRegistry::add, antes do launch
    void markSubtree(EngineThreadBounded* root);         // [D25, D53] passo 4 do flush

    // Preenche id e caller e empurra sob o mutex do produtor.
    template <typename Command>
    int  pushCommand(std::map<int, std::vector<Command>>& queues, Command command);

    std::string m_name;
    int m_index = -1;

    // [DECISAO D9, D28] Um mapa por tipo de comando (chave = índice do produtor)
    // e um mutex por produtor, segurado só no push e na troca. [DV-02] As
    // chaves são criadas antes do launch e nunca mudam depois: produtores e
    // flush só leem a estrutura dos mapas (at/iteração).
    std::map<int, std::mutex>                  m_producerMutexes;
    std::map<int, std::vector<CommitCommand>>  m_commitQueues;
    std::map<int, std::vector<CreateCommand>>  m_createQueues;
    std::map<int, std::vector<DestroyCommand>> m_destroyQueues;
    std::map<int, std::vector<EventCommand>>   m_eventQueues;
    std::map<int, std::vector<FindCommand>>    m_findQueues;

    std::atomic<int>  m_nextCommandId{0};                // [D11]
    std::atomic<int>  m_nextObjectId{0};                 // [D51] [DV-03] o primeiro id é 0
    std::atomic<bool> m_acceptingCommands{true};         // [D54]

    std::unordered_map<int, EngineThreadBounded*> m_objects;   // registro dos originais, SEM posse
    std::vector<int> m_markedThisFlush;                  // [D31] double buffer da deleção: o passo 2 consome
    std::vector<int> m_markedLastFlush;                  //       a lista antiga enquanto o passo 4 enche a nova
    std::unordered_map<int, CopyList> m_copies;          // [D31] só durante o passo 6

    // [DV-07] Destruídos pela filha, no cleanup(), via destroySystems().
    std::vector<std::unique_ptr<SceneScopeSystem>> m_systems;
    std::vector<std::function<void()>> m_setupTasks;

    // [D43, DV-32] Lote de saída, por thread dona. Só esta thread o toca.
    std::unordered_map<EngineThread*, CommandBatch> m_outgoingBatches;
};

class ManagedEngineThread : public EngineThread {       // [D27] laço nosso
public:
    explicit ManagedEngineThread(std::string name);
    // INDEFINIDO: destrutor chamar stop() como "cinto de segurança", como o ~SceneRenderer de hoje (ver DESVIOS.md)

    void launch(); void waitReady(); void start(); void stop();

protected:
    virtual bool setup() = 0;      // na thread nova; no fim: runSetupTasks()
    virtual void cleanup() = 0;    // na thread nova
    // threadMain: bindCurrent → setup (false → direto para o cleanup, como hoje) → runSetupTasks → ready
    //   → [enquanto !started: flush(); sleep 1 ms]                         [D67]
    //   → [enquanto running: flush(); update(dt); sleep 1 ms]              [D1, D8]
    //   → stop (§3.3): flush final, breakPendingPromises, cleanup, bindCurrent(nullptr); entrada morta

private:
    void threadMain();

    std::thread m_thread;
    std::atomic<bool> m_running{false};
    std::atomic<bool> m_started{false};
    std::promise<void> m_readyPromise;
    std::future<void>  m_readyFuture;
};

class UnmanagedEngineThread : public EngineThread {     // [D27] laço alheio
public:
    explicit UnmanagedEngineThread(std::string name);
    void pump(float dt);           // flush(); update(dt);  [R6]
};

} // namespace lite
