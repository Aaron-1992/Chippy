#include "ChipEngine.h"
#include <cmath>
#include <algorithm>

namespace chippy {

static constexpr float kTwoPi = 6.28318530717958647692f;

// NES 32-step triangle table (0..15..0)
static constexpr float kNesTriangle[32] = {
    15,14,13,12,11,10,9,8,7,6,5,4,3,2,1,0,
    0,1,2,3,4,5,6,7,8,9,10,11,12,13,14,15
};

ChipEngine::ChipEngine(int sampleRate) : sampleRate_(sampleRate) {}

void ChipEngine::setSong(Song* song) {
    song_ = song;
    orderIdx_ = 0;
    row_ = 0;
    samplesUntilNextRow_ = 0.0;
    voices_.clear();
    if (song_) {
        voices_.resize(song_->channels.size());
    }
}

void ChipEngine::setPlaying(bool playing) {
    playing_ = playing;
    if (playing_ && song_ && voices_.size() != song_->channels.size()) {
        voices_.assign(song_->channels.size(), VoiceState{});
    }
}

void ChipEngine::setPosition(int orderIdx, int row) {
    orderIdx_ = orderIdx;
    row_ = row;
    samplesUntilNextRow_ = 0.0;
}

float ChipEngine::midiNoteToFreq(uint8_t note) {
    return 440.0f * std::pow(2.0f, (static_cast<float>(note) - 69.0f) / 12.0f);
}

void ChipEngine::triggerRow() {
    if (!song_ || song_->orderList.empty() || song_->patterns.empty()) return;
    int patIdx = song_->orderList[orderIdx_ % song_->orderList.size()];
    if (patIdx < 0 || patIdx >= static_cast<int>(song_->patterns.size())) return;
    const Pattern& pat = song_->patterns[patIdx];
    if (row_ < 0 || row_ >= pat.rows) return;

    int numCh = std::min(pat.channels, static_cast<int>(voices_.size()));
    for (int ch = 0; ch < numCh; ++ch) {
        const PatternCell& cell = pat.at(row_, ch);
        VoiceState& v = voices_[ch];
        if (cell.note == 255) {
            v.envStage = 3; // release
            v.envStageTime = 0.0f;
        } else if (cell.note > 0 && cell.note < 128) {
            v.active = true;
            v.note = cell.note;
            v.instrument = cell.instrument;
            v.freq = midiNoteToFreq(cell.note);
            v.envStage = 0;
            v.envStageTime = 0.0f;
            v.samplePos = 0.0;
            if (cell.volume != 255) {
                v.velocity = std::clamp(cell.volume / 127.0f, 0.0f, 1.0f);
            } else {
                v.velocity = 1.0f;
            }
        } else if (cell.volume != 255) {
            v.velocity = std::clamp(cell.volume / 127.0f, 0.0f, 1.0f);
        }
    }
}

float ChipEngine::renderVoice(int chIdx, float dt) {
    if (!song_ || chIdx < 0 || chIdx >= static_cast<int>(voices_.size())) return 0.0f;
    if (song_->channels[chIdx].muted) return 0.0f;

    VoiceState& v = voices_[chIdx];
    if (!v.active) return 0.0f;

    const Instrument* inst = nullptr;
    if (v.instrument < song_->instruments.size()) {
        inst = &song_->instruments[v.instrument];
    }

    float atkSec = inst ? (0.002f + inst->attack * 0.03f) : 0.004f;
    float decSec = inst ? (0.02f  + inst->decay  * 0.08f) : 0.12f;
    float susLvl = inst ? (inst->sustain / 15.0f) : 0.6f;
    float relSec = inst ? (0.01f  + inst->release * 0.06f) : 0.08f;

    v.envStageTime += dt;
    switch (v.envStage) {
        case 0: // Attack
            v.env = std::min(1.0f, v.envStageTime / atkSec);
            if (v.env >= 1.0f) { v.envStage = 1; v.envStageTime = 0.0f; }
            break;
        case 1: // Decay
            v.env = 1.0f - (1.0f - susLvl) * std::min(1.0f, v.envStageTime / decSec);
            if (v.envStageTime >= decSec) { v.envStage = 2; v.envStageTime = 0.0f; }
            break;
        case 2: // Sustain
            v.env = susLvl;
            break;
        case 3: // Release
            v.env = susLvl * (1.0f - std::min(1.0f, v.envStageTime / relSec));
            if (v.env <= 0.001f) { v.env = 0.0f; v.active = false; return 0.0f; }
            break;
    }

    ChannelType ct = song_->channels[chIdx].type;
    float sample = 0.0f;
    float phaseInc = v.freq * dt;

    switch (ct) {
        case ChannelType::NesPulse: {
            float duty = 0.5f;
            if (inst) {
                static const float kDuties[4] = {0.125f, 0.25f, 0.5f, 0.75f};
                duty = kDuties[inst->dutyCycle & 3];
            }
            sample = (v.phase < duty) ? 1.0f : -1.0f;
            // Quantize envelope to 4-bit NES hardware volume
            float qEnv = std::floor(v.env * v.velocity * 15.0f) / 15.0f;
            v.phase = std::fmod(v.phase + phaseInc, 1.0f);
            return sample * qEnv * 0.28f;
        }
        case ChannelType::NesTriangle: {
            int step = static_cast<int>(v.phase * 32.0f) & 31;
            sample = (kNesTriangle[step] / 7.5f) - 1.0f;
            v.phase = std::fmod(v.phase + phaseInc * 0.5f, 1.0f);
            // NES triangle has no volume control (on/off only)
            return sample * (v.envStage == 3 && v.env < 0.05f ? 0.0f : 0.35f);
        }
        case ChannelType::NesNoise:
        case ChannelType::GenesisNoise:
        case ChannelType::PCENoise: {
            float rate = 1800.0f + (v.note % 16) * 1100.0f;
            v.noiseTimer += rate * dt;
            if (v.noiseTimer >= 1.0f) {
                v.noiseTimer -= std::floor(v.noiseTimer);
                uint16_t bit = ((v.lfsr) ^ (v.lfsr >> 1)) & 1;
                v.lfsr = (v.lfsr >> 1) | (bit << 14);
                v.lastNoise = (v.lfsr & 1) ? 1.0f : -1.0f;
            }
            float qEnv = std::floor(v.env * v.velocity * 15.0f) / 15.0f;
            return v.lastNoise * qEnv * 0.20f;
        }
        case ChannelType::NesDPCM: {
            // Coarse 1-bit delta quantized kick/bass
            float target = std::sin(v.phase * kTwoPi);
            if (target > (v.dpcmLevel / 64.0f - 1.0f)) {
                v.dpcmLevel = static_cast<uint8_t>(std::min(127, v.dpcmLevel + 4));
            } else {
                v.dpcmLevel = static_cast<uint8_t>(std::max(0, v.dpcmLevel - 4));
            }
            v.phase = std::fmod(v.phase + phaseInc, 1.0f);
            return ((v.dpcmLevel / 63.5f) - 1.0f) * v.env * v.velocity * 0.30f;
        }
        case ChannelType::AddonSaw: {
            // VRC6 14-step sawtooth
            float s = std::floor(v.phase * 14.0f) / 7.0f - 1.0f;
            v.phase = std::fmod(v.phase + phaseInc, 1.0f);
            return s * v.env * v.velocity * 0.26f;
        }
        case ChannelType::GenesisPSG: {
            sample = (v.phase < 0.5f) ? 1.0f : -1.0f;
            // SN76489 4-bit logarithmic attenuation approximation
            int step = std::clamp(static_cast<int>((1.0f - v.env * v.velocity) * 15.0f), 0, 15);
            float gain = (step >= 15) ? 0.0f : std::pow(10.0f, (-2.0f * step) / 20.0f);
            v.phase = std::fmod(v.phase + phaseInc, 1.0f);
            return sample * gain * 0.22f;
        }
        case ChannelType::GenesisFM:
        case ChannelType::AddonFM: {
            // 4-op / 2-op FM synthesis (YM2612 / VRC7)
            float fb = inst ? (inst->fmFeedback / 7.0f) * 1.4f : 0.4f;
            float m1 = inst ? (inst->fmOps[0].mult == 0 ? 0.5f : inst->fmOps[0].mult) : 1.0f;
            float m2 = inst ? (inst->fmOps[1].mult == 0 ? 0.5f : inst->fmOps[1].mult) : 2.0f;
            float m3 = inst ? (inst->fmOps[2].mult == 0 ? 0.5f : inst->fmOps[2].mult) : 1.0f;
            float m4 = inst ? (inst->fmOps[3].mult == 0 ? 0.5f : inst->fmOps[3].mult) : 1.0f;

            float mod1 = std::sin(v.modPhase[0] * kTwoPi + fb * v.fmPrev);
            v.fmPrev = mod1;
            float op2 = std::sin(v.modPhase[1] * kTwoPi + mod1 * 1.6f * v.env);
            float op3 = std::sin(v.modPhase[2] * kTwoPi + op2 * 1.2f * v.env);
            float op4 = std::sin(v.modPhase[3] * kTwoPi + op3 * 1.0f);

            int algo = inst ? (inst->fmAlgorithm & 7) : 4;
            if (algo == 7) {
                sample = (mod1 + op2 + op3 + op4) * 0.25f;
            } else if (algo >= 4) {
                sample = (op2 + op4) * 0.5f;
            } else {
                sample = op4;
            }

            v.modPhase[0] = std::fmod(v.modPhase[0] + phaseInc * m1, 1.0f);
            v.modPhase[1] = std::fmod(v.modPhase[1] + phaseInc * m2, 1.0f);
            v.modPhase[2] = std::fmod(v.modPhase[2] + phaseInc * m3, 1.0f);
            v.modPhase[3] = std::fmod(v.modPhase[3] + phaseInc * m4, 1.0f);
            return sample * v.env * v.velocity * 0.30f;
        }
        case ChannelType::PCEWave:
        case ChannelType::AddonWave: {
            // 32-sample x 5-bit wavetable RAM
            int idx = static_cast<int>(v.phase * 32.0f) & 31;
            uint8_t w = inst ? (inst->wave32[idx] & 31) : static_cast<uint8_t>(idx);
            sample = (w / 15.5f) - 1.0f;
            float qEnv = std::floor(v.env * v.velocity * 31.0f) / 31.0f;
            v.phase = std::fmod(v.phase + phaseInc, 1.0f);
            return sample * qEnv * 0.28f;
        }
        case ChannelType::SnesBRR:
        case ChannelType::AddonPCM: {
            if (inst && !inst->pcmSamples.empty()) {
                double ratio = (static_cast<double>(inst->sampleRate) / sampleRate_) *
                               std::pow(2.0, (v.note - inst->rootNote) / 12.0);
                size_t i0 = static_cast<size_t>(v.samplePos);
                if (i0 < inst->pcmSamples.size()) {
                    size_t i1 = std::min(i0 + 1, inst->pcmSamples.size() - 1);
                    float frac = static_cast<float>(v.samplePos - i0);
                    float s0 = inst->pcmSamples[i0] / 32768.0f;
                    float s1 = inst->pcmSamples[i1] / 32768.0f;
                    sample = s0 + (s1 - s0) * frac;
                    v.samplePos += ratio;
                    if (inst->brrLoopOffset >= 0 && v.samplePos >= inst->pcmSamples.size()) {
                        v.samplePos = inst->brrLoopOffset;
                    }
                    return sample * v.env * v.velocity * 0.45f;
                }
            }
            // Fallback warm SNES-like triangle/sine if no SF2 loaded yet
            sample = std::sin(v.phase * kTwoPi) * 0.7f + std::sin(v.phase * kTwoPi * 2.0f) * 0.3f;
            v.phase = std::fmod(v.phase + phaseInc, 1.0f);
            return sample * v.env * v.velocity * 0.28f;
        }
        case ChannelType::AddonPWM: {
            // 32X PWM pulse-width modulated wave
            float pw = 0.5f + 0.35f * std::sin(v.phase * kTwoPi * 0.125f);
            sample = (v.phase < pw) ? 1.0f : -1.0f;
            v.phase = std::fmod(v.phase + phaseInc, 1.0f);
            return sample * v.env * v.velocity * 0.22f;
        }
    }
    return 0.0f;
}

void ChipEngine::renderStereo(int16_t* outBuffer, int frameCount) {
    float dt = 1.0f / static_cast<float>(sampleRate_);
    double samplesPerRow = (song_ && song_->bpm > 0 && song_->rowsPerBeat > 0)
        ? (sampleRate_ * 60.0) / (song_->bpm * song_->rowsPerBeat)
        : sampleRate_ * 0.12;

    for (int i = 0; i < frameCount; ++i) {
        if (playing_ && song_ && !song_->orderList.empty() && !song_->patterns.empty()) {
            if (samplesUntilNextRow_ <= 0.0) {
                triggerRow();
                samplesUntilNextRow_ += samplesPerRow;
                int patIdx = song_->orderList[orderIdx_ % song_->orderList.size()];
                int rows = (patIdx >= 0 && patIdx < static_cast<int>(song_->patterns.size()))
                    ? song_->patterns[patIdx].rows : 64;
                row_++;
                if (row_ >= rows) {
                    row_ = 0;
                    orderIdx_ = (orderIdx_ + 1) % static_cast<int>(song_->orderList.size());
                }
            }
            samplesUntilNextRow_ -= 1.0;
        }

        float mixL = 0.0f;
        float mixR = 0.0f;

        if (song_) {
            for (size_t ch = 0; ch < voices_.size(); ++ch) {
                float s = renderVoice(static_cast<int>(ch), dt);
                float pan = song_->channels[ch].pan / 100.0f;
                float gainL = std::clamp(0.5f * (1.0f - pan), 0.0f, 1.0f);
                float gainR = std::clamp(0.5f * (1.0f + pan), 0.0f, 1.0f);
                mixL += s * gainL * 1.4f;
                mixR += s * gainR * 1.4f;
            }
        }

        mixL = std::clamp(mixL, -1.0f, 1.0f);
        mixR = std::clamp(mixR, -1.0f, 1.0f);

        int16_t sL = static_cast<int16_t>(mixL * 32000.0f);
        int16_t sR = static_cast<int16_t>(mixR * 32000.0f);
        outBuffer[i * 2 + 0] = sL;
        outBuffer[i * 2 + 1] = sR;

        scope_[scopeWrite_] = static_cast<int16_t>((static_cast<int32_t>(sL) + sR) / 2);
        scopeWrite_ = (scopeWrite_ + 1) & 255;
    }
}

} // namespace chippy
