#pragma once

#include "../core/Types.h"
#include <string>

namespace chippy {

class GameMusicImporter {
public:
    static bool importAuto(const std::string& path, Song& outSong, std::string& errOut);
    static bool importNSF(const std::string& path, Song& outSong, std::string& errOut);
    static bool importSPC(const std::string& path, Song& outSong, std::string& errOut);
    static bool importVGM(const std::string& path, Song& outSong, std::string& errOut);
    static bool importHES(const std::string& path, Song& outSong, std::string& errOut);
};

} // namespace chippy
