#pragma once

#include <cstdint>
#include <string>
#include <vector>
#include <array>

namespace chippy {

enum class ConsoleType : uint8_t {
    NES = 0,
    SNES,
    Genesis,
    PCEngine,
    COUNT
};

inline const char* consoleName(ConsoleType c) {
    switch (c) {
        case ConsoleType::NES:      return "NES (2A03)";
        case ConsoleType::SNES:     return "SNES (SPC700)";
        case ConsoleType::Genesis:  return "GENESIS (YM2612)";
        case ConsoleType::PCEngine: return "PC ENGINE (HuC6280)";
        default:                    return "UNKNOWN";
    }
}

// Addon chips can be freely enabled on ANY console (mix & match).
enum AddonFlags : uint32_t {
    ADDON_NONE      = 0,
    ADDON_VRC6      = 1u << 0,   // Konami VRC6 (2 Pulse + 1 Sawtooth)
    ADDON_VRC7      = 1u << 1,   // Konami VRC7 (6 FM 2-op)
    ADDON_FDS       = 1u << 2,   // Famicom Disk System (1 Wavetable + Mod)
    ADDON_MMC5      = 1u << 3,   // Nintendo MMC5 (2 Pulse + 1 PCM)
    ADDON_N163      = 1u << 4,   // Namco 163 (up to 8 Wavetable)
    ADDON_S5B       = 1u << 5,   // Sunsoft 5B / YM2149F (3 Square)
    ADDON_SEGACD    = 1u << 6,   // Sega CD RF5C164 (8 PCM, 64KB RAM)
    ADDON_32X_PWM   = 1u << 7,   // Sega 32X Stereo PWM (2 ch)
    ADDON_SUPERFX   = 1u << 8,   // SNES MSU-1 / SuperFX PCM (2 ch)
    ADDON_PCE_CD    = 1u << 9,   // PC Engine CD ADPCM (1 ch)
    ADDON_SCC       = 1u << 10,  // Konami SCC (5 Wavetable)
};

struct AddonInfo {
    AddonFlags flag;
    const char* name;
    const char* shortName;
    int extraChannels;
    uint32_t extraRamBytes;
};

inline const std::array<AddonInfo, 11> kAllAddons = {{
    { ADDON_VRC6,    "VRC6 (2 Pulse + Saw)",   "VRC6",   3, 0 },
    { ADDON_VRC7,    "VRC7 (6 FM 2-op)",       "VRC7",   6, 0 },
    { ADDON_FDS,     "FDS (Wavetable+Mod)",    "FDS",    1, 64 },
    { ADDON_MMC5,    "MMC5 (2 Pulse + PCM)",   "MMC5",   3, 0 },
    { ADDON_N163,    "N163 (8 Wavetable)",     "N163",   8, 128 },
    { ADDON_S5B,     "S5B / AY-3-8910 (3 Sq)", "S5B",    3, 0 },
    { ADDON_SEGACD,  "Sega CD RF5C164 (8 PCM)","SEGACD", 8, 65536 },
    { ADDON_32X_PWM, "32X Stereo PWM (2 ch)",  "32X",    2, 0 },
    { ADDON_SUPERFX, "SNES MSU-1 PCM (2 ch)",  "MSU1",   2, 0 },
    { ADDON_PCE_CD,  "PCE CD ADPCM (1 ch)",    "PCECD",  1, 65536 },
    { ADDON_SCC,     "Konami SCC (5 Wave)",    "SCC",    5, 160 },
}};

enum class ChannelType : uint8_t {
    NesPulse = 0,
    NesTriangle,
    NesNoise,
    NesDPCM,
    SnesBRR,
    GenesisFM,
    GenesisPSG,
    GenesisNoise,
    PCEWave,
    PCENoise,
    AddonSaw,
    AddonFM,
    AddonWave,
    AddonPCM,
    AddonPWM,
};

struct Instrument {
    std::string name;
    uint8_t gmProgram = 0;       // Source General MIDI program (0-127)
    bool isDrum = false;
    ChannelType preferredType = ChannelType::NesPulse;

    // NES / PSG parameters
    uint8_t dutyCycle = 2;       // 0: 12.5%, 1: 25%, 2: 50%, 3: 75% (VRC6 uses 0-7)
    uint8_t volume = 15;         // 0-15 (NES/PSG) or 0-31 (PCE) or 0-127 (FM/SNES)

    // Envelope (hardware-scaled)
    uint8_t attack = 0;          // 0-15
    uint8_t decay = 4;           // 0-15
    uint8_t sustain = 10;        // 0-15
    uint8_t release = 4;         // 0-15

    // FM parameters (YM2612 / VRC7)
    uint8_t fmAlgorithm = 4;     // 0-7
    uint8_t fmFeedback = 3;      // 0-7
    struct FmOp {
        uint8_t mult = 1;        // 0-15
        uint8_t tl = 0;          // Total level (attenuation) 0-127
        uint8_t ar = 31;         // Attack rate 0-31
        uint8_t dr = 8;          // Decay rate 0-31
        uint8_t sr = 4;          // Sustain rate 0-31
        uint8_t rr = 7;          // Release rate 0-15
        uint8_t sl = 2;          // Sustain level 0-15
        uint8_t dt = 0;          // Detune 0-7
    };
    std::array<FmOp, 4> fmOps;

    // Wavetable (PCE 32x5-bit, FDS 64x6-bit, N163, SCC)
    std::array<uint8_t, 32> wave32{};

    // SNES BRR sample data (compressed 9-byte blocks, 16 samples per block)
    std::vector<uint8_t> brrData;
    int16_t brrLoopOffset = -1;
    uint32_t sampleRate = 22050;
    uint8_t rootNote = 60;
    std::vector<int16_t> pcmSamples; // Decoded mono PCM for SNES/SegaCD/MSU1 playback
};

struct PatternCell {
    uint8_t note = 0;            // 0 = empty, 1..127 = MIDI note, 255 = note off
    uint8_t instrument = 0;      // index into Song::instruments
    uint8_t volume = 255;        // 255 = unchanged, 0..127 = set volume
    uint8_t effect = 0;          // tracker effect byte (e.g. 'A' arp, 'P' pan, 'D' duty)
    uint8_t effectParam = 0;
};

struct Pattern {
    std::string name;
    int rows = 64;
    int channels = 5;
    std::vector<PatternCell> cells; // row-major: cells[row * channels + ch]

    PatternCell& at(int row, int ch) {
        return cells[row * channels + ch];
    }
    const PatternCell& at(int row, int ch) const {
        return cells[row * channels + ch];
    }
};

struct ChannelInfo {
    std::string name;
    ChannelType type;
    bool isAddon = false;
    AddonFlags sourceAddon = ADDON_NONE;
    bool muted = false;
    int8_t pan = 0;              // -100..+100
};

struct Song {
    std::string title = "UNTITLED";
    std::string artist = "CHIPPY";
    std::string game = "";
    ConsoleType console = ConsoleType::NES;
    uint32_t addons = ADDON_NONE;
    int bpm = 125;
    int rowsPerBeat = 4;
    int rowsPerPattern = 64;

    std::vector<ChannelInfo> channels;
    std::vector<Instrument> instruments;
    std::vector<Pattern> patterns;
    std::vector<int> orderList;  // Pattern sequence

    // Hardware accounting
    uint32_t aramUsedBytes = 0;
    uint32_t aramMaxBytes = 65536;
    uint32_t segaCdRamUsed = 0;
    uint32_t droppedNotes = 0;   // Notes dropped due to real hardware channel limits
};

} // namespace chippy
