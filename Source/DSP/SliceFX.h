#pragma once

#include <algorithm>
#include <array>
#include <cmath>
#include <cstdint>

namespace SliceChaos {

enum class SliceFXType : uint8_t {
    None = 0,
    DistortionFold,
    Bitcrush,
    FilterLP,
    FilterBP,
    FilterNotch,
    RingMod,
    CombDelay,
    Count
};

inline const char* fxTypeShortName(SliceFXType type) {
    switch (type) {
        case SliceFXType::None:           return "---";
        case SliceFXType::DistortionFold: return "FLD";
        case SliceFXType::Bitcrush:       return "BIT";
        case SliceFXType::FilterLP:       return "LPF";
        case SliceFXType::FilterBP:       return "BPF";
        case SliceFXType::FilterNotch:    return "NTC";
        case SliceFXType::RingMod:        return "RNG";
        case SliceFXType::CombDelay:      return "CMB";
        default:                          return "---";
    }
}

/**
 * Per-slice dubstep FX processor (zero heap allocations).
 * Implements:
 *  - Waveshaper / Hard-Soft Distortion & Foldback
 *  - Bitcrusher & Sample-Rate Reduction
 *  - Cytomic/Chamberlin State-Variable Filter (LP / BP / Notch)
 *  - Metallic Ring Modulator
 *  - Short Comb Resonator / Metallic Slap Delay (riddim/dubstep tails)
 */
class SliceFX {
public:
    static constexpr size_t kMaxCombSamples = 4096;
    static constexpr size_t kCombMask = kMaxCombSamples - 1;
    static constexpr float kTwoPi = 6.28318530717958647692f;

    void prepare(double sampleRate) {
        sampleRate_ = (sampleRate > 1.0) ? static_cast<float>(sampleRate) : 44100.0f;
        reset();
    }

    void reset() {
        svfLowL_ = svfBandL_ = 0.0f;
        svfLowR_ = svfBandR_ = 0.0f;
        crushHoldL_ = crushHoldR_ = 0.0f;
        crushCounter_ = 0;
        ringPhase_ = 0.0f;
        combBufL_.fill(0.0f);
        combBufR_.fill(0.0f);
        combWrite_ = 0;
    }

    void processStereo(SliceFXType type, float intensity, float sliceProgress,
                       float paramA, float& left, float& right) {
        if (type == SliceFXType::None || intensity <= 0.001f) {
            return;
        }

        const float dryL = left;
        const float dryR = right;
        float wetL = dryL;
        float wetR = dryR;

        const float amt = std::clamp(intensity, 0.0f, 1.0f);

        switch (type) {
            case SliceFXType::DistortionFold: {
                // Combines soft tanh saturation with wavefolding for heavy dubstep grit
                const float drive = 1.0f + amt * (6.0f + paramA * 10.0f);
                wetL = wavefold(std::tanh(dryL * drive * 0.55f) * (1.0f + amt * 1.4f));
                wetR = wavefold(std::tanh(dryR * drive * 0.55f) * (1.0f + amt * 1.4f));
                // Compensate makeup gain smoothly
                const float makeup = 0.72f;
                wetL *= makeup;
                wetR *= makeup;
                break;
            }
            case SliceFXType::Bitcrush: {
                // Sample-rate reduction + bit-depth quantization
                const int downsample = 1 + static_cast<int>(amt * (12.0f + paramA * 18.0f));
                const float bits = std::clamp(16.0f - amt * 11.5f, 3.0f, 16.0f);
                const float levels = std::pow(2.0f, bits);

                if (crushCounter_ <= 0) {
                    crushHoldL_ = std::round(dryL * levels) / levels;
                    crushHoldR_ = std::round(dryR * levels) / levels;
                    crushCounter_ = downsample;
                }
                --crushCounter_;
                wetL = crushHoldL_;
                wetR = crushHoldR_;
                break;
            }
            case SliceFXType::FilterLP:
            case SliceFXType::FilterBP:
            case SliceFXType::FilterNotch: {
                // Sweepable resonant SVF filter modulated across slice progress
                const float sweep = (paramA > 0.5f) ? sliceProgress : (1.0f - sliceProgress);
                const float minHz = (type == SliceFXType::FilterLP) ? 140.0f : 260.0f;
                const float maxHz = 6500.0f;
                const float baseCutoff = minHz + std::pow(sweep, 1.6f) * (maxHz - minHz) * (0.35f + 0.65f * amt);
                const float clampedHz = std::clamp(baseCutoff, 80.0f, sampleRate_ * 0.42f);
                const float f = 2.0f * std::sin(3.14159265f * clampedHz / sampleRate_);
                const float q = std::clamp(1.0f - (0.35f + amt * 0.55f), 0.10f, 0.85f);

                // Left channel SVF
                const float hpL = dryL - svfLowL_ - q * svfBandL_;
                svfBandL_ = std::clamp(svfBandL_ + f * hpL, -4.0f, 4.0f);
                svfLowL_  = std::clamp(svfLowL_ + f * svfBandL_, -4.0f, 4.0f);

                // Right channel SVF
                const float hpR = dryR - svfLowR_ - q * svfBandR_;
                svfBandR_ = std::clamp(svfBandR_ + f * hpR, -4.0f, 4.0f);
                svfLowR_  = std::clamp(svfLowR_ + f * svfBandR_, -4.0f, 4.0f);

                if (type == SliceFXType::FilterLP) {
                    wetL = svfLowL_;
                    wetR = svfLowR_;
                } else if (type == SliceFXType::FilterBP) {
                    wetL = svfBandL_ * 1.4f;
                    wetR = svfBandR_ * 1.4f;
                } else {
                    wetL = hpL + svfLowL_;
                    wetR = hpR + svfLowR_;
                }
                break;
            }
            case SliceFXType::RingMod: {
                // Metallic harmonic ring mod tuned for dubstep midrange
                const float freqHz = 55.0f + paramA * 680.0f + amt * 180.0f;
                const float mod = std::sin(ringPhase_);
                ringPhase_ += kTwoPi * freqHz / sampleRate_;
                if (ringPhase_ >= kTwoPi) ringPhase_ -= kTwoPi;

                wetL = dryL * mod * (1.0f + 0.35f * amt);
                wetR = dryR * mod * (1.0f + 0.35f * amt);
                break;
            }
            case SliceFXType::CombDelay: {
                // Short metallic comb resonator (4–32 ms) for riddim/growl resonance
                const float delayMs = 4.0f + paramA * 26.0f;
                const size_t delaySamples = static_cast<size_t>(
                    std::clamp(delayMs * 0.001f * sampleRate_, 8.0f, static_cast<float>(kMaxCombSamples - 2)));
                const size_t readIdx = (combWrite_ + kMaxCombSamples - delaySamples) & kCombMask;

                const float fb = std::clamp(0.45f + amt * 0.44f, 0.0f, 0.89f);
                const float delayedL = combBufL_[readIdx];
                const float delayedR = combBufR_[readIdx];

                combBufL_[combWrite_] = std::tanh(dryL + delayedL * fb);
                combBufR_[combWrite_] = std::tanh(dryR + delayedR * fb);
                combWrite_ = (combWrite_ + 1) & kCombMask;

                wetL = (dryL + delayedL) * 0.65f;
                wetR = (dryR + delayedR) * 0.65f;
                break;
            }
            default:
                break;
        }

        left  = dryL + (wetL - dryL) * amt;
        right = dryR + (wetR - dryR) * amt;
    }

private:
    static float wavefold(float x) {
        // Fast continuous sine-like triangle foldback without hard discontinuities
        const float folded = std::clamp(x, -3.0f, 3.0f);
        if (folded > 1.0f)  return 2.0f - folded;
        if (folded < -1.0f) return -2.0f - folded;
        return folded;
    }

    float sampleRate_ = 44100.0f;
    float svfLowL_ = 0.0f, svfBandL_ = 0.0f;
    float svfLowR_ = 0.0f, svfBandR_ = 0.0f;
    float crushHoldL_ = 0.0f, crushHoldR_ = 0.0f;
    int crushCounter_ = 0;
    float ringPhase_ = 0.0f;
    std::array<float, kMaxCombSamples> combBufL_{};
    std::array<float, kMaxCombSamples> combBufR_{};
    size_t combWrite_ = 0;
};

} // namespace SliceChaos
