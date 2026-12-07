#pragma once

#include <memory>

#include <core/ui/elements/UIElements.h>
#include <CEF/ui/CEF_Filament_UIRendererThreaded.h>

// Filament macros collide with nlohmann/json internals; restored right after the include
#pragma push_macro("assert_invariant")
#pragma push_macro("UTILS_VERY_LIKELY")
#undef assert_invariant
#undef UTILS_VERY_LIKELY
#include <nlohmann/json.hpp>
#pragma pop_macro("UTILS_VERY_LIKELY")
#pragma pop_macro("assert_invariant")

namespace lite {

// [DV-46] A CEF_Filament_UIRendererThreaded é a UIThread, então ela é também a
// thread dona de cada elemento. A cópia leva os dados do elemento, e o
// applyChanges os aplica no original pela ponte JS. Numa cópia, os setters só
// guardam o dado (R19).

// Valores enviados ao React nos campos horizontalAlign/verticalAlign.
inline std::string toString(HorizontalAlign align) {
    switch (align) {
        case HorizontalAlign::Start:   return "start";
        case HorizontalAlign::Center:  return "center";
        case HorizontalAlign::End:     return "end";
        case HorizontalAlign::Stretch: return "stretch";
    }
    return "stretch";
}

inline std::string toString(VerticalAlign align) {
    switch (align) {
        case VerticalAlign::Start:   return "start";
        case VerticalAlign::Center:  return "center";
        case VerticalAlign::End:     return "end";
        case VerticalAlign::Stretch: return "stretch";
    }
    return "stretch";
}

// --- Panel ---
class CEF_UIPanelElement: public UIPanelElement<CEF_Filament_UIRendererThreaded> {
public:
    CEF_UIPanelElement(CEF_Filament_UIRendererThreaded* renderer, std::vector<float> columnWeights = {})
        : UIPanelElement(renderer, renderer, std::move(columnWeights)) {};
    virtual int drawContainer(int parentId, int line, int column, int lineSpan = 1, int columnSpan = 1,
        HorizontalAlign horizontalAlign = HorizontalAlign::Stretch, VerticalAlign verticalAlign = VerticalAlign::Stretch,
        std::optional<float> widthPercent = std::nullopt, std::optional<float> heightPercent = std::nullopt) override;
    virtual bool isFoccused() override;
    std::unique_ptr<EngineThreadBounded> copy() const override;
protected:
    CEF_UIPanelElement(const CEF_UIPanelElement& original, CopyTag tag): UIPanelElement(original, tag) {};
};

// --- Text ---
class CEF_UITextElement : public UITextElement<CEF_Filament_UIRendererThreaded> {
public:
    CEF_UITextElement(CEF_Filament_UIRendererThreaded* renderer): UITextElement(renderer, renderer) {};
    virtual bool isFoccused() override;
    virtual int draw(int parentId, int line, int column, int lineSpan = 1, int columnSpan = 1,
        HorizontalAlign horizontalAlign = HorizontalAlign::Stretch, VerticalAlign verticalAlign = VerticalAlign::Stretch,
        std::optional<float> widthPercent = std::nullopt, std::optional<float> heightPercent = std::nullopt) override;
    virtual bool setText(std::string text) override;
    virtual std::string getText() override;
    std::unique_ptr<EngineThreadBounded> copy() const override;
    void applyChanges(const EngineThreadBounded& src, const FlushAccess& access) override;
protected:
    CEF_UITextElement(const CEF_UITextElement& original, CopyTag tag): UITextElement(original, tag), m_text(original.m_text) {};
private:
    std::string m_text;   // [DV-46] o texto, para a cópia levar
};

// --- CheckBox ---
class CEF_UICheckBoxElement : public UICheckBoxElement<CEF_Filament_UIRendererThreaded> {
public:
    CEF_UICheckBoxElement(CEF_Filament_UIRendererThreaded* renderer): UICheckBoxElement(renderer, renderer) {};
    virtual bool isFoccused() override;
    virtual int draw(int parentId, int line, int column, int lineSpan = 1, int columnSpan = 1,
        HorizontalAlign horizontalAlign = HorizontalAlign::Stretch, VerticalAlign verticalAlign = VerticalAlign::Stretch,
        std::optional<float> widthPercent = std::nullopt, std::optional<float> heightPercent = std::nullopt) override;
    virtual bool isChecked() override;
    virtual bool setChecked(bool check) override;
    std::unique_ptr<EngineThreadBounded> copy() const override;
    void applyChanges(const EngineThreadBounded& src, const FlushAccess& access) override;
protected:
    CEF_UICheckBoxElement(const CEF_UICheckBoxElement& original, CopyTag tag): UICheckBoxElement(original, tag), m_checked(original.m_checked) {};
private:
    bool m_checked = false;
};

// --- ComboBox ---
class CEF_UIComboBoxInputElement : public UIComboBoxInputElement<CEF_Filament_UIRendererThreaded> {
public:
    CEF_UIComboBoxInputElement(CEF_Filament_UIRendererThreaded* renderer): UIComboBoxInputElement(renderer, renderer) {
        this->registerEvent("changeValue", [this](CEF_Filament_UIRendererThreaded*, int, std::string value) {
            this->setSelectedOption(value);
        });
    };
    virtual bool isFoccused() override;
    virtual int draw(int parentId, int line, int column, int lineSpan = 1, int columnSpan = 1,
        HorizontalAlign horizontalAlign = HorizontalAlign::Stretch, VerticalAlign verticalAlign = VerticalAlign::Stretch,
        std::optional<float> widthPercent = std::nullopt, std::optional<float> heightPercent = std::nullopt) override;
    virtual bool addOption(std::string key, std::string label) override;
    virtual std::string getSelectedOption() override;
    std::unique_ptr<EngineThreadBounded> copy() const override;
    void applyChanges(const EngineThreadBounded& src, const FlushAccess& access) override;
protected:
    // A cópia não registra o evento: ela não recebe nada do browser.
    CEF_UIComboBoxInputElement(const CEF_UIComboBoxInputElement& original, CopyTag tag)
        : UIComboBoxInputElement(original, tag), m_selectedKey(original.m_selectedKey), m_options(original.m_options) {};
    virtual bool updateInput(std::string key) override;
private:
    std::string m_selectedKey;
    std::vector<std::pair<std::string, std::string>> m_options;
};

// --- TextInput ---
class CEF_UITextInputElement : public UITextInputElement<CEF_Filament_UIRendererThreaded> {
public:
    CEF_UITextInputElement(CEF_Filament_UIRendererThreaded* renderer, std::string label): UITextInputElement(renderer, renderer, label) {
        this->registerEvent("changeValue", [this](CEF_Filament_UIRendererThreaded*, int, std::string value) {
            this->m_text = value;
            this->notifyChange(value);
        });
    };
    virtual bool isFoccused() override;
    virtual int draw(int parentId, int line, int column, int lineSpan = 1, int columnSpan = 1,
        HorizontalAlign horizontalAlign = HorizontalAlign::Stretch, VerticalAlign verticalAlign = VerticalAlign::Stretch,
        std::optional<float> widthPercent = std::nullopt, std::optional<float> heightPercent = std::nullopt) override;
    virtual std::string getText() override;
    std::unique_ptr<EngineThreadBounded> copy() const override;
    void applyChanges(const EngineThreadBounded& src, const FlushAccess& access) override;
protected:
    // A cópia não registra o evento: ela não recebe nada do browser.
    CEF_UITextInputElement(const CEF_UITextInputElement& original, CopyTag tag)
        : UITextInputElement(original, tag), m_text(original.m_text) {};
    virtual bool updateInput(std::string text) override;
private:
    std::string m_text;
};

// --- Button ---
class CEF_UIButtonElement : public UIButtonElement<CEF_Filament_UIRendererThreaded> {
public:
    CEF_UIButtonElement(CEF_Filament_UIRendererThreaded* renderer, const std::string& label = "Button")
        : UIButtonElement(renderer, renderer), m_label(label) {};
    virtual bool isFoccused() override;
    virtual int draw(int parentId, int line, int column, int lineSpan = 1, int columnSpan = 1,
        HorizontalAlign horizontalAlign = HorizontalAlign::Stretch, VerticalAlign verticalAlign = VerticalAlign::Stretch,
        std::optional<float> widthPercent = std::nullopt, std::optional<float> heightPercent = std::nullopt) override;
    std::unique_ptr<EngineThreadBounded> copy() const override;
    void applyChanges(const EngineThreadBounded& src, const FlushAccess& access) override;
protected:
    CEF_UIButtonElement(const CEF_UIButtonElement& original, CopyTag tag): UIButtonElement(original, tag), m_label(original.m_label) {};
private:
    std::string m_label;
};

// --- Tree ---
template<typename DataType>
class CEF_UITreeElement : public UITreeElement<CEF_Filament_UIRendererThreaded, DataType> {
public:
    using UITreeComponentNode = typename UITreeElement<CEF_Filament_UIRendererThreaded, DataType>::UITreeComponentNode;

    CEF_UITreeElement(CEF_Filament_UIRendererThreaded* renderer)
        : UITreeElement<CEF_Filament_UIRendererThreaded, DataType>(renderer, renderer) {};

    virtual bool isFoccused() override { return false; }

    virtual int draw(int parentId, int line, int column, int lineSpan = 1, int columnSpan = 1,
        HorizontalAlign horizontalAlign = HorizontalAlign::Stretch, VerticalAlign verticalAlign = VerticalAlign::Stretch,
        std::optional<float> widthPercent = std::nullopt, std::optional<float> heightPercent = std::nullopt) override {

        UIElement<CEF_Filament_UIRendererThreaded>::draw(parentId, line, column, lineSpan, columnSpan,
            horizontalAlign, verticalAlign, widthPercent, heightPercent);

        nlohmann::json j = {
            {"id", this->m_currentId},
            {"type", "tree"},
            {"parentId", parentId},
            {"line", line},
            {"column", column},
            {"lineSpan", lineSpan},
            {"columnSpan", columnSpan},
            {"horizontalAlign", toString(horizontalAlign)},
            {"verticalAlign", toString(verticalAlign)},
            {"widthPercent", widthPercent},
            {"heightPercent", heightPercent},
            {"nodes", nlohmann::json::array()}
        };

        this->m_uiRenderer->executeJavaScript("window.liteUI.addElement(" + j.dump() + ")");

        // Nos criados antes do draw() vao agora, de uma vez
        this->redrawTree();

        return this->m_currentId;
    }

    // Template: o corpo fica no header; no .cpp, o main.cpp não o enxerga (LNK2001).
    void applyChanges(const EngineThreadBounded& src, const FlushAccess& access) override {

    }

    std::unique_ptr<EngineThreadBounded> copy() const override {
        return std::unique_ptr<EngineThreadBounded>(new CEF_UITreeElement(*this, CopyTag{}));
    }

protected:

    CEF_UITreeElement(const CEF_UITreeElement& original, CopyTag tag)
        : UITreeElement<CEF_Filament_UIRendererThreaded, DataType>(original, tag) {};

    virtual void redrawTree() override {

        // Ainda sem id no CEF: os nos ficam guardados e o draw() os envia
        if (this->m_currentId == UIElement<CEF_Filament_UIRendererThreaded>::EMPTY_ELEMENT_ID) return;

        // So id, label e children vao para o React; data fica no C++
        auto toJson = [](auto& self, const std::vector<UITreeComponentNode>& nodes) -> nlohmann::json {
            nlohmann::json nodesArr = nlohmann::json::array();
            for (const UITreeComponentNode& node : nodes) {
                nlohmann::json nodeJson = {
                    {"id", node.id},
                    {"label", node.label},
                    {"children", self(self, node.children)}
                };
                nodesArr.push_back(nodeJson);
            }
            return nodesArr;
        };

        nlohmann::json j = {{"nodes", toJson(toJson, this->m_nodes)}};
        this->m_uiRenderer->executeJavaScript(
            "window.liteUI.updateElement(" + std::to_string(this->m_currentId) + "," + j.dump() + ")");
    }
};

// --- List ---
template<UIElementConcept ChildElementType>
class CEF_UIListElement : public UIListElement<CEF_Filament_UIRendererThreaded, ChildElementType> {
public:

    CEF_UIListElement(CEF_Filament_UIRendererThreaded* renderer, int columns)
        : UIListElement<CEF_Filament_UIRendererThreaded, ChildElementType>(renderer, renderer, columns) {};

    virtual bool isFoccused() override { return false; }

    virtual int draw(int parentId, int line, int column, int lineSpan = 1, int columnSpan = 1,
        HorizontalAlign horizontalAlign = HorizontalAlign::Stretch, VerticalAlign verticalAlign = VerticalAlign::Stretch,
        std::optional<float> widthPercent = std::nullopt, std::optional<float> heightPercent = std::nullopt) override {

        UIElement<CEF_Filament_UIRendererThreaded>::draw(parentId, line, column, lineSpan, columnSpan,
            horizontalAlign, verticalAlign, widthPercent, heightPercent);

        nlohmann::json j = {
            {"id", this->m_currentId},
            {"type", "list"},
            {"parentId", parentId},
            {"line", line},
            {"column", column},
            {"lineSpan", lineSpan},
            {"columnSpan", columnSpan},
            {"horizontalAlign", toString(horizontalAlign)},
            {"verticalAlign", toString(verticalAlign)},
            {"widthPercent", widthPercent},
            {"heightPercent", heightPercent},
            {"columns", this->m_columns},
            {"items", nlohmann::json::array()}
        };

        this->m_uiRenderer->executeJavaScript("window.liteUI.addElement(" + j.dump() + ")");

        // Itens adicionados antes do draw() se desenham agora, e a ordem vai de uma vez
        this->drawItems();
        this->redrawList();

        return this->m_currentId;
    }

    // Template: o corpo fica no header; no .cpp, o main.cpp não o enxerga (LNK2001).
    void applyChanges(const EngineThreadBounded& src, const FlushAccess& access) override {

    }

    std::unique_ptr<EngineThreadBounded> copy() const override {
        return std::unique_ptr<EngineThreadBounded>(new CEF_UIListElement(*this, CopyTag{}));
    }

protected:

    CEF_UIListElement(const CEF_UIListElement& original, CopyTag tag)
        : UIListElement<CEF_Filament_UIRendererThreaded, ChildElementType>(original, tag) {};

    virtual void redrawList() override {

        // Ainda sem id no CEF: o draw() envia a ordem
        if (this->m_currentId == UIElement<CEF_Filament_UIRendererThreaded>::EMPTY_ELEMENT_ID) return;

        // So os ids, na ordem: o React posiciona os filhos na grade por ela
        nlohmann::json items = nlohmann::json::array();
        for (const std::unique_ptr<ChildElementType>& item : this->m_items) {
            items.push_back(item->getId());
        }

        nlohmann::json j = {{"items", items}};
        this->m_uiRenderer->executeJavaScript(
            "window.liteUI.updateElement(" + std::to_string(this->m_currentId) + "," + j.dump() + ")");
    }
};

} // namespace lite
