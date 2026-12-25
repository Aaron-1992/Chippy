#pragma once

#include "../core/Types.h"
#include <string>
#include <vector>

namespace chippy {

struct Sf2LoadResult {
    int samplesLoaded = 0;
    int samplesSkippedAramLimit = 0;
    uint32_t aramBytesUsed = 0;
    uint32_t aramBytesLimit = 65536;
};

class Sf2Loader {
public:
    // Encodes mono 16-bit PCM into real SNES BRR format (9 bytes per 16 samples)
    static std::vector<uint8_t> encodeBRR(const std::vector<int16_t>& pcm, bool loop);

    // Decodes real SNES BRR blocks back into 16-bit PCM (applying hardware range & filters)
    static std::vector<int16_t> decodeBRR(const std::vector<uint8_t>& brr);

    // Loads samples from a RIFF .sf2 SoundFont into song.instruments while enforcing the 64KB ARAM limit.
    static bool loadSoundFontIntoSong(const std::string& path, Song& song, Sf2LoadResult& result, std::string& errOut);
};

} // namespace chippy
