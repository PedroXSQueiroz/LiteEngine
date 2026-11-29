#pragma once

#include <unordered_set>

#include <glm/glm.hpp>

#include <core/input/InputEnums.h>
#include <core/threading/EventType.h>

namespace lite {

// [DECISAO D42, §3.12; DV-38] O evento de um bind que disparou, entregue ao
// handler na thread de destino. Leva o estado da ação e o que o handler não
// consegue consultar de lá: a posição do ponteiro e as teclas pressionadas
// (ex.: o Shift esquerdo do clique, §3.9).
struct InputActionEvent : EventType {
    glm::vec2 value { 0.0f };
    INPUT_ACTION_PHASES phase = INPUT_ACTION_PHASES::NONE;
    glm::vec2 pointer { 0.0f };
    std::unordered_set<INPUT_KEYS> pressedKeys;
};

} // namespace lite
