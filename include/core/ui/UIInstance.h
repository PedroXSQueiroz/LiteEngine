#pragma once

#include <vector>
#include <set>
#include <map>
#include <memory>

#include <core/concepts/UIRendererConcept.h>
#include <core/ui/elements/UIElements.h>

namespace lite {

    template<UIRendererConcept URI>
    class UIInstance {
    public:
        explicit UIInstance(URI* uiRenderer)
            : m_uiRenderer(uiRenderer) {}

        URI* getRenderer() { return m_uiRenderer; }

        virtual UIPanelElement<URI>* createRoot() = 0;

        int nextElementId() { return m_uiRenderer->nextElementId(); }

        // [DV-45] O start da UI virou o launch, que é da main (§3.3, passo 7).
        // Aqui só se monta a raiz, já dentro da tarefa de setup do ui_ready (D65).
        UIPanelElement<URI>* start(){

            // Só cria a raiz: o draw fica com quem monta a UI, depois de adicionar
            // os filhos (cada draw gera um id novo, e dois draws davam duas raízes).
            m_root.reset(this->createRoot());
            return m_root.get();
        }

        UIElement<URI>* getElementById(int id){

            if(this->elements.contains(id))
            {
                return this->elements.at(id);
            }

            return nullptr;
        }

        void registerComponent(UIElement<URI>* element)
        {
            this->elements.emplace(element->getId(), element);
        }

    protected:

        URI* m_uiRenderer;

        int rootElementId;

        // [DV-46] A raiz, possuída pelo UIInstance; os painéis possuem os filhos.
        std::unique_ptr<UIPanelElement<URI>> m_root;

        std::map<int, UIElement<URI>*> elements;
    };

}
