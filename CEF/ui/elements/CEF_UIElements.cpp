#include <CEF/ui/elements/CEF_UIElements.h>

#undef assert_invariant
#undef UTILS_VERY_LIKELY
#include <nlohmann/json.hpp>

using json = nlohmann::json;

namespace lite {

// ==================== Panel ====================
int CEF_UIPanelElement::drawContainer(int parentId, int line, int column, int lineSpan, int columnSpan,
    HorizontalAlign horizontalAlign, VerticalAlign verticalAlign,
    std::optional<float> widthPercent, std::optional<float> heightPercent) {

    UIElement::draw(parentId, line, column, lineSpan, columnSpan,
        horizontalAlign, verticalAlign, widthPercent, heightPercent);

    json j = {
        {"id", this->m_currentId},
        {"type", "panel"},
        {"parentId", parentId},
        {"line", line},
        {"column", column},
        {"lineSpan", lineSpan},
        {"columnSpan", columnSpan},
        {"horizontalAlign", toString(horizontalAlign)},
        {"verticalAlign", toString(verticalAlign)},
        {"widthPercent", widthPercent},
        {"heightPercent", heightPercent},
        {"columnWeights", this->m_columnWeights}
    };

    this->m_uiRenderer->executeJavaScript("window.liteUI.addElement(" + j.dump() + ")");
    return this->m_currentId;
}

// [D58; DV-55] Os acessores de estado dos elementos verificam o acesso em Debug
// (LITE_CHECK_ACCESS): afinidade (a UIThread) e deleção.
bool CEF_UIPanelElement::isFoccused() { LITE_CHECK_ACCESS(); return false; }

std::unique_ptr<EngineThreadBounded> CEF_UIPanelElement::copy() const {
    // [DV-46] Cópia mínima, sem os filhos; o painel não tem o que aplicar.
    return std::unique_ptr<EngineThreadBounded>(new CEF_UIPanelElement(*this, CopyTag{}));
}

// ==================== Text ====================
int CEF_UITextElement::draw(int parentId, int line, int column, int lineSpan, int columnSpan,
    HorizontalAlign horizontalAlign, VerticalAlign verticalAlign,
    std::optional<float> widthPercent, std::optional<float> heightPercent) {

    UIElement::draw(parentId, line, column, lineSpan, columnSpan,
        horizontalAlign, verticalAlign, widthPercent, heightPercent);

    json j = {
        {"id", this->m_currentId},
        {"type", "text"},
        {"parentId", parentId},
        {"line", line},
        {"column", column},
        {"lineSpan", lineSpan},
        {"columnSpan", columnSpan},
        {"horizontalAlign", toString(horizontalAlign)},
        {"verticalAlign", toString(verticalAlign)},
        {"widthPercent", widthPercent},
        {"heightPercent", heightPercent},
        {"text", m_text}
    };

    this->m_uiRenderer->executeJavaScript("window.liteUI.addElement(" + j.dump() + ")");
    return this->m_currentId;
}

bool CEF_UITextElement::setText(std::string text) {
    LITE_CHECK_ACCESS();
    m_text = text;
    // [DV-46, R19] Na cópia, só o dado; o applyChanges do original chama a ponte.
    if (isCopy()) return true;

    json j = {{"text", text}};
    this->m_uiRenderer->executeJavaScriptThrottled(
        "window.liteUI.updateElement(" + std::to_string(this->m_currentId) + "," + j.dump() + ")", 30);
    return true;
}

std::string CEF_UITextElement::getText() { LITE_CHECK_ACCESS(); return m_text; }
bool CEF_UITextElement::isFoccused() { LITE_CHECK_ACCESS(); return false; }

std::unique_ptr<EngineThreadBounded> CEF_UITextElement::copy() const {
    return std::unique_ptr<EngineThreadBounded>(new CEF_UITextElement(*this, CopyTag{}));
}

void CEF_UITextElement::applyChanges(const EngineThreadBounded& src, const FlushAccess&) {
    // [DV-46] O texto da cópia vai para o browser pela ponte.
    const auto& changed = static_cast<const CEF_UITextElement&>(src);
    if (m_text != changed.m_text) setText(changed.m_text);
}

// ==================== CheckBox ====================
int CEF_UICheckBoxElement::draw(int parentId, int line, int column, int lineSpan, int columnSpan,
    HorizontalAlign horizontalAlign, VerticalAlign verticalAlign,
    std::optional<float> widthPercent, std::optional<float> heightPercent) {

    UIElement::draw(parentId, line, column, lineSpan, columnSpan,
        horizontalAlign, verticalAlign, widthPercent, heightPercent);

    json j = {
        {"id", this->m_currentId},
        {"type", "checkbox"},
        {"parentId", parentId},
        {"line", line},
        {"column", column},
        {"lineSpan", lineSpan},
        {"columnSpan", columnSpan},
        {"horizontalAlign", toString(horizontalAlign)},
        {"verticalAlign", toString(verticalAlign)},
        {"widthPercent", widthPercent},
        {"heightPercent", heightPercent},
        {"checked", false}
    };

    this->m_uiRenderer->executeJavaScript("window.liteUI.addElement(" + j.dump() + ")");
    return this->m_currentId;
}

bool CEF_UICheckBoxElement::isChecked() { LITE_CHECK_ACCESS(); return m_checked; }

bool CEF_UICheckBoxElement::setChecked(bool check) {
    LITE_CHECK_ACCESS();
    m_checked = check;
    // [DV-46, R19] Na cópia, só o dado; o applyChanges do original chama a ponte.
    if (isCopy()) return true;

    json j = {{"checked", check}};
    this->m_uiRenderer->executeJavaScript(
        "window.liteUI.updateElement(" + std::to_string(this->m_currentId) + "," + j.dump() + ")");
    return true;
}

bool CEF_UICheckBoxElement::isFoccused() { LITE_CHECK_ACCESS(); return false; }

std::unique_ptr<EngineThreadBounded> CEF_UICheckBoxElement::copy() const {
    return std::unique_ptr<EngineThreadBounded>(new CEF_UICheckBoxElement(*this, CopyTag{}));
}

void CEF_UICheckBoxElement::applyChanges(const EngineThreadBounded& src, const FlushAccess&) {
    // [DV-46] O marcado da cópia vai para o browser pela ponte.
    const auto& changed = static_cast<const CEF_UICheckBoxElement&>(src);
    if (m_checked != changed.m_checked) setChecked(changed.m_checked);
}

// ==================== ComboBox ====================
int CEF_UIComboBoxInputElement::draw(int parentId, int line, int column, int lineSpan, int columnSpan,
    HorizontalAlign horizontalAlign, VerticalAlign verticalAlign,
    std::optional<float> widthPercent, std::optional<float> heightPercent) {

    UIElement::draw(parentId, line, column, lineSpan, columnSpan,
        horizontalAlign, verticalAlign, widthPercent, heightPercent);

    json j = {
        {"id", this->m_currentId},
        {"type", "combobox"},
        {"parentId", parentId},
        {"line", line},
        {"column", column},
        {"lineSpan", lineSpan},
        {"columnSpan", columnSpan},
        {"horizontalAlign", toString(horizontalAlign)},
        {"verticalAlign", toString(verticalAlign)},
        {"widthPercent", widthPercent},
        {"heightPercent", heightPercent},
        {"options", json::array()},
        {"selectedOption", ""}
    };

    this->m_uiRenderer->executeJavaScript("window.liteUI.addElement(" + j.dump() + ")");
    return this->m_currentId;
}

bool CEF_UIComboBoxInputElement::addOption(std::string key, std::string label) {
    LITE_CHECK_ACCESS();
    m_options.push_back({key, label});
    // [DV-46, R19] Na cópia, só o dado; o applyChanges do original chama a ponte.
    if (isCopy()) return true;

    json optionsArr = json::array();
    for (const auto& opt : m_options) {
        optionsArr.push_back({{"key", opt.first}, {"label", opt.second}});
    }

    json j = {{"options", optionsArr}};
    this->m_uiRenderer->executeJavaScript(
        "window.liteUI.updateElement(" + std::to_string(this->m_currentId) + "," + j.dump() + ")");
    return true;
}

std::string CEF_UIComboBoxInputElement::getSelectedOption() {
    LITE_CHECK_ACCESS();
    return m_selectedKey;
}

bool CEF_UIComboBoxInputElement::updateInput(std::string key) {
    LITE_CHECK_ACCESS();
    m_selectedKey = key;
    // [DV-46, R19] Na cópia, só o dado; o applyChanges do original chama a ponte.
    if (isCopy()) return true;

    json j = {{"selectedOption", key}};
    this->m_uiRenderer->executeJavaScript(
        "window.liteUI.updateElement(" + std::to_string(this->m_currentId) + "," + j.dump() + ")");
    return true;
}

bool CEF_UIComboBoxInputElement::isFoccused() { LITE_CHECK_ACCESS(); return false; }

std::unique_ptr<EngineThreadBounded> CEF_UIComboBoxInputElement::copy() const {
    return std::unique_ptr<EngineThreadBounded>(new CEF_UIComboBoxInputElement(*this, CopyTag{}));
}

void CEF_UIComboBoxInputElement::applyChanges(const EngineThreadBounded& src, const FlushAccess&) {
    // [DV-46] As opções e a seleção da cópia vão para o browser pela ponte.
    const auto& changed = static_cast<const CEF_UIComboBoxInputElement&>(src);

    if (m_options != changed.m_options) {
        m_options = changed.m_options;

        json optionsArr = json::array();
        for (const auto& opt : m_options) {
            optionsArr.push_back({{"key", opt.first}, {"label", opt.second}});
        }

        json j = {{"options", optionsArr}};
        this->m_uiRenderer->executeJavaScript(
            "window.liteUI.updateElement(" + std::to_string(this->m_currentId) + "," + j.dump() + ")");
    }

    // Como uma seleção feita aqui: atualiza o browser e avisa os interessados.
    if (m_selectedKey != changed.m_selectedKey) setSelectedOption(changed.m_selectedKey);
}

// ==================== TextInput ====================
int CEF_UITextInputElement::draw(int parentId, int line, int column, int lineSpan, int columnSpan,
    HorizontalAlign horizontalAlign, VerticalAlign verticalAlign,
    std::optional<float> widthPercent, std::optional<float> heightPercent) {

    UIElement::draw(parentId, line, column, lineSpan, columnSpan,
        horizontalAlign, verticalAlign, widthPercent, heightPercent);

    json j = {
        {"id", this->m_currentId},
        {"type", "textInput"},
        {"parentId", parentId},
        {"line", line},
        {"column", column},
        {"lineSpan", lineSpan},
        {"columnSpan", columnSpan},
        {"horizontalAlign", toString(horizontalAlign)},
        {"verticalAlign", toString(verticalAlign)},
        {"widthPercent", widthPercent},
        {"heightPercent", heightPercent},
        {"label", this->m_label},
        {"text", ""}
    };

    this->m_uiRenderer->executeJavaScript("window.liteUI.addElement(" + j.dump() + ")");
    return this->m_currentId;
}

std::string CEF_UITextInputElement::getText() { LITE_CHECK_ACCESS(); return m_text; }

bool CEF_UITextInputElement::updateInput(std::string text) {
    LITE_CHECK_ACCESS();
    m_text = text;
    // [DV-46, R19] Na cópia, só o dado; o applyChanges do original chama a ponte.
    if (isCopy()) return true;

    json j = {{"text", text}};
    this->m_uiRenderer->executeJavaScript(
        "window.liteUI.updateElement(" + std::to_string(this->m_currentId) + "," + j.dump() + ")");
    return true;
}

bool CEF_UITextInputElement::isFoccused() { LITE_CHECK_ACCESS(); return false; }

std::unique_ptr<EngineThreadBounded> CEF_UITextInputElement::copy() const {
    return std::unique_ptr<EngineThreadBounded>(new CEF_UITextInputElement(*this, CopyTag{}));
}

void CEF_UITextInputElement::applyChanges(const EngineThreadBounded& src, const FlushAccess&) {
    // [DV-46] O texto da cópia vai para o browser pela ponte e avisa os
    // interessados, como um setText feito aqui.
    const auto& changed = static_cast<const CEF_UITextInputElement&>(src);
    if (m_text != changed.m_text) setText(changed.m_text);
}

// ==================== Button ====================
int CEF_UIButtonElement::draw(int parentId, int line, int column, int lineSpan, int columnSpan,
    HorizontalAlign horizontalAlign, VerticalAlign verticalAlign,
    std::optional<float> widthPercent, std::optional<float> heightPercent) {

    UIElement::draw(parentId, line, column, lineSpan, columnSpan,
        horizontalAlign, verticalAlign, widthPercent, heightPercent);

    json j = {
        {"id", this->m_currentId},
        {"type", "button"},
        {"parentId", parentId},
        {"line", line},
        {"column", column},
        {"lineSpan", lineSpan},
        {"columnSpan", columnSpan},
        {"horizontalAlign", toString(horizontalAlign)},
        {"verticalAlign", toString(verticalAlign)},
        {"widthPercent", widthPercent},
        {"heightPercent", heightPercent},
        {"label", m_label}
    };

    this->m_uiRenderer->executeJavaScript("window.liteUI.addElement(" + j.dump() + ")");
    return this->m_currentId;
}

bool CEF_UIButtonElement::isFoccused() { LITE_CHECK_ACCESS(); return false; }

std::unique_ptr<EngineThreadBounded> CEF_UIButtonElement::copy() const {
    return std::unique_ptr<EngineThreadBounded>(new CEF_UIButtonElement(*this, CopyTag{}));
}

void CEF_UIButtonElement::applyChanges(const EngineThreadBounded& src, const FlushAccess&) {
    // [DV-46] O rótulo da cópia vai para o browser pela ponte.
    const auto& changed = static_cast<const CEF_UIButtonElement&>(src);
    if (m_label == changed.m_label) return;

    m_label = changed.m_label;
    json j = {{"label", m_label}};
    this->m_uiRenderer->executeJavaScript(
        "window.liteUI.updateElement(" + std::to_string(this->m_currentId) + "," + j.dump() + ")");
}

} // namespace lite
