#pragma once

namespace lite {

// [DECISAO D42] Base polimórfica dos eventos (input; futuramente física).
// Vazia: os dados ficam nas filhas. Circula entre threads como
// std::shared_ptr<const EventType>: imutável e compartilhável sem cópia.
struct EventType {
    virtual ~EventType() = default;
};

} // namespace lite
