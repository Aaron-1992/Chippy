#pragma once

#include "../core/ChipEngine.h"
#include <string>

namespace chippy {

class WavWriter {
public:
    static bool exportSongToWav(Song& song, const std::string& path, int durationSeconds, int sampleRate, std::string& errOut);
};

} // namespace chippy
