#pragma once

#include "Types.h"
#include <cstdint>
#include <memory>

namespace chippy {

// Real cycle-accurate Sega Genesis YM2612 (OPN2) powered by Aaron Giles' ymfm.
class Ym2612Core {
public:
    explicit Ym2612Core(int outputSampleRate = 44100);
    ~Ym2612Core();

    void reset();
    void writeReg(uint8_t port, uint8_t reg, uint8_t val);
    void loadPatch(int ch, const Instrument& inst, int8_t pan = 0);
    void noteOn(int ch, uint8_t midiNote, uint8_t velocity = 127);
    void noteOff(int ch);

    // Renders stereo 16-bit samples added into (outL, outR) at outputSampleRate
    void renderAdd(float* outL, float* outR, int frameCount, float gain = 1.0f);

private:
    struct Impl;
    std::unique_ptr<Impl> impl_;
};

} // namespace chippy
