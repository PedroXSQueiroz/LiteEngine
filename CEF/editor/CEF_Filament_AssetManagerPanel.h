#pragma once

#include <memory>
#include <string>

#include <editor/UI/UI_Editor_AssetManagerPanel.h>
#include <CEF/ui/elements/CEF_UIElements.h>

namespace lite {

// Implementações CEF do painel de assets do editor. Só fornecem as peças
// concretas (painel, textos, lista); a montagem fica nas classes do editor.

// --- Item da lista de assets ---
class CEF_Filament_AssetManagerPanel_ListItem
    : public UI_Editor_AssetManagerPanel_ListItem<CEF_Filament_UIRendererThreaded> {
public:

    CEF_Filament_AssetManagerPanel_ListItem(
        EngineThread* owner,
        CEF_Filament_UIRendererThreaded* renderer,
        std::string name,
        std::string path,
        std::string type
    )
        : UI_Editor_AssetManagerPanel_ListItem<CEF_Filament_UIRendererThreaded>(owner, renderer, name, path, type) {};

    virtual bool isFoccused() override { return false; }

    std::unique_ptr<EngineThreadBounded> copy() const override {
        return std::unique_ptr<EngineThreadBounded>(new CEF_Filament_AssetManagerPanel_ListItem(*this, CopyTag{}));
    }

protected:

    CEF_Filament_AssetManagerPanel_ListItem(const CEF_Filament_AssetManagerPanel_ListItem& original, CopyTag tag)
        : UI_Editor_AssetManagerPanel_ListItem<CEF_Filament_UIRendererThreaded>(original, tag) {};

    virtual UIPanelElement<CEF_Filament_UIRendererThreaded>* getRootPanel(CEF_Filament_UIRendererThreaded* renderer) override {
        return new CEF_UIPanelElement(renderer);
    }

    virtual UITextElement<CEF_Filament_UIRendererThreaded>* getTextElement(CEF_Filament_UIRendererThreaded* renderer) override {
        return new CEF_UITextElement(renderer);
    }
};

// --- Painel de assets ---
class CEF_Filament_AssetManagerPanel
    : public UI_Editor_AssetManagerPanel<CEF_Filament_UIRendererThreaded> {
public:

    // Como nos demais elementos CEF, o renderer é também a thread dona.
    CEF_Filament_AssetManagerPanel(CEF_Filament_UIRendererThreaded* renderer)
        : UI_Editor_AssetManagerPanel<CEF_Filament_UIRendererThreaded>(renderer, renderer) {};

    virtual bool isFoccused() override { return false; }

    std::unique_ptr<EngineThreadBounded> copy() const override {
        return std::unique_ptr<EngineThreadBounded>(new CEF_Filament_AssetManagerPanel(*this, CopyTag{}));
    }

protected:

    CEF_Filament_AssetManagerPanel(const CEF_Filament_AssetManagerPanel& original, CopyTag tag)
        : UI_Editor_AssetManagerPanel<CEF_Filament_UIRendererThreaded>(original, tag) {};

    virtual UIPanelElement<CEF_Filament_UIRendererThreaded>* getRootPanel(CEF_Filament_UIRendererThreaded* renderer) override {
        return new CEF_UIPanelElement(renderer);
    }

    virtual UITextElement<CEF_Filament_UIRendererThreaded>* getTitleElement(CEF_Filament_UIRendererThreaded* renderer) override {
        return new CEF_UITextElement(renderer);
    }

    // Uma coluna: a grade é só visual, os itens são uma lista simples.
    virtual UIListElement<CEF_Filament_UIRendererThreaded, UI_Editor_AssetManagerPanel_ListItem<CEF_Filament_UIRendererThreaded>>*
    getList(CEF_Filament_UIRendererThreaded* renderer) override {
        return new CEF_UIListElement<UI_Editor_AssetManagerPanel_ListItem<CEF_Filament_UIRendererThreaded>>(renderer, 3);
    }

    virtual UIButtonElement<CEF_Filament_UIRendererThreaded>* getButton(CEF_Filament_UIRendererThreaded* renderer, std::string label) override {
        return new CEF_UIButtonElement(renderer, label);
    }

    virtual UI_Editor_AssetManagerPanel_ListItem<CEF_Filament_UIRendererThreaded>* createListItem(
        EngineThread* owner,
        CEF_Filament_UIRendererThreaded* renderer,
        std::string name,
        std::string path,
        std::string type
    ) override {
        return new CEF_Filament_AssetManagerPanel_ListItem(owner, renderer, name, path, type);
    }
};

} // namespace lite
