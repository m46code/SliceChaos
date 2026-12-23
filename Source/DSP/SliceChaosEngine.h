#pragma once

#include "PitchShifter.h"
#include "SliceFX.h"

#include <array>
#include <atomic>
#include <cstdint>
#include <vector>

namespace SliceChaos {

enum class SliceDivision : int {
    Half = 0,       // 1/2
    Quarter,        // 1/4
    Eighth,         // 1/8
    EighthTriplet,  // 1/8T
    Sixteenth,      // 1/16
    SixteenthTrip,  // 1/16T
    ThirtySecond,   // 1/32
    Count
};

enum class PitchScale : int {
    Chromatic = 0,
    OctaveFifths,
    MinorPentatonic,
    Free,
    Count
};

struct SliceInfo {
    int sourceSlice = 0;       // Which slice index from the captured loop is played
    float pitchSemitones = 0.0f;
    bool reversed = false;
    bool repeated = false;
    SliceFXType fxType = SliceFXType::None;
    float fxParamA = 0.5f;     // Random per-slice FX timbre variation [0, 1]
    float fxIntensity = 0.0f;  // Effective intensity for this slice
};

struct EngineParams {
    double hostBpm = 140.0;
    double hostPpq = 0.0;
    bool hostPlaying = false;

    double internalBpm = 140.0;
    bool syncToHost = true;

    SliceDivision division = SliceDivision::Sixteenth;
    int loopBeats = 4;             // 1, 2, or 4 beats (1 bar = 4 beats in 4/4)

    float shuffleChance = 0.65f;   // [0..1]
    float repeatChance = 0.25f;    // [0..1]
    float reverseChance = 0.20f;   // [0..1]

    float pitchRange = 12.0f;      // [0..24] semitones
    float pitchChance = 0.60f;     // [0..1]
    PitchScale pitchScale = PitchScale::OctaveFifths;

    float fxChance = 0.55f;        // [0..1]
    float fxIntensity = 0.70f;     // [0..1]

    float declickMs = 6.0f;        // [2..20] ms anti-click micro-fade envelope
    float dryWet = 1.0f;           // [0..1]
    float outputGainDb = 0.0f;     // [-24..+12] dB

    uint32_t seed = 46140u;
    bool freezePattern = false;    // Locks current captured buffer + pattern
};

struct DisplaySnapshot {
    static constexpr int kWaveformPoints = 192;
    static constexpr int kMaxDisplaySlices = 64;

    std::array<float, kWaveformPoints> waveform{};
    std::array<SliceInfo, kMaxDisplaySlices> slices{};
    int numSlices = 16;
    int currentStep = 0;
    double currentBpm = 140.0;
    bool frozen = false;
    bool manualMode = false;
    uint32_t activeSeed = 46140u;
};

/**
 * Pure C++17 tempo-synced audio slicer, shuffler, pitch shifter, and FX engine.
 * Designed for zero heap allocation during processBlock() and lock-free manual edits.
 */
class SliceChaosEngine {
public:
    static constexpr int kMaxSlices = 64;
    // Supports down to 60 BPM @ 192 kHz for 4 beats (4 seconds * 192000 = 768,000 samples)
    static constexpr size_t kMaxBufferSamples = 768000;

    SliceChaosEngine();

    void prepare(double sampleRate, int maxBlockSize);
    void reset();

    void processStereo(const float* inL, const float* inR,
                       float* outL, float* outR,
                       int numSamples,
                       const EngineParams& params);

    // Deterministic pattern regeneration (clears manual override flag)
    void forceReshuffle(uint32_t newSeed, const EngineParams& params);

    // Lock-free manual per-slice editing API (safe to call from UI/message thread)
    void setSliceSourceIndex(int slot, int sourceIndex);
    void swapSlices(int slotA, int slotB);
    void setSliceFx(int slot, SliceFXType fx, float intensity = -1.0f);
    void setSlicePitchSemitones(int slot, float semitones);
    void setSliceReversed(int slot, bool reversed);
    bool isManualPatternActive() const { return manualOverride_.load(std::memory_order_relaxed); }

    // State persistence helpers (for DAW project/preset recall)
    void getPatternState(std::array<SliceInfo, kMaxSlices>& outSlices, int& outNumSlices, bool& outManual) const;
    void applyPatternState(const std::array<SliceInfo, kMaxSlices>& inSlices, int numSlices, bool isManual);

    // Lock-free-friendly snapshot copy for UI rendering
    DisplaySnapshot getDisplaySnapshot() const;

    static double divisionToBeats(SliceDivision div);
    static const char* divisionName(SliceDivision div);
    static const char* scaleName(PitchScale scale);
    static int computeNumSlices(int loopBeats, SliceDivision div);

private:
    struct AtomicSlice {
        std::atomic<int> sourceSlice{0};
        std::atomic<int> pitchTenths{0};     // semitones * 10
        std::atomic<bool> reversed{false};
        std::atomic<bool> repeated{false};
        std::atomic<int> fxType{0};
        std::atomic<int> fxParamAMilli{500}; // [0..1000]
        std::atomic<int> fxIntensityMilli{0}; // [0..1000]

        void store(const SliceInfo& info) {
            sourceSlice.store(info.sourceSlice, std::memory_order_relaxed);
            pitchTenths.store(static_cast<int>(std::lround(info.pitchSemitones * 10.0f)), std::memory_order_relaxed);
            reversed.store(info.reversed, std::memory_order_relaxed);
            repeated.store(info.repeated, std::memory_order_relaxed);
            fxType.store(static_cast<int>(info.fxType), std::memory_order_relaxed);
            fxParamAMilli.store(static_cast<int>(std::lround(info.fxParamA * 1000.0f)), std::memory_order_relaxed);
            fxIntensityMilli.store(static_cast<int>(std::lround(info.fxIntensity * 1000.0f)), std::memory_order_relaxed);
        }

        SliceInfo load() const {
            SliceInfo info;
            info.sourceSlice    = sourceSlice.load(std::memory_order_relaxed);
            info.pitchSemitones = static_cast<float>(pitchTenths.load(std::memory_order_relaxed)) * 0.1f;
            info.reversed       = reversed.load(std::memory_order_relaxed);
            info.repeated       = repeated.load(std::memory_order_relaxed);
            info.fxType         = static_cast<SliceFXType>(fxType.load(std::memory_order_relaxed));
            info.fxParamA       = static_cast<float>(fxParamAMilli.load(std::memory_order_relaxed)) * 0.001f;
            info.fxIntensity    = static_cast<float>(fxIntensityMilli.load(std::memory_order_relaxed)) * 0.001f;
            return info;
        }
    };

    void rebuildPattern(uint32_t seed, const EngineParams& params, int numSlices);
    static uint32_t xorshift32(uint32_t& state);
    static float randFloat(uint32_t& state);
    float quantizePitch(float rawSemitones, PitchScale scale) const;
    float softLimit(float x) const;

    double sampleRate_ = 44100.0;
    int maxBlockSize_ = 512;

    std::vector<float> captureL_;
    std::vector<float> captureR_;
    size_t loopLengthSamples_ = 44100;
    size_t writePos_ = 0;

    std::atomic<int> currentNumSlices_{16};
    std::atomic<bool> manualOverride_{false};
    int lastStepIndex_ = -1;
    uint32_t patternSeed_ = 46140u;
    bool patternDirty_ = true;

    // Cache params that affect pattern topology so changes trigger automatic reshuffle
    SliceDivision lastDivision_ = SliceDivision::Sixteenth;
    int lastLoopBeats_ = 4;
    float lastShuffle_ = -1.0f;
    float lastRepeat_ = -1.0f;
    float lastReverse_ = -1.0f;
    float lastPitchRange_ = -1.0f;
    float lastPitchChance_ = -1.0f;
    PitchScale lastPitchScale_ = PitchScale::OctaveFifths;
    float lastFxChance_ = -1.0f;
    float lastFxIntensity_ = -1.0f;

    double freeRunBeatPos_ = 0.0;
    double lastPpq_ = 0.0;

    std::array<AtomicSlice, kMaxSlices> pattern_{};
    PitchShifter pitchShifter_;
    SliceFX sliceFX_;

    // Snapshot cache updated lightly for UI
    std::array<float, DisplaySnapshot::kWaveformPoints> uiWaveform_{};
    std::atomic<int> uiCurrentStep_{0};
    std::atomic<int> uiNumSlices_{16};
    std::atomic<double> uiCurrentBpm_{140.0};
    std::atomic<bool> uiFrozen_{false};
    std::atomic<uint32_t> uiActiveSeed_{46140u};
};

} // namespace SliceChaos
