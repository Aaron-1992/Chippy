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

ChipEngine::ChipEngine(int sampleRate)
    : sampleRate_(sampleRate),
      echoL_(kEchoBufSize, 0.0f),
      echoR_(kEchoBufSize, 0.0f),
      ym2612_(std::make_unique<Ym2612Core>(sampleRate)) {}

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

// PolyBLEP residual for band-limited pulse/saw/PSG edges (kills digital aliasing!)
float ChipEngine::polyBlep(float t, float dt) {
    if (dt <= 0.0f) return 0.0f;
    if (t < dt) {
        t /= dt;
        return t + t - t * t - 1.0f;
    } else if (t > 1.0f - dt) {
        t = (t - 1.0f) / dt;
        return t * t + t + t + 1.0f;
    }
    return 0.0f;
}

void ChipEngine::triggerNotePreview(int chIdx, uint8_t note, uint8_t instIdx) {
    if (!song_ || chIdx < 0 || chIdx >= static_cast<int>(voices_.size())) return;
    if (note == 0 || note >= 128) return;
    VoiceState& v = voices_[chIdx];
    v.active = true;
    v.note = note;
    v.targetNote = note;
    v.instrument = instIdx;
    v.baseFreq = midiNoteToFreq(note);
    v.freq = v.baseFreq;
    v.envStage = 0;
    v.envStageTime = 0.0f;
    v.velocity = 0.9f;
    v.samplePos = 0.0;

    if (song_->channels[chIdx].type == ChannelType::GenesisFM && chIdx < 6 && ym2612_) {
        if (instIdx < song_->instruments.size()) {
            ym2612_->loadPatch(chIdx, song_->instruments[instIdx], song_->channels[chIdx].pan);
        }
        ym2612_->noteOn(chIdx, note, 115);
    }
}

void ChipEngine::processTick() {
    for (auto& v : voices_) {
        if (!v.active || v.effect == 0) continue;
        uint8_t p = v.effectParam;
        switch (v.effect) {
            case '0': // 0xy Arpeggio
            case 0x0A: {
                int step = tickInRow_ % 3;
                int semi = (step == 0) ? 0 : (step == 1 ? ((p >> 4) & 0x0F) : (p & 0x0F));
                v.freq = midiNoteToFreq(static_cast<uint8_t>(std::clamp(v.note + semi, 0, 127)));
                break;
            }
            case '1': // Pitch Slide Up
                v.baseFreq = std::min(12000.0f, v.baseFreq * (1.0f + p * 0.0025f));
                v.freq = v.baseFreq;
                break;
            case '2': // Pitch Slide Down
                v.baseFreq = std::max(27.5f, v.baseFreq * (1.0f - p * 0.0025f));
                v.freq = v.baseFreq;
                break;
            case '3': { // Tone Portamento
                float tgt = midiNoteToFreq(v.targetNote);
                float rate = 1.0f + std::max<int>(1, p) * 0.004f;
                if (v.baseFreq < tgt) v.baseFreq = std::min(tgt, v.baseFreq * rate);
                else if (v.baseFreq > tgt) v.baseFreq = std::max(tgt, v.baseFreq / rate);
                v.freq = v.baseFreq;
                break;
            }
            case '4': { // Vibrato (speed x, depth y)
                float speed = ((p >> 4) & 0x0F) * 0.45f;
                float depth = (p & 0x0F) * 0.004f;
                v.vibPhase = std::fmod(v.vibPhase + speed * 0.1f, 1.0f);
                v.freq = v.baseFreq * (1.0f + std::sin(v.vibPhase * kTwoPi) * depth);
                break;
            }
            case 'A': { // Volume Slide
                int up = (p >> 4) & 0x0F;
                int dn = p & 0x0F;
                v.velocity = std::clamp(v.velocity + (up - dn) * 0.025f, 0.0f, 1.0f);
                break;
            }
            default:
                break;
        }
    }
    tickInRow_++;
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
            if (song_->channels[ch].type == ChannelType::GenesisFM && ch < 6 && ym2612_) {
                ym2612_->noteOff(ch);
            }
        } else if (cell.note > 0 && cell.note < 128) {
            v.active = true;
            v.targetNote = cell.note;
            if (cell.effect != '3') {
                v.note = cell.note;
                v.baseFreq = midiNoteToFreq(cell.note);
                v.freq = v.baseFreq;
                v.envStage = 0;
                v.envStageTime = 0.0f;
                v.samplePos = 0.0;
            }
            v.instrument = cell.instrument;
            uint8_t vel = (cell.volume != 255) ? cell.volume : 112;
            v.velocity = std::clamp(vel / 127.0f, 0.0f, 1.0f);
            if (song_->channels[ch].type == ChannelType::GenesisFM && ch < 6 && ym2612_) {
                if (cell.instrument < song_->instruments.size()) {
                    ym2612_->loadPatch(ch, song_->instruments[cell.instrument], song_->channels[ch].pan);
                }
                ym2612_->noteOn(ch, cell.note, vel);
            }
        } else if (cell.volume != 255) {
            v.velocity = std::clamp(cell.volume / 127.0f, 0.0f, 1.0f);
        }

        v.effect = cell.effect;
        v.effectParam = cell.effectParam;
        if (cell.effect == 'D') {
            v.dutyOverride = cell.effectParam & 3;
        } else if (cell.effect == 'P') {
            v.hasPanOverride = true;
            v.panOverride = (static_cast<float>(cell.effectParam) / 63.5f) - 1.0f;
        }
    }
    tickInRow_ = 0;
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
            static const float kDuties[4] = {0.125f, 0.25f, 0.5f, 0.75f};
            if (v.dutyOverride != 255) {
                duty = kDuties[v.dutyOverride & 3];
            } else if (inst) {
                duty = kDuties[inst->dutyCycle & 3];
            }
            // Band-limited PolyBLEP pulse (kills harsh aliasing, keeps crisp hardware timbre)
            sample = (v.phase < duty) ? 1.0f : -1.0f;
            sample += polyBlep(v.phase, phaseInc);
            sample -= polyBlep(std::fmod(v.phase + (1.0f - duty), 1.0f), phaseInc);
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
            // Rendered by real cycle-accurate ymfm::ym2612 in renderStereo()
            return 0.0f;
        case ChannelType::AddonFM: {
            // Authentic YM2612 4-operator FM synthesis with all 8 algorithms + feedback + per-op TL
            float fb = inst ? (inst->fmFeedback / 7.0f) * 2.2f : 0.6f;
            float m[4] = {1.0f, 2.0f, 1.0f, 1.0f};
            float tl[4] = {1.0f, 1.0f, 1.0f, 1.0f};
            if (inst) {
                for (int op = 0; op < 4; ++op) {
                    m[op] = (inst->fmOps[op].mult == 0) ? 0.5f : static_cast<float>(inst->fmOps[op].mult);
                    tl[op] = std::pow(10.0f, (-0.75f * inst->fmOps[op].tl) / 20.0f);
                }
            }

            float p0 = v.modPhase[0] * kTwoPi;
            float p1 = v.modPhase[1] * kTwoPi;
            float p2 = v.modPhase[2] * kTwoPi;
            float p3 = v.modPhase[3] * kTwoPi;

            float op1 = std::sin(p0 + fb * v.fmPrev) * tl[0];
            v.fmPrev = op1;
            float op2 = 0.0f, op3 = 0.0f, op4 = 0.0f;

            int algo = inst ? (inst->fmAlgorithm & 7) : 4;
            switch (algo) {
                case 0: // 1 -> 2 -> 3 -> 4
                    op2 = std::sin(p1 + op1 * 2.5f * v.env) * tl[1];
                    op3 = std::sin(p2 + op2 * 2.2f * v.env) * tl[2];
                    op4 = std::sin(p3 + op3 * 1.8f) * tl[3];
                    sample = op4;
                    break;
                case 1: // (1 + 2) -> 3 -> 4
                    op2 = std::sin(p1) * tl[1];
                    op3 = std::sin(p2 + (op1 + op2) * 1.6f * v.env) * tl[2];
                    op4 = std::sin(p3 + op3 * 1.8f) * tl[3];
                    sample = op4;
                    break;
                case 2: // (1 + (2 -> 3)) -> 4
                    op2 = std::sin(p1) * tl[1];
                    op3 = std::sin(p2 + op2 * 2.0f * v.env) * tl[2];
                    op4 = std::sin(p3 + (op1 + op3) * 1.5f * v.env) * tl[3];
                    sample = op4;
                    break;
                case 3: // ((1 -> 2) + 3) -> 4
                    op2 = std::sin(p1 + op1 * 2.2f * v.env) * tl[1];
                    op3 = std::sin(p2) * tl[2];
                    op4 = std::sin(p3 + (op2 + op3) * 1.6f * v.env) * tl[3];
                    sample = op4;
                    break;
                case 4: // (1 -> 2) + (3 -> 4)
                    op2 = std::sin(p1 + op1 * 2.2f * v.env) * tl[1];
                    op3 = std::sin(p2) * tl[2];
                    op4 = std::sin(p3 + op3 * 1.8f * v.env) * tl[3];
                    sample = (op2 + op4) * 0.5f;
                    break;
                case 5: // 1 -> (2 + 3 + 4)
                    op2 = std::sin(p1 + op1 * 2.0f * v.env) * tl[1];
                    op3 = std::sin(p2 + op1 * 1.8f * v.env) * tl[2];
                    op4 = std::sin(p3 + op1 * 1.6f * v.env) * tl[3];
                    sample = (op2 + op3 + op4) * 0.34f;
                    break;
                case 6: // (1 -> 2) + 3 + 4
                    op2 = std::sin(p1 + op1 * 2.2f * v.env) * tl[1];
                    op3 = std::sin(p2) * tl[2];
                    op4 = std::sin(p3) * tl[3];
                    sample = (op2 + op3 + op4) * 0.34f;
                    break;
                case 7: // 1 + 2 + 3 + 4 (additive)
                default:
                    op2 = std::sin(p1) * tl[1];
                    op3 = std::sin(p2) * tl[2];
                    op4 = std::sin(p3) * tl[3];
                    sample = (op1 + op2 + op3 + op4) * 0.25f;
                    break;
            }

            // Slight 9-bit YM2612 DAC stepping for authentic Sega crunch
            sample = std::round(sample * 256.0f) / 256.0f;

            for (int op = 0; op < 4; ++op) {
                v.modPhase[op] = std::fmod(v.modPhase[op] + phaseInc * m[op], 1.0f);
            }
            return sample * v.env * v.velocity * 0.32f;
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
            if (samplesUntilNextTick_ <= 0.0) {
                processTick();
                samplesUntilNextTick_ += sampleRate_ / 60.0; // NTSC 60Hz tick
            }
            samplesUntilNextRow_ -= 1.0;
            samplesUntilNextTick_ -= 1.0;
        }

        float mixL = 0.0f;
        float mixR = 0.0f;

        if (song_) {
            for (size_t ch = 0; ch < voices_.size(); ++ch) {
                float s = renderVoice(static_cast<int>(ch), dt);
                float pan = voices_[ch].hasPanOverride
                    ? voices_[ch].panOverride
                    : (song_->channels[ch].pan / 100.0f);
                float gainL = std::clamp(0.5f * (1.0f - pan), 0.0f, 1.0f);
                float gainR = std::clamp(0.5f * (1.0f + pan), 0.0f, 1.0f);
                mixL += s * gainL * 1.4f;
                mixR += s * gainR * 1.4f;
            }
            if (song_->console == ConsoleType::Genesis && ym2612_) {
                ym2612_->renderAdd(&mixL, &mixR, 1, 1.35f);
            }
        }

        mixL = std::clamp(mixL, -1.0f, 1.0f);
        mixR = std::clamp(mixR, -1.0f, 1.0f);

        // Console-specific final hardware output stage
        if (song_ && song_->console == ConsoleType::SNES) {
            // SNES S-DSP stereo echo ring buffer with 8-tap low-pass FIR filter
            static constexpr float kFir[8] = {0.06f, 0.14f, 0.22f, 0.16f, 0.08f, -0.02f, -0.02f, 0.01f};
            firHistL_[firIdx_] = echoL_[echoPos_];
            firHistR_[firIdx_] = echoR_[echoPos_];
            float fL = 0.0f, fR = 0.0f;
            for (int t = 0; t < 8; ++t) {
                int idx = (firIdx_ - t) & 7;
                fL += firHistL_[idx] * kFir[t];
                fR += firHistR_[idx] * kFir[t];
            }
            firIdx_ = (firIdx_ + 1) & 7;
            echoL_[echoPos_] = std::clamp(mixL * 0.55f + fR * 0.45f, -1.0f, 1.0f);
            echoR_[echoPos_] = std::clamp(mixR * 0.55f + fL * 0.45f, -1.0f, 1.0f);
            echoPos_ = (echoPos_ + 1) % kEchoBufSize;
            mixL = std::clamp(mixL + fL * 0.35f, -1.0f, 1.0f);
            mixR = std::clamp(mixR + fR * 0.35f, -1.0f, 1.0f);
        } else if (song_ && song_->console == ConsoleType::NES) {
            // NES 2A03 non-linear DAC saturation curve
            auto nl = [](float x) {
                float ax = std::fabs(x);
                float y = ax / (ax + 0.55f) * 1.45f;
                return (x < 0.0f) ? -y : y;
            };
            mixL = std::clamp(nl(mixL), -1.0f, 1.0f);
            mixR = std::clamp(nl(mixR), -1.0f, 1.0f);
        }

        int16_t sL = static_cast<int16_t>(mixL * 32000.0f);
        int16_t sR = static_cast<int16_t>(mixR * 32000.0f);
        outBuffer[i * 2 + 0] = sL;
        outBuffer[i * 2 + 1] = sR;

        scope_[scopeWrite_] = static_cast<int16_t>((static_cast<int32_t>(sL) + sR) / 2);
        scopeWrite_ = (scopeWrite_ + 1) & 255;
    }
}

} // namespace chippy
