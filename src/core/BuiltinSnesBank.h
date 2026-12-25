#pragma once

#include "Types.h"

namespace chippy {

// Populates song.instruments with an authentic built-in SNES sample bank,
// compressed to real 4-bit BRR format and strictly budgeted inside 64KB ARAM.
void loadBuiltinSnesBank(Song& song);

} // namespace chippy
