#pragma once

#include <core/input/InputEvent.h>
#include <core/threading/EventType.h>

namespace lite {

// [DECISAO D42, §3.12; DV-38] A entrada inteira do frame, do bind bruto: o que
// a main montava para o sendInputEvent da UI.
struct RawInputEvent : EventType {
    InputEvent input;
};

} // namespace lite
