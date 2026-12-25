#pragma once

#include "../core/Types.h"
#include <string>

namespace chippy {

struct MidiImportOptions {
    ConsoleType console = ConsoleType::NES;
    uint32_t addons = ADDON_NONE;
    int rowsPerBeat = 4;
    int rowsPerPattern = 64;
};

class MidiParser {
public:
    static bool importMidi(const std::string& path, const MidiImportOptions& opts, Song& outSong, std::string& errOut);
    static Instrument createChiptuneInstrumentForGM(uint8_t gmProgram, bool isDrum, ConsoleType console);
    static const char* gmProgramName(uint8_t program);
};

} // namespace chippy
