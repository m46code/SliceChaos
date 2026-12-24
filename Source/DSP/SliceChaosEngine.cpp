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
    if (scale == PitchScale::Free) return rawSemitones;
    if (scale == PitchScale::Chromatic) return std::round(rawSemitones);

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

    static constexpr uint32_t kAllBits[5] = {
        FXBit::Fold, FXBit::Bitcrush, FXBit::Filter, FXBit::RingMod, FXBit::CombDelay
    };

    for (int i = 0; i < safeSlices; ++i) {
        SliceInfo info{};

        // 1. Slice source selection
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

        // 4. Multi-FX random bitmask (1 or occasionally 2 stacked FX)
        info.fxParamA = randFloat(rng);
        info.filterMode = static_cast<FilterMode>(xorshift32(rng) % 3u);
        if (params.fxIntensity > 0.001f && randFloat(rng) < params.fxChance) {
            info.fxMask |= kAllBits[xorshift32(rng) % 5u];
            if (randFloat(rng) < 0.30f) {
                info.fxMask |= kAllBits[xorshift32(rng) % 5u];
            }
            info.fxIntensity = 0.65f + 0.35f * randFloat(rng);
        } else {
            info.fxMask = FXBit::None;
            info.fxIntensity = 0.75f;
        }

        info.lengthRatio = 1.0f;
        info.gain = 1.0f;
        info.useCustomRegion = false;
        info.regionStart = static_cast<float>(i) / static_cast<float>(safeSlices);
        info.regionEnd = static_cast<float>(i + 1) / static_cast<float>(safeSlices);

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

    auto& s = pattern_[static_cast<size_t>(slot)];
    s.sourceSlice.store(std::clamp(sourceIndex, 0, numSlices - 1), std::memory_order_relaxed);
    s.useCustomRegion.store(false, std::memory_order_relaxed);
    s.repeated.store(false, std::memory_order_relaxed);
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

void SliceChaosEngine::setSliceFxMask(int slot, uint32_t fxMask) {
    const int numSlices = std::clamp(currentNumSlices_.load(std::memory_order_relaxed), 1, kMaxSlices);
    if (slot < 0 || slot >= numSlices) return;

    pattern_[static_cast<size_t>(slot)].fxMask.store(fxMask, std::memory_order_relaxed);
    manualOverride_.store(true, std::memory_order_relaxed);
}

void SliceChaosEngine::toggleSliceFxBit(int slot, uint32_t fxBit) {
    const int numSlices = std::clamp(currentNumSlices_.load(std::memory_order_relaxed), 1, kMaxSlices);
    if (slot < 0 || slot >= numSlices) return;

    auto& s = pattern_[static_cast<size_t>(slot)];
    const uint32_t cur = s.fxMask.load(std::memory_order_relaxed);
    s.fxMask.store(cur ^ fxBit, std::memory_order_relaxed);
    manualOverride_.store(true, std::memory_order_relaxed);
}

void SliceChaosEngine::setSliceFilterMode(int slot, FilterMode mode) {
    const int numSlices = std::clamp(currentNumSlices_.load(std::memory_order_relaxed), 1, kMaxSlices);
    if (slot < 0 || slot >= numSlices) return;

    const int m = std::clamp(static_cast<int>(mode), 0, static_cast<int>(FilterMode::Count) - 1);
    pattern_[static_cast<size_t>(slot)].filterMode.store(m, std::memory_order_relaxed);
    manualOverride_.store(true, std::memory_order_relaxed);
}

void SliceChaosEngine::setSliceFxIntensity(int slot, float intensity) {
    const int numSlices = std::clamp(currentNumSlices_.load(std::memory_order_relaxed), 1, kMaxSlices);
    if (slot < 0 || slot >= numSlices) return;

    const int milli = static_cast<int>(std::lround(std::clamp(intensity, 0.0f, 1.0f) * 1000.0f));
    pattern_[static_cast<size_t>(slot)].fxIntensityMilli.store(milli, std::memory_order_relaxed);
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

void SliceChaosEngine::setSliceLength(int slot, float lengthRatio) {
    const int numSlices = std::clamp(currentNumSlices_.load(std::memory_order_relaxed), 1, kMaxSlices);
    if (slot < 0 || slot >= numSlices) return;

    const int milli = static_cast<int>(std::lround(std::clamp(lengthRatio, 0.05f, 1.0f) * 1000.0f));
    pattern_[static_cast<size_t>(slot)].lengthMilli.store(milli, std::memory_order_relaxed);
    manualOverride_.store(true, std::memory_order_relaxed);
}

void SliceChaosEngine::setSliceGain(int slot, float gain) {
    const int numSlices = std::clamp(currentNumSlices_.load(std::memory_order_relaxed), 1, kMaxSlices);
    if (slot < 0 || slot >= numSlices) return;

    const int milli = static_cast<int>(std::lround(std::clamp(gain, 0.0f, 2.0f) * 1000.0f));
    pattern_[static_cast<size_t>(slot)].gainMilli.store(milli, std::memory_order_relaxed);
    manualOverride_.store(true, std::memory_order_relaxed);
}

void SliceChaosEngine::setSliceCustomRegion(int slot, float startNorm, float endNorm) {
    const int numSlices = std::clamp(currentNumSlices_.load(std::memory_order_relaxed), 1, kMaxSlices);
    if (slot < 0 || slot >= numSlices) return;

    float s = std::clamp(startNorm, 0.0f, 0.99f);
    float e = std::clamp(endNorm, s + 0.01f, 1.0f);
    if (e - s < 0.01f) {
        s = std::max(0.0f, e - 0.01f);
    }

    auto& slotData = pattern_[static_cast<size_t>(slot)];
    slotData.useCustomRegion.store(true, std::memory_order_relaxed);
    slotData.regionStartMilli.store(static_cast<int>(std::lround(s * 1000.0f)), std::memory_order_relaxed);
    slotData.regionEndMilli.store(static_cast<int>(std::lround(e * 1000.0f)), std::memory_order_relaxed);
    manualOverride_.store(true, std::memory_order_relaxed);
}

void SliceChaosEngine::clearSliceCustomRegion(int slot) {
    const int numSlices = std::clamp(currentNumSlices_.load(std::memory_order_relaxed), 1, kMaxSlices);
    if (slot < 0 || slot >= numSlices) return;

    pattern_[static_cast<size_t>(slot)].useCustomRegion.store(false, std::memory_order_relaxed);
    manualOverride_.store(true, std::memory_order_relaxed);
}

int SliceChaosEngine::addCustomSlice(float startNorm, float endNorm) {
    const int cur = std::clamp(currentNumSlices_.load(std::memory_order_relaxed), 1, kMaxSlices);
    if (cur >= kMaxSlices) return -1;

    float s = std::clamp(startNorm, 0.0f, 0.99f);
    float e = std::clamp(endNorm, s + 0.01f, 1.0f);

    SliceInfo info{};
    info.sourceSlice = cur;
    info.useCustomRegion = true;
    info.regionStart = s;
    info.regionEnd = e;
    info.lengthRatio = 1.0f;
    info.gain = 1.0f;
    info.fxIntensity = 0.75f;
    info.fxMask = FXBit::None;
    info.filterMode = FilterMode::LP;

    pattern_[static_cast<size_t>(cur)].store(info);
    currentNumSlices_.store(cur + 1, std::memory_order_relaxed);
    uiNumSlices_.store(cur + 1, std::memory_order_relaxed);
    manualOverride_.store(true, std::memory_order_relaxed);
    return cur;
}

bool SliceChaosEngine::removeSlice(int slot) {
    const int cur = std::clamp(currentNumSlices_.load(std::memory_order_relaxed), 1, kMaxSlices);
    if (cur <= 1 || slot < 0 || slot >= cur) return false;

    for (int i = slot; i < cur - 1; ++i) {
        const SliceInfo next = pattern_[static_cast<size_t>(i + 1)].load();
        pattern_[static_cast<size_t>(i)].store(next);
    }

    currentNumSlices_.store(cur - 1, std::memory_order_relaxed);
    uiNumSlices_.store(cur - 1, std::memory_order_relaxed);
    manualOverride_.store(true, std::memory_order_relaxed);
    return true;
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
        info.lengthRatio = std::clamp(info.lengthRatio, 0.05f, 1.0f);
        info.gain = std::clamp(info.gain, 0.0f, 2.0f);
        info.regionStart = std::clamp(info.regionStart, 0.0f, 0.99f);
        info.regionEnd = std::clamp(info.regionEnd, info.regionStart + 0.01f, 1.0f);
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
    const int gridNumSlices = computeNumSlices(loopBeats, params.division);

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
    const bool isManual = manualOverride_.load(std::memory_order_relaxed);
    const bool topologyChanged = (!isManual && gridNumSlices != activeNumSlices);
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

    const bool shouldRebuild =
        patternDirty_ ||
        topologyChanged ||
        (!params.freezePattern && seedChanged) ||
        (!params.freezePattern && !isManual && probParamsChanged);

    if (shouldRebuild) {
        rebuildPattern(params.seed, params, gridNumSlices);
    }

    const int safeNumSlices = std::clamp(currentNumSlices_.load(std::memory_order_relaxed), 1, kMaxSlices);

    uiCurrentBpm_.store(bpm, std::memory_order_relaxed);
    uiFrozen_.store(params.freezePattern, std::memory_order_relaxed);

    const float declickSamples = static_cast<float>(
        std::clamp(params.declickMs * 0.001 * sampleRate_, 8.0, sampleRate_ * 0.05));
    const float dryWet = std::clamp(params.dryWet, 0.0f, 1.0f);
    const float outGain = std::pow(10.0f, std::clamp(params.outputGainDb, -24.0f, 12.0f) / 20.0f);
    const float globalFxScale = std::clamp(params.fxIntensity, 0.0f, 1.0f);

    const double loopBeatsD = static_cast<double>(loopBeats);
    const double stepBeats = loopBeatsD / static_cast<double>(safeNumSlices);
    const double gridSliceLenSamples = static_cast<double>(loopLengthSamples_) / static_cast<double>(safeNumSlices);

    double beatCursor = (params.syncToHost && params.hostPlaying) ? params.hostPpq : freeRunBeatPos_;
    if (params.syncToHost && params.hostPlaying) {
        lastPpq_ = params.hostPpq;
    }

    const int wavePoints = DisplaySnapshot::kWaveformPoints;

    for (int i = 0; i < numSamples; ++i) {
        const float rawL = inL ? inL[i] : 0.0f;
        const float rawR = inR ? inR[i] : rawL;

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
            static_cast<int>(std::floor(loopBeat / stepBeats)),
            0, safeNumSlices - 1);
        const double beatInSlice = loopBeat - static_cast<double>(stepIndex) * stepBeats;
        const float sliceProgress = static_cast<float>(std::clamp(beatInSlice / stepBeats, 0.0, 1.0));

        if (stepIndex != lastStepIndex_) {
            sliceFX_.reset();
            lastStepIndex_ = stepIndex;
            uiCurrentStep_.store(stepIndex, std::memory_order_relaxed);
        }

        const SliceInfo slice = pattern_[static_cast<size_t>(stepIndex)].load();

        // Compute source playback region (either grid slice or custom [regionStart, regionEnd])
        double sourceStart = 0.0;
        double sourceLen = gridSliceLenSamples;

        if (slice.useCustomRegion) {
            const double rStart = static_cast<double>(std::clamp(slice.regionStart, 0.0f, 0.99f));
            const double rEnd   = static_cast<double>(std::clamp(slice.regionEnd, slice.regionStart + 0.01f, 1.0f));
            sourceStart = rStart * static_cast<double>(loopLengthSamples_);
            sourceLen   = std::max(8.0, (rEnd - rStart) * static_cast<double>(loopLengthSamples_));
        } else {
            const int srcIdx = std::clamp(slice.sourceSlice, 0, safeNumSlices - 1);
            sourceStart = static_cast<double>(srcIdx) * gridSliceLenSamples;
            sourceLen   = gridSliceLenSamples;
        }

        // Apply slice shortening / trim envelope (lengthRatio in [0.05..1.0])
        const float lenRatio = std::clamp(slice.lengthRatio, 0.05f, 1.0f);
        float slicedL = 0.0f;
        float slicedR = 0.0f;

        if (sliceProgress <= lenRatio) {
            const float activeProgress = std::clamp(sliceProgress / lenRatio, 0.0f, 1.0f);
            const double offsetInSlice = slice.reversed
                ? ((1.0 - static_cast<double>(activeProgress)) * (sourceLen - 1.0))
                : (static_cast<double>(activeProgress) * (sourceLen - 1.0));

            double readPosD = sourceStart + offsetInSlice;
            if (readPosD < 0.0) readPosD += static_cast<double>(loopLengthSamples_);
            if (readPosD >= static_cast<double>(loopLengthSamples_)) readPosD -= static_cast<double>(loopLengthSamples_);

            const size_t idx0 = static_cast<size_t>(readPosD) % loopLengthSamples_;
            const size_t idx1 = (idx0 + 1) % loopLengthSamples_;
            const float frac = static_cast<float>(readPosD - std::floor(readPosD));

            slicedL = captureL_[idx0] + (captureL_[idx1] - captureL_[idx0]) * frac;
            slicedR = captureR_[idx0] + (captureR_[idx1] - captureR_[idx0]) * frac;

            // Smooth anti-click fade in/out across the trimmed slice length
            const float activeLenSamples = static_cast<float>(gridSliceLenSamples) * lenRatio;
            const float posSamples = activeProgress * activeLenSamples;
            const float remSamples = (1.0f - activeProgress) * activeLenSamples;
            const float effDeclick = std::min(declickSamples, std::max(4.0f, activeLenSamples * 0.45f));
            const float envFade = std::min({ 1.0f, posSamples / effDeclick, remSamples / effDeclick });
            slicedL *= envFade;
            slicedR *= envFade;
        }

        // Per-slice granular pitch shifting
        float pitchedL = slicedL;
        float pitchedR = slicedR;
        pitchShifter_.processStereo(slicedL, slicedR, slice.pitchSemitones, pitchedL, pitchedR);

        // Per-slice multi-FX chain (global FX intensity * per-slice FX intensity)
        const float effFxIntensity = std::clamp(slice.fxIntensity * globalFxScale, 0.0f, 1.0f);
        sliceFX_.processStereo(slice.fxMask, slice.filterMode, effFxIntensity, sliceProgress,
                               slice.fxParamA, pitchedL, pitchedR);

        // Per-slice manual volume (gain 0.0..2.0)
        const float sliceGain = std::clamp(slice.gain, 0.0f, 2.0f);
        pitchedL *= sliceGain;
        pitchedR *= sliceGain;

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
