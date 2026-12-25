#pragma once

#include "Types.h"
#include "Ym2612Core.h"
#include <vector>
#include <cstdint>
#include <memory>

namespace chippy {

struct VoiceState {
    bool active = false;
    uint8_t note = 0;
    uint8_t targetNote = 0;
    uint8_t instrument = 0;
    float baseFreq = 440.0f;
    float freq = 440.0f;
    float phase = 0.0f;
    float modPhase[4] = {0, 0, 0, 0};
    float fmPrev = 0.0f;
    float env = 0.0f;
    float envStageTime = 0.0f;
    int envStage = 0; // 0=atk, 1=dec, 2=sus, 3=rel
    float velocity = 1.0f;
    uint16_t lfsr = 0x7FFF;
    float noiseTimer = 0.0f;
    float lastNoise = 0.0f;
    double samplePos = 0.0;
    uint8_t dpcmLevel = 64;

    // Hardware tracker effects state
    uint8_t effect = 0;
    uint8_t effectParam = 0;
    uint8_t dutyOverride = 255; // 255 = use instrument duty
    float vibPhase = 0.0f;
    float panOverride = 0.0f;
    bool hasPanOverride = false;
};

class ChipEngine {
public:
    explicit ChipEngine(int sampleRate = 44100);

    void setSong(Song* song);
    void setPlaying(bool playing);
    bool isPlaying() const { return playing_; }
    void setPosition(int orderIdx, int row);
    int currentOrder() const { return orderIdx_; }
    int currentRow() const { return row_; }
    int sampleRate() const { return sampleRate_; }

    // Renders interleaved 16-bit stereo PCM into outBuffer (frameCount * 2 int16_t samples)
    void renderStereo(int16_t* outBuffer, int frameCount);

    // Audition a single note immediately on a channel (for live piano keyboard entry)
    void triggerNotePreview(int chIdx, uint8_t note, uint8_t instIdx);

    // Recent mono waveform for the pixel-art oscilloscope (last 256 samples)
    const std::array<int16_t, 256>& getScopeBuffer() const { return scope_; }

private:
    void triggerRow();
    void processTick();
    float renderVoice(int chIdx, float dt);
    static float midiNoteToFreq(uint8_t note);
    static float polyBlep(float t, float dt);

    int sampleRate_;
    Song* song_ = nullptr;
    bool playing_ = false;
    int orderIdx_ = 0;
    int row_ = 0;
    double samplesUntilNextRow_ = 0.0;
    double samplesUntilNextTick_ = 0.0;
    int tickInRow_ = 0;

    std::vector<VoiceState> voices_;
    std::array<int16_t, 256> scope_{};
    int scopeWrite_ = 0;

    // SNES S-DSP stereo echo / reverb ring buffer (with 8-tap FIR filter)
    static constexpr size_t kEchoBufSize = 16384; // ~370ms at 44.1kHz
    std::vector<float> echoL_;
    std::vector<float> echoR_;
    size_t echoPos_ = 0;
    float firHistL_[8] = {};
    float firHistR_[8] = {};
    int firIdx_ = 0;

    // Real cycle-accurate Sega Genesis YM2612 (powered by ymfm)
    std::unique_ptr<Ym2612Core> ym2612_;
};

} // namespace chippy
