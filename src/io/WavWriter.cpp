#include "WavWriter.h"
#include <fstream>
#include <vector>
#include <cstring>

namespace chippy {

static void wrLE16(std::ofstream& f, uint16_t v) {
    char b[2] = { static_cast<char>(v & 0xFF), static_cast<char>((v >> 8) & 0xFF) };
    f.write(b, 2);
}
static void wrLE32(std::ofstream& f, uint32_t v) {
    char b[4] = {
        static_cast<char>(v & 0xFF),
        static_cast<char>((v >> 8) & 0xFF),
        static_cast<char>((v >> 16) & 0xFF),
        static_cast<char>((v >> 24) & 0xFF)
    };
    f.write(b, 4);
}

bool WavWriter::exportSongToWav(Song& song, const std::string& path, int durationSeconds, int sampleRate, std::string& errOut) {
    std::ofstream f(path, std::ios::binary);
    if (!f) {
        errOut = "Cannot open output WAV: " + path;
        return false;
    }

    int totalFrames = durationSeconds * sampleRate;
    uint32_t dataBytes = static_cast<uint32_t>(totalFrames) * 4; // 2 ch * 16-bit

    f.write("RIFF", 4);
    wrLE32(f, 36 + dataBytes);
    f.write("WAVE", 4);

    f.write("fmt ", 4);
    wrLE32(f, 16);
    wrLE16(f, 1); // PCM
    wrLE16(f, 2); // Stereo
    wrLE32(f, static_cast<uint32_t>(sampleRate));
    wrLE32(f, static_cast<uint32_t>(sampleRate) * 4);
    wrLE16(f, 4);
    wrLE16(f, 16);

    f.write("data", 4);
    wrLE32(f, dataBytes);

    ChipEngine engine(sampleRate);
    engine.setSong(&song);
    engine.setPlaying(true);

    const int chunk = 1024;
    std::vector<int16_t> buf(chunk * 2);
    int written = 0;
    while (written < totalFrames) {
        int n = std::min(chunk, totalFrames - written);
        engine.renderStereo(buf.data(), n);
        f.write(reinterpret_cast<const char*>(buf.data()), static_cast<std::streamsize>(n * 4));
        written += n;
    }

    return true;
}

} // namespace chippy
