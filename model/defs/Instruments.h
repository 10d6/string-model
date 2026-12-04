// The instruments behind the Instrument switch, in its order (released:
// append only).
#pragma once

#include "Bass.h"
#include "Cello.h"
#include "Viola.h"
#include "Violin.h"

namespace sm {

constexpr int kInstrumentCount = 4;

inline const InstrumentDef& instrumentDef(int i) {
  return i == 1 ? cello() : i == 2 ? viola() : i == 3 ? bass() : violin();
}

}  // namespace sm
