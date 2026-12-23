#include "SliceChaosEngine.h"

#include <algorithm>
#include <cmath>

namespace SliceChaos {

SliceChaosEngine::SliceChaosEngine() {
    captureL_.assign(kMaxBufferSamples, 0.0f);
    captureR_.assign(kMaxBufferSamples, 0.0f);
}

void SliceChaosEngine::prepare(double sampleRate, int maxBlockSize) {
    sampleRate_ = (sampleRate > 1.0) ? sampleRate : 44100.0;
    maxBlockSize_ = std::max(1, maxBlockSize);

    // Pre-allocate once in prepare() so processStereo() is 100% allocation-free
    if (captureL_.size() != kMaxBufferSamples) {
        captureL_.assign(kMaxBufferSamples, 0.0f);
        captureR_.assign(kMaxBufferSamples, 0.0f);
    }

    pitchShifter_.prepare(sampleRate_);
    sliceFX_.prepare(sampleRate_);
    reset();
}

void SliceChaosEngine::reset() {
    std::fill(captureL_.begin(), captureL_.end(), 0.0f);
    std::fill(captureR_.begin(), captureR_.end(), 0.0f);
    uiWaveform_.fill(0.0f);
    writePos_ = 0;
    lastStepIndex_ = -1;
    freeRunBeatPos_ = 0.0;
    lastPpq_ = 0.0;
    pitchShifter_.reset();
    sliceFX_.reset();
    if (!manualOverride_.load(std::memory_order_relaxed)) {
        patternDirty_ = true;
    }
}

double SliceChaosEngine::divisionToBeats(SliceDivision div) {
    switch (div) {
        case SliceDivision::Half:          return 2.0;
        case SliceDivision::Quarter:       return 1.0;
        case SliceDivision::Eighth:        return 0.5;
        case SliceDivision::EighthTriplet: return 1.0 / 3.0;
        case SliceDivision::Sixteenth:     return 0.25;
        case SliceDivision::SixteenthTrip: return 1.0 / 6.0;
        case SliceDivision::ThirtySecond:  return 0.125;
        default:                           return 0.25;
    }
}

const char* SliceChaosEngine::divisionName(SliceDivision div) {
    switch (div) {
        case SliceDivision::Half:          return "1/2";
        case SliceDivision::Quarter:       return "1/4";
        case SliceDivision::Eighth:        return "1/8";
        case SliceDivision::EighthTriplet: return "1/8T";
        case SliceDivision::Sixteenth:     return "1/16";
        case SliceDivision::SixteenthTrip: return "1/16T";
        case SliceDivision::ThirtySecond:  return "1/32";
        default:                           return "1/16";
    }
}

const char* SliceChaosEngine::scaleName(PitchScale scale) {
    switch (scale) {
        case PitchScale::Chromatic:       return "Chromatic";
        case PitchScale::OctaveFifths:    return "Oct / 5th";
        case PitchScale::MinorPentatonic: return "Min Pent";
        case PitchScale::Free:            return "Free";
        default:                          return "Oct / 5th";
    }
}

int SliceChaosEngine::computeNumSlices(int loopBeats, SliceDivision div) {
    const double beats = divisionToBeats(div);
    const int n = static_cast<int>(std::round(static_cast<double>(std::clamp(loopBeats, 1, 4)) / beats));
    return std::clamp(n, 1, kMaxSlices);
}

uint32_t SliceChaosEngine::xorshift32(uint32_t& state) {
    uint32_t x = (state == 0u) ? 0x6D2B79F5u : state;
    x ^= x << 13;
    x ^= x >> 17;
    x ^= x << 5;
    state = x;
    return x;
}

float SliceChaosEngine::randFloat(uint32_t& state) {
    return static_cast<float>(xorshift32(state) & 0x00FFFFFFu) / static_cast<float>(0x01000000u);
}

float SliceChaosEngine::quantizePitch(float rawSemitones, PitchScale scale) const {
    if (scale == PitchScale::Free) {
        return rawSemitones;
    }

    if (scale == PitchScale::Chromatic) {
        return std::round(rawSemitones);
    }

    static constexpr int kOctFifths[] = { 0, 7 };
    static constexpr int kMinPent[]   = { 0, 3, 5, 7, 10 };

    const int* table = kOctFifths;
    int tableSize = 2;
    if (scale == PitchScale::MinorPentatonic) {
        table = kMinPent;
        tableSize = 5;
    }

    const int rounded = static_cast<int>(std::round(rawSemitones));
    const int octave = static_cast<int>(std::floor(static_cast<double>(rounded) / 12.0));
    int noteInOctave = rounded - octave * 12;
    if (noteInOctave < 0) noteInOctave += 12;

    int bestNote = table[0];
    int bestDist = 100;
    for (int i = 0; i < tableSize; ++i) {
        const int d = std::abs(noteInOctave - table[i]);
        if (d < bestDist) {
            bestDist = d;
            bestNote = table[i];
        }
    }
    return static_cast<float>(octave * 12 + bestNote);
}

void SliceChaosEngine::rebuildPattern(uint32_t seed, const EngineParams& params, int numSlices) {
    uint32_t rng = (seed == 0u) ? 46140u : seed;
    const int safeSlices = std::clamp(numSlices, 1, kMaxSlices);
    int prevSource = 0;

    for (int i = 0; i < safeSlices; ++i) {
        SliceInfo info{};

        // 1. Slice source selection (shuffle & stutter repeat)
        if (i > 0 && randFloat(rng) < params.repeatChance) {
            info.sourceSlice = prevSource;
            info.repeated = true;
        } else if (randFloat(rng) < params.shuffleChance) {
            info.sourceSlice = static_cast<int>(xorshift32(rng) % static_cast<uint32_t>(safeSlices));
        } else {
            info.sourceSlice = i;
        }
        prevSource = info.sourceSlice;

        // 2. Reverse probability
        info.reversed = (randFloat(rng) < params.reverseChance);

        // 3. Per-slice pitch offset
        if (params.pitchRange > 0.01f && randFloat(rng) < params.pitchChance) {
            const float raw = (randFloat(rng) * 2.0f - 1.0f) * params.pitchRange;
            info.pitchSemitones = std::clamp(quantizePitch(raw, params.pitchScale), -24.0f, 24.0f);
        } else {
            info.pitchSemitones = 0.0f;
        }

        // 4. Per-slice dubstep FX selection
        if (params.fxIntensity > 0.001f && randFloat(rng) < params.fxChance) {
            const uint32_t fxCount = static_cast<uint32_t>(SliceFXType::Count) - 1u;
            const uint32_t pick = 1u + (xorshift32(rng) % fxCount);
            info.fxType = static_cast<SliceFXType>(pick);
            info.fxParamA = randFloat(rng);
            info.fxIntensity = params.fxIntensity * (0.60f + 0.40f * randFloat(rng));
        } else {
            info.fxType = SliceFXType::None;
            info.fxParamA = 0.5f;
            info.fxIntensity = 0.0f;
        }

        pattern_[static_cast<size_t>(i)].store(info);
    }

    patternSeed_ = seed;
    currentNumSlices_.store(safeSlices, std::memory_order_relaxed);
    manualOverride_.store(false, std::memory_order_relaxed);
    uiActiveSeed_.store(seed, std::memory_order_relaxed);
    uiNumSlices_.store(safeSlices, std::memory_order_relaxed);

    lastDivision_    = params.division;
    lastLoopBeats_   = params.loopBeats;
    lastShuffle_     = params.shuffleChance;
    lastRepeat_      = params.repeatChance;
    lastReverse_     = params.reverseChance;
    lastPitchRange_  = params.pitchRange;
    lastPitchChance_ = params.pitchChance;
    lastPitchScale_  = params.pitchScale;
    lastFxChance_    = params.fxChance;
    lastFxIntensity_ = params.fxIntensity;
    patternDirty_    = false;
}

void SliceChaosEngine::forceReshuffle(uint32_t newSeed, const EngineParams& params) {
    const int numSlices = computeNumSlices(params.loopBeats, params.division);
    rebuildPattern(newSeed, params, numSlices);
}

void SliceChaosEngine::setSliceSourceIndex(int slot, int sourceIndex) {
    const int numSlices = std::clamp(currentNumSlices_.load(std::memory_order_relaxed), 1, kMaxSlices);
    if (slot < 0 || slot >= numSlices) return;

    const int safeSrc = std::clamp(sourceIndex, 0, numSlices - 1);
    pattern_[static_cast<size_t>(slot)].sourceSlice.store(safeSrc, std::memory_order_relaxed);
    pattern_[static_cast<size_t>(slot)].repeated.store(false, std::memory_order_relaxed);
    manualOverride_.store(true, std::memory_order_relaxed);
}

void SliceChaosEngine::swapSlices(int slotA, int slotB) {
    const int numSlices = std::clamp(currentNumSlices_.load(std::memory_order_relaxed), 1, kMaxSlices);
    if (slotA < 0 || slotA >= numSlices || slotB < 0 || slotB >= numSlices || slotA == slotB) return;

    const SliceInfo a = pattern_[static_cast<size_t>(slotA)].load();
    const SliceInfo b = pattern_[static_cast<size_t>(slotB)].load();
    pattern_[static_cast<size_t>(slotA)].store(b);
    pattern_[static_cast<size_t>(slotB)].store(a);
    manualOverride_.store(true, std::memory_order_relaxed);
}

void SliceChaosEngine::setSliceFx(int slot, SliceFXType fx, float intensity) {
    const int numSlices = std::clamp(currentNumSlices_.load(std::memory_order_relaxed), 1, kMaxSlices);
    if (slot < 0 || slot >= numSlices) return;

    const int fxInt = std::clamp(static_cast<int>(fx), 0, static_cast<int>(SliceFXType::Count) - 1);
    auto& s = pattern_[static_cast<size_t>(slot)];
    s.fxType.store(fxInt, std::memory_order_relaxed);

    if (static_cast<SliceFXType>(fxInt) == SliceFXType::None) {
        s.fxIntensityMilli.store(0, std::memory_order_relaxed);
    } else if (intensity >= 0.0f) {
        s.fxIntensityMilli.store(static_cast<int>(std::lround(std::clamp(intensity, 0.0f, 1.0f) * 1000.0f)),
                                 std::memory_order_relaxed);
    } else if (s.fxIntensityMilli.load(std::memory_order_relaxed) < 200) {
        // Ensure manually selected FX is immediately audible
        s.fxIntensityMilli.store(750, std::memory_order_relaxed);
    }
    manualOverride_.store(true, std::memory_order_relaxed);
}

void SliceChaosEngine::setSlicePitchSemitones(int slot, float semitones) {
    const int numSlices = std::clamp(currentNumSlices_.load(std::memory_order_relaxed), 1, kMaxSlices);
    if (slot < 0 || slot >= numSlices) return;

    const float clamped = std::clamp(semitones, -24.0f, 24.0f);
    pattern_[static_cast<size_t>(slot)].pitchTenths.store(
        static_cast<int>(std::lround(clamped * 10.0f)), std::memory_order_relaxed);
    manualOverride_.store(true, std::memory_order_relaxed);
}

void SliceChaosEngine::setSliceReversed(int slot, bool reversed) {
    const int numSlices = std::clamp(currentNumSlices_.load(std::memory_order_relaxed), 1, kMaxSlices);
    if (slot < 0 || slot >= numSlices) return;

    pattern_[static_cast<size_t>(slot)].reversed.store(reversed, std::memory_order_relaxed);
    manualOverride_.store(true, std::memory_order_relaxed);
}

void SliceChaosEngine::getPatternState(std::array<SliceInfo, kMaxSlices>& outSlices,
                                       int& outNumSlices, bool& outManual) const {
    outNumSlices = std::clamp(currentNumSlices_.load(std::memory_order_relaxed), 1, kMaxSlices);
    outManual = manualOverride_.load(std::memory_order_relaxed);
    for (int i = 0; i < kMaxSlices; ++i) {
        outSlices[static_cast<size_t>(i)] = pattern_[static_cast<size_t>(i)].load();
    }
}

void SliceChaosEngine::applyPatternState(const std::array<SliceInfo, kMaxSlices>& inSlices,
                                         int numSlices, bool isManual) {
    const int safeSlices = std::clamp(numSlices, 1, kMaxSlices);
    for (int i = 0; i < kMaxSlices; ++i) {
        SliceInfo info = inSlices[static_cast<size_t>(i)];
        info.sourceSlice = std::clamp(info.sourceSlice, 0, safeSlices - 1);
        info.pitchSemitones = std::clamp(info.pitchSemitones, -24.0f, 24.0f);
        info.fxIntensity = std::clamp(info.fxIntensity, 0.0f, 1.0f);
        info.fxParamA = std::clamp(info.fxParamA, 0.0f, 1.0f);
        pattern_[static_cast<size_t>(i)].store(info);
    }
    currentNumSlices_.store(safeSlices, std::memory_order_relaxed);
    uiNumSlices_.store(safeSlices, std::memory_order_relaxed);
    manualOverride_.store(isManual, std::memory_order_relaxed);
    patternDirty_ = false;
}

float SliceChaosEngine::softLimit(float x) const {
    const float ax = std::abs(x);
    if (ax <= 0.85f) return x;
    return std::copysign(0.85f + 0.15f * std::tanh((ax - 0.85f) / 0.15f), x);
}

void SliceChaosEngine::processStereo(const float* inL, const float* inR,
                                     float* outL, float* outR,
                                     int numSamples,
                                     const EngineParams& params) {
    if (numSamples <= 0) return;

    const double bpm = std::clamp(
        (params.syncToHost && params.hostBpm > 20.0 && params.hostBpm < 300.0)
            ? params.hostBpm
            : params.internalBpm,
        40.0, 260.0);
    const int loopBeats = std::clamp(params.loopBeats, 1, 4);
    const int numSlices = computeNumSlices(loopBeats, params.division);

    const double beatsPerSecond = bpm / 60.0;
    const double beatsPerSample = beatsPerSecond / sampleRate_;
    const double samplesPerBeat = sampleRate_ / beatsPerSecond;
    const size_t newLoopLen = std::clamp(
        static_cast<size_t>(std::round(samplesPerBeat * static_cast<double>(loopBeats))),
        static_cast<size_t>(64),
        kMaxBufferSamples);

    if (newLoopLen != loopLengthSamples_) {
        loopLengthSamples_ = newLoopLen;
        if (writePos_ >= loopLengthSamples_) {
            writePos_ %= loopLengthSamples_;
        }
    }

    const int activeNumSlices = std::clamp(currentNumSlices_.load(std::memory_order_relaxed), 1, kMaxSlices);
    const bool seedChanged = (params.seed != patternSeed_);
    const bool topologyChanged = (numSlices != activeNumSlices);
    const bool probParamsChanged =
        params.division != lastDivision_ ||
        loopBeats != lastLoopBeats_ ||
        std::abs(params.shuffleChance - lastShuffle_) > 1e-4f ||
        std::abs(params.repeatChance - lastRepeat_) > 1e-4f ||
        std::abs(params.reverseChance - lastReverse_) > 1e-4f ||
        std::abs(params.pitchRange - lastPitchRange_) > 1e-4f ||
        std::abs(params.pitchChance - lastPitchChance_) > 1e-4f ||
        params.pitchScale != lastPitchScale_ ||
        std::abs(params.fxChance - lastFxChance_) > 1e-4f ||
        std::abs(params.fxIntensity - lastFxIntensity_) > 1e-4f;

    const bool isManual = manualOverride_.load(std::memory_order_relaxed);
    const bool shouldRebuild =
        patternDirty_ ||
        topologyChanged ||
        (!params.freezePattern && seedChanged) ||
        (!params.freezePattern && !isManual && probParamsChanged);

    if (shouldRebuild) {
        rebuildPattern(params.seed, params, numSlices);
    }

    const int safeNumSlices = std::clamp(currentNumSlices_.load(std::memory_order_relaxed), 1, kMaxSlices);

    uiCurrentBpm_.store(bpm, std::memory_order_relaxed);
    uiFrozen_.store(params.freezePattern, std::memory_order_relaxed);

    const float declickSamples = static_cast<float>(
        std::clamp(params.declickMs * 0.001 * sampleRate_, 8.0, sampleRate_ * 0.05));
    const float dryWet = std::clamp(params.dryWet, 0.0f, 1.0f);
    const float outGain = std::pow(10.0f, std::clamp(params.outputGainDb, -24.0f, 12.0f) / 20.0f);

    const double sliceLenSamples = static_cast<double>(loopLengthSamples_) / static_cast<double>(safeNumSlices);
    const double divBeats = divisionToBeats(params.division);
    const double loopBeatsD = static_cast<double>(loopBeats);

    double beatCursor = (params.syncToHost && params.hostPlaying) ? params.hostPpq : freeRunBeatPos_;
    if (params.syncToHost && params.hostPlaying) {
        lastPpq_ = params.hostPpq;
    }

    const int wavePoints = DisplaySnapshot::kWaveformPoints;

    for (int i = 0; i < numSamples; ++i) {
        const float rawL = inL ? inL[i] : 0.0f;
        const float rawR = inR ? inR[i] : rawL;

        // Capture live incoming audio into rolling tempo-synced buffer (unless frozen)
        if (!params.freezePattern) {
            captureL_[writePos_] = rawL;
            captureR_[writePos_] = rawR;

            const size_t waveIdx = std::min<size_t>(
                static_cast<size_t>(wavePoints - 1),
                (writePos_ * static_cast<size_t>(wavePoints)) / loopLengthSamples_);
            const float mag = std::max(std::abs(rawL), std::abs(rawR));
            uiWaveform_[waveIdx] = std::max(mag, uiWaveform_[waveIdx] * 0.9992f);

            writePos_ = (writePos_ + 1) % loopLengthSamples_;
        }

        double loopBeat = std::fmod(beatCursor, loopBeatsD);
        if (loopBeat < 0.0) loopBeat += loopBeatsD;

        const int stepIndex = std::clamp(
            static_cast<int>(std::floor(loopBeat / divBeats)),
            0, safeNumSlices - 1);
        const double beatInSlice = loopBeat - static_cast<double>(stepIndex) * divBeats;
        const float sliceProgress = static_cast<float>(std::clamp(beatInSlice / divBeats, 0.0, 1.0));

        if (stepIndex != lastStepIndex_) {
            sliceFX_.reset();
            lastStepIndex_ = stepIndex;
            uiCurrentStep_.store(stepIndex, std::memory_order_relaxed);
        }

        const SliceInfo slice = pattern_[static_cast<size_t>(stepIndex)].load();
        const int srcIdx = std::clamp(slice.sourceSlice, 0, safeNumSlices - 1);
        const double sourceStart = static_cast<double>(srcIdx) * sliceLenSamples;
        const double offsetInSlice = slice.reversed
            ? ((1.0 - static_cast<double>(sliceProgress)) * (sliceLenSamples - 1.0))
            : (static_cast<double>(sliceProgress) * (sliceLenSamples - 1.0));

        double readPosD = sourceStart + offsetInSlice;
        if (readPosD < 0.0) readPosD += static_cast<double>(loopLengthSamples_);
        if (readPosD >= static_cast<double>(loopLengthSamples_)) readPosD -= static_cast<double>(loopLengthSamples_);

        const size_t idx0 = static_cast<size_t>(readPosD) % loopLengthSamples_;
        const size_t idx1 = (idx0 + 1) % loopLengthSamples_;
        const float frac = static_cast<float>(readPosD - std::floor(readPosD));

        float slicedL = captureL_[idx0] + (captureL_[idx1] - captureL_[idx0]) * frac;
        float slicedR = captureR_[idx0] + (captureR_[idx1] - captureR_[idx0]) * frac;

        // Micro-fade anti-click envelope at slice start and end
        const float posSamples = sliceProgress * static_cast<float>(sliceLenSamples);
        const float remSamples = (1.0f - sliceProgress) * static_cast<float>(sliceLenSamples);
        const float envFade = std::min({ 1.0f, posSamples / declickSamples, remSamples / declickSamples });
        slicedL *= envFade;
        slicedR *= envFade;

        // Per-slice granular pitch shifting
        float pitchedL = slicedL;
        float pitchedR = slicedR;
        pitchShifter_.processStereo(slicedL, slicedR, slice.pitchSemitones, pitchedL, pitchedR);

        // Per-slice dubstep FX chain
        sliceFX_.processStereo(slice.fxType, slice.fxIntensity, sliceProgress,
                               slice.fxParamA, pitchedL, pitchedR);

        const float mixedL = rawL + (pitchedL - rawL) * dryWet;
        const float mixedR = rawR + (pitchedR - rawR) * dryWet;

        outL[i] = softLimit(mixedL * outGain);
        outR[i] = softLimit(mixedR * outGain);

        beatCursor += beatsPerSample;
    }

    if (!params.syncToHost || !params.hostPlaying) {
        freeRunBeatPos_ = std::fmod(beatCursor, loopBeatsD);
        if (freeRunBeatPos_ < 0.0) freeRunBeatPos_ += loopBeatsD;
    }
}

DisplaySnapshot SliceChaosEngine::getDisplaySnapshot() const {
    DisplaySnapshot snap;
    snap.waveform = uiWaveform_;
    for (int i = 0; i < kMaxSlices; ++i) {
        snap.slices[static_cast<size_t>(i)] = pattern_[static_cast<size_t>(i)].load();
    }
    snap.numSlices = uiNumSlices_.load(std::memory_order_relaxed);
    snap.currentStep = uiCurrentStep_.load(std::memory_order_relaxed);
    snap.currentBpm = uiCurrentBpm_.load(std::memory_order_relaxed);
    snap.frozen = uiFrozen_.load(std::memory_order_relaxed);
    snap.manualMode = manualOverride_.load(std::memory_order_relaxed);
    snap.activeSeed = uiActiveSeed_.load(std::memory_order_relaxed);
    return snap;
}

} // namespace SliceChaos
