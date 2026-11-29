#pragma once

#include <optional>

#include <core/concepts/EngineConcepts.h>
#include <core/input/InputEvent.h>
// #include <core/scene/SceneRenderer.h>

#include <glm/glm.hpp>

namespace lite{

    // template<SceneConcept SceneType>
    class View{

    public:
    
    // Init() NÃO é chamada aqui: durante a construção da base o tipo dinâmico
    // ainda é View, então a chamada seria desvirtualizada para View::Init (pura)
    // e nunca chegaria ao override. Quem inicializa é o setup da ViewThread
    // (DV-36), via m_view->Init(), com o objeto já completo.
    View(){}

    virtual glm::vec2 getDimensions() = 0;

    virtual bool Init() = 0;

    // [DV-36] O que a ViewThread, no core, precisa da janela (Pedro, 2026-11-29:
    // "No core, pela View"). Tudo roda na ViewThread, a thread que cria a
    // janela (D47).
    virtual void* getNativeWindow() = 0;   // [D70] handle nativo, publicado antes do ready
    virtual void Shutdown() = 0;           // destrói a janela e encerra o backend

    // O laço de eventos da janela. A entrada traduzida se acumula em `frame`; o
    // pedido de saída e o tamanho novo saem à parte.
    virtual void PollEvents(InputEvent& frame, bool& quit, std::optional<glm::ivec2>& resized) = 0;

    };

}