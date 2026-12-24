#pragma once

#include <algorithm>
#include <array>
#include <cmath>
#include <cstdint>
#include <string>

namespace SliceChaos {

enum class FilterMode : uint8_t {
    LP = 0,
    BP,
    Notch,
    Count
};

// Multi-FX bitmask flags — multiple effects can be stacked per slice!
namespace FXBit {
    inline constexpr uint32_t None      = 0u;
    inline constexpr uint32_t Fold      = 1u << 0; // FLD: Distortion / Wavefold
    inline constexpr uint32_t Bitcrush  = 1u << 1; // BIT: Sample-rate + bit reduction
    inline constexpr uint32_t Filter    = 1u << 2; // FLT: Resonant SVF (LP/BP/Notch)
    inline constexpr uint32_t RingMod   = 1u << 3; // RNG: Metallic ring modulator
    inline constexpr uint32_t CombDelay = 1u << 4; // CMB: Short riddim comb resonator
}

inline const char* filterModeShortName(FilterMode mode) {
    switch (mode) {
        case FilterMode::LP:    return "LPF";
        case FilterMode::BP:    return "BPF";
        case FilterMode::Notch: return "NTC";
        default:                return "LPF";
    }
}

inline int countActiveFx(uint32_t fxMask) {
    int c = 0;
    if (fxMask & FXBit::Fold)      ++c;
    if (fxMask & FXBit::Bitcrush)  ++c;
    if (fxMask & FXBit::Filter)    ++c;
    if (fxMask & FXBit::RingMod)   ++c;
    if (fxMask & FXBit::CombDelay) ++c;
    return c;
}

inline std::string fxMaskShortLabel(uint32_t fxMask, FilterMode filterMode) {
    if (fxMask == FXBit::None) return "---";
    const int n = countActiveFx(fxMask);
    if (n > 1) {
        std::string s;
        if (fxMask & FXBit::Fold)      s += "F";
        if (fxMask & FXBit::Bitcrush)  s += "B";
        if (fxMask & FXBit::Filter)    s += (filterMode == FilterMode::LP ? "L" : (filterMode == FilterMode::BP ? "P" : "N"));
        if (fxMask & FXBit::RingMod)   s += "R";
        if (fxMask & FXBit::CombDelay) s += "C";
        return s + "+";
    }
    if (fxMask & FXBit::Fold)      return "FLD";
    if (fxMask & FXBit::Bitcrush)  return "BIT";
    if (fxMask & FXBit::Filter)    return filterModeShortName(filterMode);
    if (fxMask & FXBit::RingMod)   return "RNG";
    if (fxMask & FXBit::CombDelay) return "CMB";
    return "---";
}

/**
 * Multi-FX per-slice dubstep processor (zero heap allocations).
 * Processes any combination of enabled FX bits cleanly in series with safe gain staging:
 *   1. Foldback / Distortion (FLD)
 *   2. Bitcrusher & SRR (BIT)
 *   3. Resonant SVF Filter (LPF / BPF / Notch)
 *   4. Metallic Ring Modulator (RNG)
 *   5. Short Comb Resonator Delay (CMB)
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

    void processStereo(uint32_t fxMask, FilterMode filterMode,
                       float intensity, float sliceProgress,
                       float paramA, float& left, float& right) {
        if (fxMask == FXBit::None || intensity <= 0.001f) {
            return;
        }

        const float dryL = left;
        const float dryR = right;
        float wetL = dryL;
        float wetR = dryR;

        const float amt = std::clamp(intensity, 0.0f, 1.0f);
        const int activeCount = countActiveFx(fxMask);

        // 1. Foldback / Soft-Hard Distortion
        if (fxMask & FXBit::Fold) {
            const float drive = 1.0f + amt * (5.5f + paramA * 9.0f);
            wetL = wavefold(std::tanh(wetL * drive * 0.52f) * (1.0f + amt * 1.3f)) * 0.78f;
            wetR = wavefold(std::tanh(wetR * drive * 0.52f) * (1.0f + amt * 1.3f)) * 0.78f;
        }

        // 2. Bitcrusher / Sample-Rate Reduction
        if (fxMask & FXBit::Bitcrush) {
            const int downsample = 1 + static_cast<int>(amt * (10.0f + paramA * 16.0f));
            const float bits = std::clamp(16.0f - amt * 11.0f, 3.0f, 16.0f);
            const float levels = std::pow(2.0f, bits);

            if (crushCounter_ <= 0) {
                crushHoldL_ = std::round(wetL * levels) / levels;
                crushHoldR_ = std::round(wetR * levels) / levels;
                crushCounter_ = downsample;
            }
            --crushCounter_;
            wetL = crushHoldL_;
            wetR = crushHoldR_;
        }

        // 3. Resonant SVF Filter (LP / BP / Notch)
        if (fxMask & FXBit::Filter) {
            const float sweep = (paramA > 0.5f) ? sliceProgress : (1.0f - sliceProgress);
            const float minHz = (filterMode == FilterMode::LP) ? 140.0f : 260.0f;
            const float maxHz = 6500.0f;
            const float baseCutoff = minHz + std::pow(sweep, 1.6f) * (maxHz - minHz) * (0.35f + 0.65f * amt);
            const float clampedHz = std::clamp(baseCutoff, 80.0f, sampleRate_ * 0.42f);
            const float f = 2.0f * std::sin(3.14159265f * clampedHz / sampleRate_);
            const float q = std::clamp(1.0f - (0.35f + amt * 0.52f), 0.12f, 0.85f);

            const float hpL = wetL - svfLowL_ - q * svfBandL_;
            svfBandL_ = std::clamp(svfBandL_ + f * hpL, -3.5f, 3.5f);
            svfLowL_  = std::clamp(svfLowL_ + f * svfBandL_, -3.5f, 3.5f);

            const float hpR = wetR - svfLowR_ - q * svfBandR_;
            svfBandR_ = std::clamp(svfBandR_ + f * hpR, -3.5f, 3.5f);
            svfLowR_  = std::clamp(svfLowR_ + f * svfBandR_, -3.5f, 3.5f);

            if (filterMode == FilterMode::LP) {
                wetL = svfLowL_;
                wetR = svfLowR_;
            } else if (filterMode == FilterMode::BP) {
                wetL = svfBandL_ * 1.35f;
                wetR = svfBandR_ * 1.35f;
            } else {
                wetL = hpL + svfLowL_;
                wetR = hpR + svfLowR_;
            }
        }

        // 4. Metallic Ring Modulator
        if (fxMask & FXBit::RingMod) {
            const float freqHz = 55.0f + paramA * 680.0f + amt * 180.0f;
            const float mod = std::sin(ringPhase_);
            ringPhase_ += kTwoPi * freqHz / sampleRate_;
            if (ringPhase_ >= kTwoPi) ringPhase_ -= kTwoPi;

            wetL = wetL * mod * (1.0f + 0.25f * amt);
            wetR = wetR * mod * (1.0f + 0.25f * amt);
        }

        // 5. Short Comb Resonator Delay (riddim/dubstep tails)
        if (fxMask & FXBit::CombDelay) {
            const float delayMs = 4.0f + paramA * 26.0f;
            const size_t delaySamples = static_cast<size_t>(
                std::clamp(delayMs * 0.001f * sampleRate_, 8.0f, static_cast<float>(kMaxCombSamples - 2)));
            const size_t readIdx = (combWrite_ + kMaxCombSamples - delaySamples) & kCombMask;

            const float fb = std::clamp(0.45f + amt * 0.42f, 0.0f, 0.87f);
            const float delayedL = combBufL_[readIdx];
            const float delayedR = combBufR_[readIdx];

            combBufL_[combWrite_] = std::tanh(wetL + delayedL * fb);
            combBufR_[combWrite_] = std::tanh(wetR + delayedR * fb);
            combWrite_ = (combWrite_ + 1) & kCombMask;

            wetL = (wetL + delayedL) * 0.65f;
            wetR = (wetR + delayedR) * 0.65f;
        }

        // Safe gain staging when multiple FX are stacked
        if (activeCount > 1) {
            const float comp = 1.0f / std::sqrt(1.0f + 0.22f * static_cast<float>(activeCount - 1));
            wetL = std::tanh(wetL * comp * 1.15f);
            wetR = std::tanh(wetR * comp * 1.15f);
        }

        left  = dryL + (wetL - dryL) * amt;
        right = dryR + (wetR - dryR) * amt;
    }

private:
    static float wavefold(float x) {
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
