#pragma once

namespace lite {

class EngineThread;
class EngineThreadBounded;

// [DECISAO D22] Liga a cópia ao original: {thread dona, id}. Só a dona o
// resolve (assert). Os ids são monotônicos e nunca reaproveitados, então o
// handle dispensa "geração": nullptr = original já apagado (um commit
// atrasado é descartado em vez de virar uso depois de liberar).
struct Handle {
    EngineThread* owner = nullptr;
    int id = -1;

    EngineThreadBounded* resolve() const;      // = owner->findObject(id), só na dona
};

} // namespace lite
