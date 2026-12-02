// The instruments behind the Instrument switch, in its order (released:
// append only).
#pragma once

#include "Cello.h"
#include "Viola.h"
#include "Violin.h"

namespace sm {

constexpr int kInstrumentCount = 3;

inline const InstrumentDef& instrumentDef(int i) { return i == 1 ? cello() : i == 2 ? viola() : violin(); }

}  // namespace sm
