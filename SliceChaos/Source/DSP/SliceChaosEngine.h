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
    uint32_t activeSeed = 46140u;
};

/**
 * Pure C++17 tempo-synced audio slicer, shuffler, pitch shifter, and FX engine.
 * Designed for zero heap allocation during processBlock().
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

    // Deterministic pattern regeneration (call from message thread or audio thread safely)
    void forceReshuffle(uint32_t newSeed, const EngineParams& params);

    // Lock-free-friendly snapshot copy for UI rendering
    DisplaySnapshot getDisplaySnapshot() const;

    static double divisionToBeats(SliceDivision div);
    static const char* divisionName(SliceDivision div);
    static const char* scaleName(PitchScale scale);
    static int computeNumSlices(int loopBeats, SliceDivision div);

private:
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

    int currentNumSlices_ = 16;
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

    std::array<SliceInfo, kMaxSlices> pattern_{};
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
