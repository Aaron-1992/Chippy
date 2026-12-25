#pragma once

#include "Types.h"
#include <vector>

namespace chippy {

struct HardwareSpec {
    const char* cpuName;
    const char* audioChipName;
    int baseChannels;
    uint32_t audioRamBytes;      // 0 if none (e.g. NES base), 65536 for SNES ARAM
    int volumeBits;              // 4-bit NES/PSG, 5-bit PCE, 7-bit FM/SNES
    int maxSamples;
    const char* limitNote;
};

inline HardwareSpec getHardwareSpec(ConsoleType console) {
    switch (console) {
        case ConsoleType::NES:
            return {
                "RP2A03 @ 1.79MHz", "2A03 APU", 5, 0, 4, 16,
                "2 Pulse (4 duty), 1 Tri, 1 Noise, 1 DPCM"
            };
        case ConsoleType::SNES:
            return {
                "SPC700 @ 1.024MHz", "S-DSP (BRR)", 8, 65536, 7, 128,
                "8 ADPCM voices, STRICT 64KB ARAM limit"
            };
        case ConsoleType::Genesis:
            return {
                "68000+Z80 @ 7.67MHz", "YM2612 + SN76489", 10, 0, 7, 64,
                "6 FM 4-op (FM6=DAC opt) + 3 PSG Sq + 1 Noise"
            };
        case ConsoleType::PCEngine:
            return {
                "HuC6280 @ 7.16MHz", "HuC6280 PSG", 6, 192, 5, 6,
                "6x 32-sample 5-bit wavetable RAM"
            };
        default:
            return { "UNKNOWN", "UNKNOWN", 4, 0, 4, 0, "" };
    }
}

inline std::vector<ChannelInfo> buildChannelList(ConsoleType console, uint32_t addons) {
    std::vector<ChannelInfo> chs;

    switch (console) {
        case ConsoleType::NES:
            chs.push_back({ "PU1", ChannelType::NesPulse,    false, ADDON_NONE, false, -20 });
            chs.push_back({ "PU2", ChannelType::NesPulse,    false, ADDON_NONE, false,  20 });
            chs.push_back({ "TRI", ChannelType::NesTriangle, false, ADDON_NONE, false,   0 });
            chs.push_back({ "NOI", ChannelType::NesNoise,    false, ADDON_NONE, false,   0 });
            chs.push_back({ "DMC", ChannelType::NesDPCM,     false, ADDON_NONE, false,   0 });
            break;
        case ConsoleType::SNES:
            for (int i = 0; i < 8; ++i) {
                int8_t pan = (i % 2 == 0) ? -35 : 35;
                chs.push_back({ "BR" + std::to_string(i + 1), ChannelType::SnesBRR, false, ADDON_NONE, false, pan });
            }
            break;
        case ConsoleType::Genesis:
            for (int i = 0; i < 6; ++i) {
                int8_t pan = (i % 3 == 0) ? -30 : ((i % 3 == 1) ? 30 : 0);
                chs.push_back({ "FM" + std::to_string(i + 1), ChannelType::GenesisFM, false, ADDON_NONE, false, pan });
            }
            for (int i = 0; i < 3; ++i) {
                chs.push_back({ "PS" + std::to_string(i + 1), ChannelType::GenesisPSG, false, ADDON_NONE, false, 0 });
            }
            chs.push_back({ "PSN", ChannelType::GenesisNoise, false, ADDON_NONE, false, 0 });
            break;
        case ConsoleType::PCEngine:
            for (int i = 0; i < 6; ++i) {
                int8_t pan = (i % 2 == 0) ? -30 : 30;
                ChannelType ct = (i == 5) ? ChannelType::PCENoise : ChannelType::PCEWave;
                chs.push_back({ (i == 5 ? "PN6" : "WV" + std::to_string(i + 1)), ct, false, ADDON_NONE, false, pan });
            }
            break;
        default:
            break;
    }

    // Append enabled expansion/addon chips (allowed on ANY console!)
    if (addons & ADDON_VRC6) {
        chs.push_back({ "VP1", ChannelType::NesPulse, true, ADDON_VRC6, false, -25 });
        chs.push_back({ "VP2", ChannelType::NesPulse, true, ADDON_VRC6, false,  25 });
        chs.push_back({ "SAW", ChannelType::AddonSaw, true, ADDON_VRC6, false,   0 });
    }
    if (addons & ADDON_VRC7) {
        for (int i = 0; i < 6; ++i)
            chs.push_back({ "V7" + std::to_string(i + 1), ChannelType::AddonFM, true, ADDON_VRC7, false, 0 });
    }
    if (addons & ADDON_FDS) {
        chs.push_back({ "FDS", ChannelType::AddonWave, true, ADDON_FDS, false, 0 });
    }
    if (addons & ADDON_MMC5) {
        chs.push_back({ "MP1", ChannelType::NesPulse, true, ADDON_MMC5, false, -20 });
        chs.push_back({ "MP2", ChannelType::NesPulse, true, ADDON_MMC5, false,  20 });
        chs.push_back({ "MPM", ChannelType::AddonPCM, true, ADDON_MMC5, false,   0 });
    }
    if (addons & ADDON_N163) {
        for (int i = 0; i < 8; ++i)
            chs.push_back({ "N1" + std::to_string(i + 1), ChannelType::AddonWave, true, ADDON_N163, false, 0 });
    }
    if (addons & ADDON_S5B) {
        for (int i = 0; i < 3; ++i)
            chs.push_back({ "S5" + std::to_string(i + 1), ChannelType::GenesisPSG, true, ADDON_S5B, false, 0 });
    }
    if (addons & ADDON_SEGACD) {
        for (int i = 0; i < 8; ++i) {
            int8_t pan = (i % 2 == 0) ? -45 : 45;
            chs.push_back({ "CD" + std::to_string(i + 1), ChannelType::AddonPCM, true, ADDON_SEGACD, false, pan });
        }
    }
    if (addons & ADDON_32X_PWM) {
        chs.push_back({ "PWL", ChannelType::AddonPWM, true, ADDON_32X_PWM, false, -80 });
        chs.push_back({ "PWR", ChannelType::AddonPWM, true, ADDON_32X_PWM, false,  80 });
    }
    if (addons & ADDON_SUPERFX) {
        chs.push_back({ "MXL", ChannelType::AddonPCM, true, ADDON_SUPERFX, false, -60 });
        chs.push_back({ "MXR", ChannelType::AddonPCM, true, ADDON_SUPERFX, false,  60 });
    }
    if (addons & ADDON_PCE_CD) {
        chs.push_back({ "PAD", ChannelType::AddonPCM, true, ADDON_PCE_CD, false, 0 });
    }
    if (addons & ADDON_SCC) {
        for (int i = 0; i < 5; ++i)
            chs.push_back({ "SC" + std::to_string(i + 1), ChannelType::AddonWave, true, ADDON_SCC, false, 0 });
    }

    return chs;
}

inline uint32_t calculateAramUsage(const Song& song) {
    uint32_t used = 0;
    // Reserve SPC700 IPL ROM / echo / dir overhead (approx 2KB)
    used += 2048;
    for (const auto& inst : song.instruments) {
        if (!inst.brrData.empty()) {
            used += static_cast<uint32_t>(inst.brrData.size());
        } else if (!inst.pcmSamples.empty()) {
            // 16 samples -> 9 bytes BRR
            uint32_t blocks = static_cast<uint32_t>((inst.pcmSamples.size() + 15) / 16);
            used += blocks * 9;
        }
    }
    return used;
}

} // namespace chippy
