#pragma once

#include <memory>

#include <core/ui/elements/UIElements.h>
#include <CEF/ui/CEF_Filament_UIRendererThreaded.h>

namespace lite {

// [DV-46] A CEF_Filament_UIRendererThreaded é a UIThread, então ela é também a
// thread dona de cada elemento. A cópia leva os dados do elemento, e o
// applyChanges os aplica no original pela ponte JS. Numa cópia, os setters só
// guardam o dado (R19).

// --- Panel ---
class CEF_UIPanelElement: public UIPanelElement<CEF_Filament_UIRendererThreaded> {
public:
    CEF_UIPanelElement(CEF_Filament_UIRendererThreaded* renderer): UIPanelElement(renderer, renderer) {};
    virtual int drawContainer(int parentId, int line, int column, int lineSpan = 1, int columnSpan = 1) override;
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
    virtual int draw(int parentId, int line, int column, int lineSpan = 1, int columnSpan = 1) override;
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
    virtual int draw(int parentId, int line, int column, int lineSpan = 1, int columnSpan = 1) override;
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
    virtual int draw(int parentId, int line, int column, int lineSpan = 1, int columnSpan = 1) override;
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
    virtual int draw(int parentId, int line, int column, int lineSpan = 1, int columnSpan = 1) override;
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
    virtual int draw(int parentId, int line, int column, int lineSpan = 1, int columnSpan = 1) override;
    std::unique_ptr<EngineThreadBounded> copy() const override;
    void applyChanges(const EngineThreadBounded& src, const FlushAccess& access) override;
protected:
    CEF_UIButtonElement(const CEF_UIButtonElement& original, CopyTag tag): UIButtonElement(original, tag), m_label(original.m_label) {};
private:
    std::string m_label;
};

} // namespace lite
