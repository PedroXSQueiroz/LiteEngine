#pragma once

#include <memory>
#include <set>

#include <core/threading/EngineThreadBounded.h>

namespace lite {

// [DECISAO D46] Ids destacados (a seleção que o wireframe desenha), no lugar do
// postCommand do wireframe. O original é do renderer (criado na tarefa de setup
// dele); a SceneThread altera uma cópia e comita (§3.9). No renderer, o
// FilamentWireframeSystem reage aos ids (§3.13).
class HighlightSet : public EngineThreadBounded {
public:
    explicit HighlightSet(EngineThread* owner) : EngineThreadBounded(owner) {}

    // [D58; DV-55] Os acessores verificam o acesso em Debug (LITE_CHECK_ACCESS).
    const std::set<int>& getIds() const { LITE_CHECK_ACCESS(); return m_ids; }
    void setIds(std::set<int> ids) { LITE_CHECK_ACCESS(); m_ids = std::move(ids); }   // na cópia: transitório até o commit

    // [D15] Copia os ids.
    std::unique_ptr<EngineThreadBounded> copy() const override {
        return std::unique_ptr<EngineThreadBounded>(new HighlightSet(*this, CopyTag{}));
    }

    // [D37] Compara antes de aplicar.
    void applyChanges(const EngineThreadBounded& src, const FlushAccess&) override {
        const auto& changed = static_cast<const HighlightSet&>(src);
        if (m_ids != changed.m_ids) {
            m_ids = changed.m_ids;
        }
    }

protected:
    HighlightSet(const HighlightSet& original, CopyTag tag)
        : EngineThreadBounded(original, tag)
        , m_ids(original.m_ids) {}

private:
    std::set<int> m_ids;
};

} // namespace lite
