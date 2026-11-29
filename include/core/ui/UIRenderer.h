#pragma once

#include <map>

#include <core/input/InputEvent.h>
#include <core/ui/elements/UIElementHandler.h>

namespace lite{
    
    template<typename R>
    class UIRenderer{
    
    public:

        using RendererType = R;

        UIRenderer() {};

        // [DV-45] O start é o launch da UI (não espera o ui_ready), e o stop é
        // a descida (D54).
        virtual bool start() = 0;

        virtual bool stop() = 0;

        // [D44] O upload e o desenho da UI saíram daqui: são do UISurface, do
        // renderer.

        virtual void sendInputEvent(const InputEvent& event) {}

        int nextElementId() { return m_nextElementId++; }

        void registerElement(int id, UIElementHandler handler) {
            this->m_uiElements.emplace(id, handler);
        }

        UIElementHandler getElement(int id) { return this->m_uiElements.at(id); }

    protected:

        int m_nextElementId = 1;

        std::map<int, UIElementHandler> m_uiElements;

    };

}
