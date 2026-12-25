#include "Ym2612Core.h"
#include "ymfm_opn.h"
#include <cmath>
#include <algorithm>
#include <array>

namespace chippy {

static constexpr double kGenesisClock = 7670454.0; // NTSC YM2612 master clock

// Hardware operator register offsets inside YM2612 channel (OP1, OP3, OP2, OP4)
static constexpr uint8_t kOpOffset[4] = { 0x00, 0x08, 0x04, 0x0C };

// Exact YM2612 F-Number table for notes C..B in base octave
static constexpr uint16_t kFnumTable[12] = {
    644, 681, 722, 765, 810, 858, 910, 964, 1021, 1081, 1146, 1214
};

class Ym2612Interface : public ymfm::ymfm_interface {};

struct Ym2612Core::Impl {
    Ym2612Interface intf;
    ymfm::ym2612 chip;
    int outRate;
    double nativeRate;
    double stepRatio;
    double accum = 0.0;
    float lastL = 0.0f;
    float lastR = 0.0f;
    std::array<uint8_t, 6> opTL[4]{};

    explicit Impl(int outputSampleRate)
        : chip(intf), outRate(outputSampleRate) {
        nativeRate = static_cast<double>(chip.sample_rate(static_cast<uint32_t>(kGenesisClock)));
        stepRatio = nativeRate / static_cast<double>(outRate);
        chip.reset();
        // Disable DAC and timers by default
        chip.write_address(0x2B);
        chip.write_data(0x00);
        chip.write_address(0x27);
        chip.write_data(0x00);
    }

    void write(uint8_t port, uint8_t reg, uint8_t val) {
        if (port == 0) {
            chip.write_address(reg);
            chip.write_data(val);
        } else {
            chip.write_address_hi(reg);
            chip.write_data_hi(val);
        }
    }
};

Ym2612Core::Ym2612Core(int outputSampleRate)
    : impl_(std::make_unique<Impl>(outputSampleRate)) {}

Ym2612Core::~Ym2612Core() = default;

void Ym2612Core::reset() {
    impl_->chip.reset();
    impl_->accum = 0.0;
    impl_->lastL = 0.0f;
    impl_->lastR = 0.0f;
}

void Ym2612Core::writeReg(uint8_t port, uint8_t reg, uint8_t val) {
    impl_->write(port, reg, val);
}

void Ym2612Core::loadPatch(int ch, const Instrument& inst, int8_t pan) {
    if (ch < 0 || ch >= 6) return;
    uint8_t port = (ch >= 3) ? 1 : 0;
    uint8_t c = static_cast<uint8_t>(ch % 3);

    // Feedback (bits 3-5) & Algorithm (bits 0-2)
    uint8_t fbAlgo = static_cast<uint8_t>(((inst.fmFeedback & 7) << 3) | (inst.fmAlgorithm & 7));
    impl_->write(port, 0xB0 + c, fbAlgo);

    // L/R stereo output bits (0x80 = L, 0x40 = R)
    uint8_t lr = 0xC0;
    if (pan < -40) lr = 0x80;
    else if (pan > 40) lr = 0x40;
    impl_->write(port, 0xB4 + c, lr);

    for (int op = 0; op < 4; ++op) {
        const auto& o = inst.fmOps[op];
        uint8_t regBase = kOpOffset[op] + c;
        impl_->opTL[op][ch] = static_cast<uint8_t>(o.tl & 0x7F);

        // 0x30: DT1 (bits 4-6) | MUL (bits 0-3)
        impl_->write(port, 0x30 + regBase, static_cast<uint8_t>(((o.dt & 7) << 4) | (o.mult & 0x0F)));
        // 0x40: TL (bits 0-6)
        impl_->write(port, 0x40 + regBase, static_cast<uint8_t>(o.tl & 0x7F));
        // 0x50: RS (bits 6-7) | AR (bits 0-4)
        impl_->write(port, 0x50 + regBase, static_cast<uint8_t>((1 << 6) | (o.ar & 0x1F)));
        // 0x60: AM (bit 7) | D1R / DR (bits 0-4)
        impl_->write(port, 0x60 + regBase, static_cast<uint8_t>(o.dr & 0x1F));
        // 0x70: D2R / SR (bits 0-4)
        impl_->write(port, 0x70 + regBase, static_cast<uint8_t>(o.sr & 0x1F));
        // 0x80: D1L / SL (bits 4-7) | RR (bits 0-3)
        impl_->write(port, 0x80 + regBase, static_cast<uint8_t>(((o.sl & 0x0F) << 4) | (o.rr & 0x0F)));
        // 0x90: SSG-EG (disabled)
        impl_->write(port, 0x90 + regBase, 0x00);
    }
}

void Ym2612Core::noteOn(int ch, uint8_t midiNote, uint8_t velocity) {
    if (ch < 0 || ch >= 6) return;
    uint8_t port = (ch >= 3) ? 1 : 0;
    uint8_t c = static_cast<uint8_t>(ch % 3);

    // Key off first for clean re-trigger
    uint8_t keyCh = static_cast<uint8_t>((ch >= 3) ? (4 + c) : c);
    impl_->write(0, 0x28, keyCh);

    // Compute YM2612 Block (octave) and F-Number
    int n = std::clamp(static_cast<int>(midiNote) - 12, 0, 95);
    int block = std::clamp(n / 12, 0, 7);
    uint16_t fnum = kFnumTable[n % 12];

    // Apply velocity attenuation softly to OP4 (carrier)
    uint8_t velAtten = static_cast<uint8_t>((127 - std::min<int>(127, velocity)) / 4);
    uint8_t carrierTL = static_cast<uint8_t>(std::min<int>(127, impl_->opTL[3][ch] + velAtten));
    impl_->write(port, 0x40 + kOpOffset[3] + c, carrierTL);

    // YM2612 requires writing high byte (0xA4) BEFORE low byte (0xA0)
    impl_->write(port, 0xA4 + c, static_cast<uint8_t>(((block & 7) << 3) | ((fnum >> 8) & 7)));
    impl_->write(port, 0xA0 + c, static_cast<uint8_t>(fnum & 0xFF));

    // Key On all 4 operators (0xF0)
    impl_->write(0, 0x28, static_cast<uint8_t>(0xF0 | keyCh));
}

void Ym2612Core::noteOff(int ch) {
    if (ch < 0 || ch >= 6) return;
    uint8_t c = static_cast<uint8_t>(ch % 3);
    uint8_t keyCh = static_cast<uint8_t>((ch >= 3) ? (4 + c) : c);
    impl_->write(0, 0x28, keyCh);
}

void Ym2612Core::renderAdd(float* outL, float* outR, int frameCount, float gain) {
    ymfm::ym2612::output_data out;
    for (int i = 0; i < frameCount; ++i) {
        impl_->accum += impl_->stepRatio;
        while (impl_->accum >= 1.0) {
            impl_->accum -= 1.0;
            impl_->chip.generate(&out, 1);
            impl_->lastL = static_cast<float>(out.data[0]) / 32768.0f;
            impl_->lastR = static_cast<float>(out.data[1]) / 32768.0f;
        }
        outL[i] += impl_->lastL * gain;
        outR[i] += impl_->lastR * gain;
    }
}

} // namespace chippy
