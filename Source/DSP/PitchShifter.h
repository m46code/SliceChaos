#pragma once

#include <algorithm>
#include <array>
#include <cmath>
#include <cstddef>

namespace SliceChaos {

/**
 * Dual-head Hann-windowed granular pitch shifter (zero heap allocations).
 * Smoothly shifts pitch in semitones (-24 to +24) with click-free crossfading.
 * Suitable for aggressive dubstep bass resampling without metallic phasing artifacts.
 */
class PitchShifter {
public:
    static constexpr size_t kMaxDelaySamples = 8192; // Must be power of 2
    static constexpr size_t kDelayMask = kMaxDelaySamples - 1;
    static constexpr float kTwoPi = 6.28318530717958647692f;

    void prepare(double sampleRate) {
        sampleRate_ = (sampleRate > 1.0) ? sampleRate : 44100.0;
        // ~40ms grain window works well for punchy low-end & mid dubstep bass
        grainSize_ = static_cast<float>(std::clamp(sampleRate_ * 0.040, 256.0, 2048.0));
        reset();
    }

    void reset() {
        bufferL_.fill(0.0f);
        bufferR_.fill(0.0f);
        writePos_ = 0;
        phase_ = 0.0f;
    }

    void processStereo(float inL, float inR, float semitones, float& outL, float& outR) {
        // Write current input sample into circular buffer
        bufferL_[writePos_] = inL;
        bufferR_[writePos_] = inR;

        // Bypass quickly when pitch is essentially zero
        if (std::abs(semitones) < 0.01f) {
            outL = inL;
            outR = inR;
            writePos_ = (writePos_ + 1) & kDelayMask;
            return;
        }

        const float ratio = std::pow(2.0f, semitones / 12.0f);
        const float phaseInc = (1.0f - ratio) / grainSize_;

        // Wrap phase in [0, 1)
        phase_ += phaseInc;
        if (phase_ >= 1.0f) phase_ -= std::floor(phase_);
        if (phase_ < 0.0f)  phase_ += std::ceil(-phase_);

        // Two grain heads separated by 0.5 cycle
        const float phaseA = phase_;
        float phaseB = phase_ + 0.5f;
        if (phaseB >= 1.0f) phaseB -= 1.0f;

        // Hann window weights sum to 1.0 continuously (power-preserving crossfade)
        const float winA = 0.5f * (1.0f - std::cos(kTwoPi * phaseA));
        const float winB = 0.5f * (1.0f - std::cos(kTwoPi * phaseB));

        const float delayA = phaseA * grainSize_ + 1.0f;
        const float delayB = phaseB * grainSize_ + 1.0f;

        const float aL = readHermite(bufferL_, delayA);
        const float aR = readHermite(bufferR_, delayA);
        const float bL = readHermite(bufferL_, delayB);
        const float bR = readHermite(bufferR_, delayB);

        outL = aL * winA + bL * winB;
        outR = aR * winA + bR * winB;

        writePos_ = (writePos_ + 1) & kDelayMask;
    }

private:
    float readHermite(const std::array<float, kMaxDelaySamples>& buf, float delaySamples) const {
        const float readPos = static_cast<float>(writePos_) - delaySamples;
        const int i1 = static_cast<int>(std::floor(readPos));
        const float frac = readPos - static_cast<float>(i1);

        const float y0 = buf[static_cast<size_t>((i1 - 1) & static_cast<int>(kDelayMask))];
        const float y1 = buf[static_cast<size_t>((i1)     & static_cast<int>(kDelayMask))];
        const float y2 = buf[static_cast<size_t>((i1 + 1) & static_cast<int>(kDelayMask))];
        const float y3 = buf[static_cast<size_t>((i1 + 2) & static_cast<int>(kDelayMask))];

        // 4-point Hermite / Catmull-Rom interpolation
        const float c0 = y1;
        const float c1 = 0.5f * (y2 - y0);
        const float c2 = y0 - 2.5f * y1 + 2.0f * y2 - 0.5f * y3;
        const float c3 = 0.5f * (y3 - y0) + 1.5f * (y1 - y2);

        return ((c3 * frac + c2) * frac + c1) * frac + c0;
    }

    double sampleRate_ = 44100.0;
    float grainSize_ = 1764.0f;
    std::array<float, kMaxDelaySamples> bufferL_{};
    std::array<float, kMaxDelaySamples> bufferR_{};
    size_t writePos_ = 0;
    float phase_ = 0.0f;
};

} // namespace SliceChaos
