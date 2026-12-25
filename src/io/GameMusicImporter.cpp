#include "GameMusicImporter.h"
#include "../core/ConsoleLimits.h"
#include "MidiParser.h"
#include <fstream>
#include <vector>
#include <cstring>
#include <algorithm>
#include <cctype>

namespace chippy {

static uint32_t rdLE32(const uint8_t* p) {
    return static_cast<uint32_t>(p[0]) |
           (static_cast<uint32_t>(p[1]) << 8) |
           (static_cast<uint32_t>(p[2]) << 16) |
           (static_cast<uint32_t>(p[3]) << 24);
}
static std::string rdFixedStr(const uint8_t* p, size_t n) {
    size_t len = 0;
    while (len < n && p[len] != '\0') len++;
    return std::string(reinterpret_cast<const char*>(p), len);
}

static void initDefaultPattern(Song& s, int rows = 64) {
    s.channels = buildChannelList(s.console, s.addons);
    s.rowsPerPattern = rows;
    Pattern p;
    p.name = "PAT 0";
    p.rows = rows;
    p.channels = static_cast<int>(s.channels.size());
    p.cells.resize(p.rows * p.channels);
    s.patterns = { p };
    s.orderList = { 0 };
    if (s.instruments.empty()) {
        s.instruments.push_back(MidiParser::createChiptuneInstrumentForGM(80, false, s.console));
    }
}

bool GameMusicImporter::importNSF(const std::string& path, Song& outSong, std::string& errOut) {
    std::ifstream f(path, std::ios::binary);
    if (!f) { errOut = "Cannot open NSF: " + path; return false; }
    std::vector<uint8_t> d((std::istreambuf_iterator<char>(f)), std::istreambuf_iterator<char>());
    if (d.size() < 128 || std::memcmp(d.data(), "NESM\x1A", 5) != 0) {
        errOut = "Invalid NSF header (expected NESM\\x1A)";
        return false;
    }

    outSong = Song{};
    outSong.console = ConsoleType::NES;
    outSong.title = rdFixedStr(&d[0x0E], 32);
    outSong.artist = rdFixedStr(&d[0x2E], 32);
    outSong.game = rdFixedStr(&d[0x4E], 32);

    // Extra sound chip support byte at 0x7B
    uint8_t extra = d[0x7B];
    if (extra & 0x01) outSong.addons |= ADDON_VRC6;
    if (extra & 0x02) outSong.addons |= ADDON_VRC7;
    if (extra & 0x04) outSong.addons |= ADDON_FDS;
    if (extra & 0x08) outSong.addons |= ADDON_MMC5;
    if (extra & 0x10) outSong.addons |= ADDON_N163;
    if (extra & 0x20) outSong.addons |= ADDON_S5B;

    initDefaultPattern(outSong, 64);
    outSong.aramUsedBytes = 0;
    return true;
}

bool GameMusicImporter::importSPC(const std::string& path, Song& outSong, std::string& errOut) {
    std::ifstream f(path, std::ios::binary);
    if (!f) { errOut = "Cannot open SPC: " + path; return false; }
    std::vector<uint8_t> d((std::istreambuf_iterator<char>(f)), std::istreambuf_iterator<char>());
    if (d.size() < 0x10200 || std::memcmp(d.data(), "SNES-SPC700 Sound File Data", 27) != 0) {
        errOut = "Invalid SPC header (expected SNES-SPC700 Sound File Data)";
        return false;
    }

    outSong = Song{};
    outSong.console = ConsoleType::SNES;
    outSong.title = rdFixedStr(&d[0x2E], 32);
    outSong.game  = rdFixedStr(&d[0x4E], 32);
    outSong.artist = rdFixedStr(&d[0xB1], 32);
    outSong.aramMaxBytes = 65536;
    // Actual SPC700 ARAM is 64KB at offset 0x100..0x100FF
    uint32_t nonZero = 0;
    for (size_t i = 0x100; i < 0x10100; ++i) {
        if (d[i] != 0) nonZero++;
    }
    outSong.aramUsedBytes = std::min<uint32_t>(65536, nonZero);
    initDefaultPattern(outSong, 64);
    return true;
}

bool GameMusicImporter::importVGM(const std::string& path, Song& outSong, std::string& errOut) {
    std::ifstream f(path, std::ios::binary);
    if (!f) { errOut = "Cannot open VGM: " + path; return false; }
    std::vector<uint8_t> d((std::istreambuf_iterator<char>(f)), std::istreambuf_iterator<char>());
    if (d.size() < 0x40 || std::memcmp(d.data(), "Vgm ", 4) != 0) {
        errOut = "Invalid VGM header (expected 'Vgm ')";
        return false;
    }

    outSong = Song{};
    uint32_t version = rdLE32(&d[0x08]);
    uint32_t snClock = rdLE32(&d[0x0C]);
    uint32_t ym2612Clock = rdLE32(&d[0x2C]);
    uint32_t rf5c164Clock = (version >= 0x161 && d.size() >= 0x74) ? rdLE32(&d[0x70]) : 0;
    uint32_t huc6280Clock = (version >= 0x161 && d.size() >= 0xA8) ? rdLE32(&d[0xA4]) : 0;
    uint32_t nesApuClock  = (version >= 0x161 && d.size() >= 0x88) ? rdLE32(&d[0x84]) : 0;

    if (ym2612Clock > 0 || snClock > 0) outSong.console = ConsoleType::Genesis;
    else if (huc6280Clock > 0)           outSong.console = ConsoleType::PCEngine;
    else if (nesApuClock > 0)            outSong.console = ConsoleType::NES;
    else                                 outSong.console = ConsoleType::Genesis;

    if (rf5c164Clock > 0) outSong.addons |= ADDON_SEGACD;

    size_t slash = path.find_last_of("/\\");
    outSong.title = (slash == std::string::npos) ? path : path.substr(slash + 1);
    initDefaultPattern(outSong, 64);

    // Parse basic VGM stream to extract key-on / PSG events into pattern 0
    uint32_t dataOffset = (version >= 0x150 && rdLE32(&d[0x34]) > 0) ? (0x34 + rdLE32(&d[0x34])) : 0x40;
    size_t pos = dataOffset;
    uint32_t samples = 0;
    int numCh = static_cast<int>(outSong.channels.size());
    const uint32_t samplesPerRow = 44100 / 8;

    while (pos < d.size()) {
        uint8_t cmd = d[pos++];
        if (cmd == 0x66) break; // End of sound data
        else if (cmd == 0x61 && pos + 2 <= d.size()) {
            samples += static_cast<uint32_t>(d[pos] | (d[pos + 1] << 8));
            pos += 2;
        } else if (cmd == 0x62) {
            samples += 735;
        } else if (cmd == 0x63) {
            samples += 882;
        } else if ((cmd & 0xF0) == 0x70) {
            samples += (cmd & 0x0F) + 1;
        } else if (cmd == 0x50 && pos + 1 <= d.size()) { // PSG write
            uint8_t val = d[pos++];
            int row = static_cast<int>(samples / samplesPerRow);
            if (row >= 0 && row < 64 && (val & 0x80) == 0x80 && numCh > 6) {
                int psgCh = (val >> 5) & 3;
                if (6 + psgCh < numCh) {
                    outSong.patterns[0].at(row, 6 + psgCh).note = static_cast<uint8_t>(48 + (val & 0x0F) * 2);
                    outSong.patterns[0].at(row, 6 + psgCh).instrument = 0;
                }
            }
        } else if ((cmd == 0x52 || cmd == 0x53) && pos + 2 <= d.size()) { // YM2612 write
            uint8_t reg = d[pos++];
            uint8_t val = d[pos++];
            if (reg == 0x28 && (val & 0xF0)) { // FM Key On
                int fmCh = (val & 3) + ((val & 4) ? 3 : 0);
                int row = static_cast<int>(samples / samplesPerRow);
                if (row >= 0 && row < 64 && fmCh < numCh) {
                    outSong.patterns[0].at(row, fmCh).note = 60;
                    outSong.patterns[0].at(row, fmCh).instrument = 0;
                }
            }
        } else {
            // Skip unknown simple commands conservatively
            if (pos + 2 <= d.size() && cmd >= 0x51 && cmd <= 0x5F) pos += 2;
        }
    }

    return true;
}

bool GameMusicImporter::importHES(const std::string& path, Song& outSong, std::string& errOut) {
    std::ifstream f(path, std::ios::binary);
    if (!f) { errOut = "Cannot open HES: " + path; return false; }
    std::vector<uint8_t> d((std::istreambuf_iterator<char>(f)), std::istreambuf_iterator<char>());
    if (d.size() < 32 || std::memcmp(d.data(), "HESM", 4) != 0) {
        errOut = "Invalid HES header (expected HESM)";
        return false;
    }

    outSong = Song{};
    outSong.console = ConsoleType::PCEngine;
    size_t slash = path.find_last_of("/\\");
    outSong.title = (slash == std::string::npos) ? path : path.substr(slash + 1);
    initDefaultPattern(outSong, 64);
    return true;
}

bool GameMusicImporter::importAuto(const std::string& path, Song& outSong, std::string& errOut) {
    std::string ext;
    size_t dot = path.find_last_of('.');
    if (dot != std::string::npos) {
        ext = path.substr(dot + 1);
        for (auto& c : ext) c = static_cast<char>(std::tolower(static_cast<unsigned char>(c)));
    }
    if (ext == "nsf") return importNSF(path, outSong, errOut);
    if (ext == "spc") return importSPC(path, outSong, errOut);
    if (ext == "vgm") return importVGM(path, outSong, errOut);
    if (ext == "hes") return importHES(path, outSong, errOut);
    if (ext == "mid" || ext == "midi") {
        MidiImportOptions opts;
        opts.console = outSong.console;
        opts.addons = outSong.addons;
        return MidiParser::importMidi(path, opts, outSong, errOut);
    }
    errOut = "Unsupported format: ." + ext + " (use .mid, .nsf, .spc, .vgm, .hes)";
    return false;
}

} // namespace chippy
