#include "BuiltinSnesBank.h"
#include "ConsoleLimits.h"
#include "../io/Sf2Loader.h"
#include <cmath>
#include <algorithm>
#include <vector>

namespace chippy {

static constexpr float kTwoPi = 6.28318530717958647692f;

static Instrument makeBrrInstrument(const char* name, uint8_t gmProg, bool isDrum,
                                    const std::vector<int16_t>& rawPcm, uint32_t sampleRate,
                                    uint8_t rootNote, int16_t loopOffset,
                                    uint8_t atk, uint8_t dec, uint8_t sus, uint8_t rel) {
    Instrument inst;
    inst.name = name;
    inst.gmProgram = gmProg;
    inst.isDrum = isDrum;
    inst.preferredType = ChannelType::SnesBRR;
    inst.sampleRate = sampleRate;
    inst.rootNote = rootNote;
    inst.brrLoopOffset = loopOffset;
    inst.attack = atk; inst.decay = dec; inst.sustain = sus; inst.release = rel;
    inst.brrData = Sf2Loader::encodeBRR(rawPcm, loopOffset >= 0);
    inst.pcmSamples = Sf2Loader::decodeBRR(inst.brrData);
    return inst;
}

void loadBuiltinSnesBank(Song& song) {
    song.instruments.clear();
    const uint32_t sr = 22050;
    const float f0 = 261.6256f; // C4

    // 1. SNES PIANO (warm multi-harmonic decaying tine)
    {
        std::vector<int16_t> pcm(2048);
        for (size_t i = 0; i < pcm.size(); ++i) {
            float t = static_cast<float>(i) / sr;
            float env = std::exp(-t * 4.5f);
            float s = std::sin(kTwoPi * f0 * t) * 0.55f +
                      std::sin(kTwoPi * f0 * 2.0f * t) * 0.25f * std::exp(-t * 8.0f) +
                      std::sin(kTwoPi * f0 * 3.0f * t) * 0.12f * std::exp(-t * 14.0f) +
                      std::sin(kTwoPi * f0 * 4.0f * t) * 0.08f * std::exp(-t * 20.0f);
            pcm[i] = static_cast<int16_t>(std::clamp(s * env, -1.0f, 1.0f) * 28000.0f);
        }
        song.instruments.push_back(makeBrrInstrument("SNES PIANO", 0, false, pcm, sr, 60, -1, 0, 5, 6, 4));
    }

    // 2. SNES STRINGS (looped warm detuned ensemble)
    {
        std::vector<int16_t> pcm(1024);
        for (size_t i = 0; i < pcm.size(); ++i) {
            float t = static_cast<float>(i) / sr;
            float s = std::sin(kTwoPi * f0 * t) * 0.40f +
                      std::sin(kTwoPi * (f0 * 1.004f) * t) * 0.30f +
                      std::sin(kTwoPi * f0 * 2.0f * t) * 0.20f +
                      std::sin(kTwoPi * f0 * 3.0f * t) * 0.10f;
            pcm[i] = static_cast<int16_t>(std::clamp(s, -1.0f, 1.0f) * 24000.0f);
        }
        song.instruments.push_back(makeBrrInstrument("SNES STRINGS", 48, false, pcm, sr, 60, 0, 5, 4, 13, 6));
    }

    // 3. SNES BRASS (bright punchy saw-horn)
    {
        std::vector<int16_t> pcm(1024);
        for (size_t i = 0; i < pcm.size(); ++i) {
            float t = static_cast<float>(i) / sr;
            float s = 0.0f;
            for (int h = 1; h <= 7; ++h) {
                s += std::sin(kTwoPi * f0 * h * t) / static_cast<float>(h);
            }
            pcm[i] = static_cast<int16_t>(std::clamp(s * 0.55f, -1.0f, 1.0f) * 26000.0f);
        }
        song.instruments.push_back(makeBrrInstrument("SNES BRASS", 61, false, pcm, sr, 60, 0, 1, 3, 12, 3));
    }

    // 4. SNES BASS (tight punchy sub-weighted bass)
    {
        std::vector<int16_t> pcm(1024);
        float fb = 130.8128f; // C3
        for (size_t i = 0; i < pcm.size(); ++i) {
            float t = static_cast<float>(i) / sr;
            float s = std::sin(kTwoPi * fb * t) * 0.65f +
                      std::sin(kTwoPi * fb * 2.0f * t) * 0.25f +
                      std::sin(kTwoPi * fb * 3.0f * t) * 0.10f;
            pcm[i] = static_cast<int16_t>(std::clamp(s, -1.0f, 1.0f) * 28000.0f);
        }
        song.instruments.push_back(makeBrrInstrument("SNES BASS", 33, false, pcm, sr, 48, 0, 0, 4, 10, 2));
    }

    // 5. SNES FLUTE (airy sine + gentle odd harmonics)
    {
        std::vector<int16_t> pcm(512);
        for (size_t i = 0; i < pcm.size(); ++i) {
            float t = static_cast<float>(i) / sr;
            float s = std::sin(kTwoPi * f0 * t) * 0.78f +
                      std::sin(kTwoPi * f0 * 3.0f * t) * 0.15f +
                      std::sin(kTwoPi * f0 * 5.0f * t) * 0.07f;
            pcm[i] = static_cast<int16_t>(std::clamp(s, -1.0f, 1.0f) * 24000.0f);
        }
        song.instruments.push_back(makeBrrInstrument("SNES FLUTE", 73, false, pcm, sr, 60, 0, 2, 2, 13, 4));
    }

    // 6. SNES LEAD (classic 16-bit pulse-saw lead)
    {
        std::vector<int16_t> pcm(512);
        for (size_t i = 0; i < pcm.size(); ++i) {
            float phase = std::fmod((static_cast<float>(i) / sr) * f0, 1.0f);
            float sq = (phase < 0.25f) ? 0.8f : -0.8f;
            float saw = phase * 2.0f - 1.0f;
            float s = sq * 0.6f + saw * 0.4f;
            pcm[i] = static_cast<int16_t>(std::clamp(s, -1.0f, 1.0f) * 24000.0f);
        }
        song.instruments.push_back(makeBrrInstrument("SNES LEAD", 80, false, pcm, sr, 60, 0, 0, 3, 12, 3));
    }

    // 7. SNES KICK (pitch-swept punchy drum)
    {
        std::vector<int16_t> pcm(1600);
        float phase = 0.0f;
        for (size_t i = 0; i < pcm.size(); ++i) {
            float t = static_cast<float>(i) / sr;
            float freq = 48.0f + 160.0f * std::exp(-t * 28.0f);
            phase += freq / sr;
            float env = std::exp(-t * 14.0f);
            float s = std::sin(kTwoPi * phase) * env;
            pcm[i] = static_cast<int16_t>(std::clamp(s, -1.0f, 1.0f) * 30000.0f);
        }
        song.instruments.push_back(makeBrrInstrument("SNES KICK", 0, true, pcm, sr, 36, -1, 0, 2, 0, 2));
    }

    // 8. SNES SNARE (body tone + snappy filtered noise)
    {
        std::vector<int16_t> pcm(1600);
        uint32_t rng = 0x12345678u;
        for (size_t i = 0; i < pcm.size(); ++i) {
            float t = static_cast<float>(i) / sr;
            rng = rng * 1664525u + 1013904223u;
            float n = (static_cast<float>(rng >> 16) / 32768.0f) - 1.0f;
            float body = std::sin(kTwoPi * 190.0f * t) * std::exp(-t * 22.0f);
            float s = body * 0.45f + n * 0.55f * std::exp(-t * 12.0f);
            pcm[i] = static_cast<int16_t>(std::clamp(s, -1.0f, 1.0f) * 28000.0f);
        }
        song.instruments.push_back(makeBrrInstrument("SNES SNARE", 0, true, pcm, sr, 38, -1, 0, 2, 0, 2));
    }

    song.aramUsedBytes = calculateAramUsage(song);
    song.aramMaxBytes = 65536;
}

} // namespace chippy
