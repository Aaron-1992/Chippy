#include "MidiParser.h"
#include "../core/ConsoleLimits.h"
#include <fstream>
#include <vector>
#include <algorithm>
#include <cmath>
#include <map>

namespace chippy {

static uint16_t readBE16(const uint8_t* p) {
    return static_cast<uint16_t>((p[0] << 8) | p[1]);
}
static uint32_t readBE32(const uint8_t* p) {
    return (static_cast<uint32_t>(p[0]) << 24) |
           (static_cast<uint32_t>(p[1]) << 16) |
           (static_cast<uint32_t>(p[2]) << 8)  |
           static_cast<uint32_t>(p[3]);
}
static uint32_t readVLQ(const uint8_t*& p, const uint8_t* end) {
    uint32_t val = 0;
    while (p < end) {
        uint8_t b = *p++;
        val = (val << 7) | (b & 0x7F);
        if ((b & 0x80) == 0) break;
    }
    return val;
}

const char* MidiParser::gmProgramName(uint8_t program) {
    if (program < 8)   return "PIANO";
    if (program < 16)  return "CHRM PERC";
    if (program < 24)  return "ORGAN";
    if (program < 32)  return "GUITAR";
    if (program < 40)  return "BASS";
    if (program < 48)  return "STRINGS";
    if (program < 56)  return "ENSEMBLE";
    if (program < 64)  return "BRASS";
    if (program < 72)  return "REED";
    if (program < 80)  return "PIPE";
    if (program < 88)  return "SYN LEAD";
    if (program < 96)  return "SYN PAD";
    if (program < 104) return "SYN FX";
    if (program < 112) return "ETHNIC";
    if (program < 120) return "PERC";
    return "SFX";
}

Instrument MidiParser::createChiptuneInstrumentForGM(uint8_t gmProgram, bool isDrum, ConsoleType console) {
    Instrument inst;
    inst.gmProgram = gmProgram;
    inst.isDrum = isDrum;
    inst.name = isDrum ? "DRUMS" : gmProgramName(gmProgram);

    if (isDrum) {
        inst.preferredType = (console == ConsoleType::Genesis) ? ChannelType::GenesisNoise
                           : (console == ConsoleType::PCEngine) ? ChannelType::PCENoise
                           : ChannelType::NesNoise;
        inst.attack = 0; inst.decay = 2; inst.sustain = 0; inst.release = 2;
        inst.dutyCycle = 0;
        inst.volume = 15;
        return inst;
    }

    // Configure authentic hardware patch characteristics based on GM family
    int family = gmProgram / 8;
    switch (family) {
        case 0: // Piano
            inst.dutyCycle = 1; // 25% pulse
            inst.attack = 0; inst.decay = 6; inst.sustain = 4; inst.release = 4;
            inst.fmAlgorithm = 4; inst.fmFeedback = 2;
            inst.fmOps[0].mult = 2; inst.fmOps[1].mult = 1;
            break;
        case 1: // Chromatic Percussion
            inst.dutyCycle = 2; // 50%
            inst.attack = 0; inst.decay = 3; inst.sustain = 2; inst.release = 3;
            inst.fmAlgorithm = 5; inst.fmFeedback = 0;
            inst.fmOps[0].mult = 4; inst.fmOps[1].mult = 1;
            break;
        case 2: // Organ
            inst.dutyCycle = 2;
            inst.attack = 0; inst.decay = 0; inst.sustain = 15; inst.release = 2;
            inst.fmAlgorithm = 7; inst.fmFeedback = 1;
            inst.fmOps[0].mult = 1; inst.fmOps[1].mult = 2; inst.fmOps[2].mult = 4; inst.fmOps[3].mult = 1;
            break;
        case 3: // Guitar
            inst.dutyCycle = 0; // 12.5% nasal twang
            inst.attack = 0; inst.decay = 5; inst.sustain = 6; inst.release = 4;
            inst.fmAlgorithm = 2; inst.fmFeedback = 6;
            inst.fmOps[0].mult = 1; inst.fmOps[1].mult = 2;
            break;
        case 4: // Bass
            inst.preferredType = (console == ConsoleType::NES) ? ChannelType::NesTriangle : ChannelType::GenesisFM;
            inst.dutyCycle = 2;
            inst.attack = 0; inst.decay = 4; inst.sustain = 8; inst.release = 2;
            inst.fmAlgorithm = 4; inst.fmFeedback = 5;
            inst.fmOps[0].mult = 1; inst.fmOps[1].mult = 1;
            break;
        case 5: // Strings
        case 6: // Ensemble
            inst.dutyCycle = 1;
            inst.attack = 5; inst.decay = 4; inst.sustain = 12; inst.release = 6;
            inst.fmAlgorithm = 4; inst.fmFeedback = 2;
            break;
        case 7: // Brass
            inst.dutyCycle = 0;
            inst.attack = 1; inst.decay = 4; inst.sustain = 11; inst.release = 3;
            inst.fmAlgorithm = 3; inst.fmFeedback = 6;
            inst.fmOps[0].mult = 1; inst.fmOps[1].mult = 3;
            break;
        case 10: // Synth Lead
            inst.dutyCycle = 1;
            inst.attack = 0; inst.decay = 3; inst.sustain = 11; inst.release = 3;
            inst.fmAlgorithm = 4; inst.fmFeedback = 4;
            break;
        case 11: // Synth Pad
            inst.dutyCycle = 2;
            inst.attack = 7; inst.decay = 6; inst.sustain = 12; inst.release = 8;
            inst.fmAlgorithm = 7; inst.fmFeedback = 1;
            break;
        default:
            inst.dutyCycle = 2;
            inst.attack = 0; inst.decay = 4; inst.sustain = 10; inst.release = 4;
            inst.fmAlgorithm = 4; inst.fmFeedback = 3;
            break;
    }

    // Generate 32-sample 5-bit wavetable matching instrument family (for PCE / FDS / N163 / SCC)
    for (int i = 0; i < 32; ++i) {
        float t = static_cast<float>(i) / 32.0f;
        float v = 0.0f;
        if (family == 4) { // Bass: warm triangle+sub
            v = (t < 0.5f ? (t * 4.0f - 1.0f) : (3.0f - t * 4.0f)) * 0.7f + std::sin(t * 6.28318f) * 0.3f;
        } else if (family == 3 || family == 7) { // Guitar/Brass: sawtooth-ish
            v = (t * 2.0f - 1.0f) * 0.8f + std::sin(t * 12.56636f) * 0.2f;
        } else if (family == 2 || family == 5 || family == 6) { // Organ/Strings: additive
            v = std::sin(t * 6.28318f) * 0.55f + std::sin(t * 12.56636f) * 0.3f + std::sin(t * 18.84955f) * 0.15f;
        } else { // Lead / Piano: pulse-ish
            v = (t < 0.35f) ? 0.9f : -0.9f;
        }
        int q = std::clamp(static_cast<int>((v * 0.5f + 0.5f) * 31.0f), 0, 31);
        inst.wave32[i] = static_cast<uint8_t>(q);
    }

    return inst;
}

struct MidiEvent {
    uint32_t tick;
    uint8_t type; // 0=noteOn, 1=noteOff, 2=program, 3=tempo
    uint8_t ch;
    uint8_t data1;
    uint8_t data2;
    uint32_t tempoUs = 500000;
};

bool MidiParser::importMidi(const std::string& path, const MidiImportOptions& opts, Song& outSong, std::string& errOut) {
    std::ifstream f(path, std::ios::binary);
    if (!f) {
        errOut = "Cannot open MIDI file: " + path;
        return false;
    }
    std::vector<uint8_t> data((std::istreambuf_iterator<char>(f)), std::istreambuf_iterator<char>());
    if (data.size() < 14 || std::string(reinterpret_cast<char*>(data.data()), 4) != "MThd") {
        errOut = "Invalid MIDI header (missing MThd)";
        return false;
    }

    uint32_t hdrLen = readBE32(&data[4]);
    uint16_t numTracks = readBE16(&data[10]);
    uint16_t division = readBE16(&data[12]);
    if (division == 0 || (division & 0x8000)) division = 480;

    std::vector<MidiEvent> events;
    size_t pos = 8 + hdrLen;

    for (uint16_t t = 0; t < numTracks && pos + 8 <= data.size(); ++t) {
        if (std::string(reinterpret_cast<char*>(&data[pos]), 4) != "MTrk") break;
        uint32_t trkLen = readBE32(&data[pos + 4]);
        pos += 8;
        if (pos + trkLen > data.size()) trkLen = static_cast<uint32_t>(data.size() - pos);

        const uint8_t* p = &data[pos];
        const uint8_t* end = p + trkLen;
        uint32_t absTick = 0;
        uint8_t runningStatus = 0;

        while (p < end) {
            uint32_t delta = readVLQ(p, end);
            absTick += delta;
            if (p >= end) break;

            uint8_t status = *p;
            if (status & 0x80) {
                p++;
                runningStatus = status;
            } else {
                status = runningStatus;
            }

            uint8_t cmd = status & 0xF0;
            uint8_t ch = status & 0x0F;

            if (status == 0xFF) { // Meta event
                if (p >= end) break;
                uint8_t metaType = *p++;
                uint32_t len = readVLQ(p, end);
                if (metaType == 0x51 && len == 3 && p + 3 <= end) {
                    uint32_t tempoUs = (static_cast<uint32_t>(p[0]) << 16) |
                                       (static_cast<uint32_t>(p[1]) << 8)  |
                                       static_cast<uint32_t>(p[2]);
                    events.push_back({absTick, 3, 0, 0, 0, tempoUs});
                }
                p += std::min<uint32_t>(len, static_cast<uint32_t>(end - p));
            } else if (status == 0xF0 || status == 0xF7) { // SysEx
                uint32_t len = readVLQ(p, end);
                p += std::min<uint32_t>(len, static_cast<uint32_t>(end - p));
            } else if (cmd == 0x90 && p + 2 <= end) {
                uint8_t note = *p++;
                uint8_t vel = *p++;
                if (vel > 0) events.push_back({absTick, 0, ch, note, vel});
                else         events.push_back({absTick, 1, ch, note, 0});
            } else if (cmd == 0x80 && p + 2 <= end) {
                uint8_t note = *p++;
                p++; // vel
                events.push_back({absTick, 1, ch, note, 0});
            } else if (cmd == 0xC0 && p + 1 <= end) {
                uint8_t prog = *p++;
                events.push_back({absTick, 2, ch, prog, 0});
            } else if (cmd == 0xD0 && p + 1 <= end) {
                p++;
            } else if (cmd == 0xA0 || cmd == 0xB0 || cmd == 0xE0) {
                p += std::min<ptrdiff_t>(2, end - p);
            } else {
                break;
            }
        }
        pos += trkLen;
    }

    std::stable_sort(events.begin(), events.end(), [](const MidiEvent& a, const MidiEvent& b) {
        return a.tick < b.tick;
    });

    outSong = Song{};
    size_t slash = path.find_last_of("/\\");
    outSong.title = (slash == std::string::npos) ? path : path.substr(slash + 1);
    outSong.console = opts.console;
    outSong.addons = opts.addons;
    outSong.rowsPerBeat = opts.rowsPerBeat;
    outSong.rowsPerPattern = opts.rowsPerPattern;
    outSong.channels = buildChannelList(opts.console, opts.addons);
    outSong.bpm = 125;

    // Detect programs per MIDI channel
    uint8_t chProgram[16] = {};
    uint8_t chInstIdx[16] = {};
    bool chUsed[16] = {};

    for (const auto& ev : events) {
        if (ev.type == 3 && ev.tempoUs > 0) {
            outSong.bpm = std::clamp(static_cast<int>(std::round(60000000.0 / ev.tempoUs)), 40, 300);
        } else if (ev.type == 2) {
            chProgram[ev.ch] = ev.data1;
        } else if (ev.type == 0) {
            chUsed[ev.ch] = true;
        }
    }

    // Create chiptune instruments for every used MIDI channel
    for (int ch = 0; ch < 16; ++ch) {
        if (!chUsed[ch]) continue;
        bool isDrum = (ch == 9);
        Instrument inst = createChiptuneInstrumentForGM(chProgram[ch], isDrum, opts.console);
        chInstIdx[ch] = static_cast<uint8_t>(outSong.instruments.size());
        outSong.instruments.push_back(std::move(inst));
    }
    if (outSong.instruments.empty()) {
        outSong.instruments.push_back(createChiptuneInstrumentForGM(0, false, opts.console));
    }

    // Quantize events to tracker rows
    double ticksPerRow = static_cast<double>(division) / std::max(1, opts.rowsPerBeat);
    int maxRow = 0;
    for (const auto& ev : events) {
        if (ev.type == 0 || ev.type == 1) {
            int r = static_cast<int>(std::round(ev.tick / ticksPerRow));
            if (r > maxRow) maxRow = r;
        }
    }
    int numPatterns = std::clamp((maxRow / opts.rowsPerPattern) + 1, 1, 64);
    int numCh = static_cast<int>(outSong.channels.size());

    outSong.patterns.resize(numPatterns);
    for (int p = 0; p < numPatterns; ++p) {
        outSong.patterns[p].name = "PAT " + std::to_string(p);
        outSong.patterns[p].rows = opts.rowsPerPattern;
        outSong.patterns[p].channels = numCh;
        outSong.patterns[p].cells.resize(opts.rowsPerPattern * numCh);
        outSong.orderList.push_back(p);
    }

    // Hardware-limit-aware channel allocator
    std::vector<int> activeMidiNote(numCh, -1);
    std::vector<int> activeMidiCh(numCh, -1);

    for (const auto& ev : events) {
        if (ev.type != 0 && ev.type != 1) continue;
        int globalRow = static_cast<int>(std::round(ev.tick / ticksPerRow));
        int patIdx = globalRow / opts.rowsPerPattern;
        int row = globalRow % opts.rowsPerPattern;
        if (patIdx < 0 || patIdx >= numPatterns) continue;

        if (ev.type == 0) {
            bool isDrum = (ev.ch == 9);
            int targetCh = -1;
            // First try to match drum -> noise, bass -> tri/FM, otherwise first free channel
            if (isDrum) {
                for (int c = 0; c < numCh; ++c) {
                    auto ct = outSong.channels[c].type;
                    if (ct == ChannelType::NesNoise || ct == ChannelType::GenesisNoise || ct == ChannelType::PCENoise) {
                        targetCh = c; break;
                    }
                }
            }
            if (targetCh < 0 && ev.data1 < 48) { // Low bass note preference
                for (int c = 0; c < numCh; ++c) {
                    if (activeMidiNote[c] == -1 && outSong.channels[c].type == ChannelType::NesTriangle) {
                        targetCh = c; break;
                    }
                }
            }
            if (targetCh < 0) {
                for (int c = 0; c < numCh; ++c) {
                    if (activeMidiNote[c] == -1) {
                        targetCh = c; break;
                    }
                }
            }
            if (targetCh < 0) {
                // Real hardware channel limit reached!
                outSong.droppedNotes++;
                continue;
            }
            activeMidiNote[targetCh] = ev.data1;
            activeMidiCh[targetCh] = ev.ch;
            PatternCell& cell = outSong.patterns[patIdx].at(row, targetCh);
            cell.note = ev.data1;
            cell.instrument = chInstIdx[ev.ch];
            cell.volume = ev.data2;
        } else {
            for (int c = 0; c < numCh; ++c) {
                if (activeMidiCh[c] == ev.ch && activeMidiNote[c] == ev.data1) {
                    PatternCell& cell = outSong.patterns[patIdx].at(row, c);
                    if (cell.note == 0) cell.note = 255; // Note off
                    activeMidiNote[c] = -1;
                    activeMidiCh[c] = -1;
                    break;
                }
            }
        }
    }

    outSong.aramUsedBytes = calculateAramUsage(outSong);
    return true;
}

} // namespace chippy
