#pragma once

#include <cstdint>
#include <memory>
#include <unordered_map>
#include <vector>

#include <core/input/InputBinding.h>
#include <core/input/InputEnums.h>
#include <core/threading/EngineThreadBounded.h>

namespace lite {

// [DECISAO D48, §3.12; DV-38] Um conjunto de binds com prioridade e consumo,
// numa pilha (Chain of Responsibility) da ViewThread, que o possui. O contexto
// possui os seus bindings e a tabela de busca (entrada, modificadores) →
// bindings, refeita no applyChanges. Nesta refatoração nenhum contexto consome:
// os eventos vão para a UI e para a cena, como hoje.
class InputContext : public EngineThreadBounded {
public:
    // Original.
    InputContext(EngineThread* owner, int priority);

    // [D58; DV-55] Os acessores verificam o acesso em Debug (LITE_CHECK_ACCESS).
    int getPriority() const { LITE_CHECK_ACCESS(); return m_priority; }
    void setPriority(int priority) { LITE_CHECK_ACCESS(); m_priority = priority; }
    bool consumes() const { LITE_CHECK_ACCESS(); return m_consumes; }
    void setConsumes(bool consumes) { LITE_CHECK_ACCESS(); m_consumes = consumes; }

    // Só na dona (as tarefas de setup da ViewThread).
    void addBinding(std::unique_ptr<InputBinding> binding);
    bool removeBinding(int id);   // [D69] a deleção da ViewThread

    // A busca do laço: acrescenta em `out` os bindings da entrada cujos
    // modificadores estão em `heldModifiers`.
    void findBindings(INPUT_KEYS key, uint8_t heldModifiers, std::vector<InputBinding*>& out) const;
    void findBindings(INPUT_ANALOGS axis, uint8_t heldModifiers, std::vector<InputBinding*>& out) const;
    const std::vector<InputBinding*>& getRawBindings() const { LITE_CHECK_ACCESS(); return m_rawBindings; }

    // A cópia leva as cópias dos bindings.
    std::unique_ptr<EngineThreadBounded> copy() const override;
    // [D50] Só o local (prioridade e consumo); os bindings são objetos próprios.
    void applyChanges(const EngineThreadBounded& src, const FlushAccess&) override;

protected:
    InputContext(const InputContext& original, CopyTag tag);

private:
    friend class InputBinding;   // o applyChanges do binding refaz a tabela

    void rebuildLookup();
    static uint32_t lookupKey(uint16_t input, uint8_t modifiers);

    int m_priority = 0;
    bool m_consumes = false;
    std::vector<std::unique_ptr<InputBinding>> m_bindings;

    // [§3.12] A tabela de busca (entrada, modificadores) → bindings.
    std::unordered_map<uint32_t, std::vector<InputBinding*>> m_keyLookup;
    std::unordered_map<uint32_t, std::vector<InputBinding*>> m_axisLookup;
    std::vector<InputBinding*> m_rawBindings;
};

} // namespace lite
