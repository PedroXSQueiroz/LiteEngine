#pragma once

#include <SDL.h>

#include <core/input/InputEvent.h>

namespace lite {

// [DECISAO §3.12; DV-36] Na entrada, o único lugar com tipos do SDL: traduz
// eventos SDL para INPUT_KEYS, INPUT_KEY_STATES e INPUT_ANALOGS, como o laço
// da main fazia. Absorve o sdlKeyToInputKey da main (a cópia de lá sai na Fase
// 7, com o laço antigo). Chamado pelo SDLFilamentView::PollEvents, na
// ViewThread.
class SdlInputTranslator {
public:
    // Acumula o evento no frame: posição do mouse, botões e teclas. Numa tecla
    // que muda mais de uma vez no frame, vale o último estado, como na main.
    static void translate(const SDL_Event& event, InputEvent& frame);

private:
    static INPUT_KEYS sdlKeyToInputKey(SDL_Keycode sym);
};

} // namespace lite
