#pragma once

#include <functional>
#include <future>
#include <memory>
#include <vector>

#include <core/threading/EngineThreadBounded.h>
#include <core/threading/EventType.h>
#include <core/threading/Handle.h>

namespace lite {

class EngineThread;

// Resultado de um find: as cópias, possuídas por quem pediu.
using CopyList = std::vector<std::unique_ptr<EngineThreadBounded>>;

// [DECISAO D7/D42] Conjunto fechado de comandos entre threads (R2):
// Commit, Create, Destroy, Event e Find. Nada de lambdas soltas.
struct CommandBase   { int id = -1; EngineThread* caller = nullptr; bool executed = false; };

struct CommitCommand : CommandBase {
    Handle target;
    const EngineThreadBounded*           borrowedCopy = nullptr;   // commitSync
    std::shared_ptr<EngineThreadBounded> ownedCopy;                // commitAsync
    std::shared_ptr<std::promise<bool>>  promise;                  // só no sync
};

struct CreateCommand  : CommandBase { std::function<void()> instantiate; };

struct DestroyCommand : CommandBase { Handle target; };

struct EventCommand   : CommandBase {
    std::function<void(const EventType&)> handler;
    std::shared_ptr<const EventType>      event;
};

struct FindCommand    : CommandBase {
    const void* sceneFilter = nullptr;                             // [D52] Scene dona exigida (nullptr = sem filtro)
    std::function<bool(EngineThreadBounded*)> match;               // [R5] testa isDeleted() primeiro
    std::shared_ptr<std::promise<CopyList>>   promise;
};

struct CommandBatch {                                              // [D43]
    std::vector<CommitCommand> commits; std::vector<CreateCommand> creates;
    std::vector<DestroyCommand> destroys; std::vector<EventCommand> events;
    std::vector<FindCommand> finds;
};

} // namespace lite
