#include "../Source/DSP/SliceChaosEngine.h"

#include <cassert>
#include <cmath>
#include <cstdint>
#include <iostream>
#include <vector>

using namespace SliceChaos;

static bool isFiniteBuffer(const std::vector<float>& buf) {
    for (float v : buf) {
        if (!std::isfinite(v)) return false;
    }
    return true;
}

static float maxAbsBuffer(const std::vector<float>& buf) {
    float m = 0.0f;
    for (float v : buf) {
        m = std::max(m, std::abs(v));
    }
    return m;
}

int main() {
    constexpr double kSampleRate = 48000.0;
    constexpr int kBlockSize = 256;

    SliceChaosEngine engine;
    engine.prepare(kSampleRate, kBlockSize);

    EngineParams params;
    params.hostBpm = 140.0;
    params.hostPlaying = true;
    params.syncToHost = true;
    params.division = SliceDivision::Sixteenth;
    params.loopBeats = 4; // 1 bar @ 140 BPM -> 16 slices
    params.shuffleChance = 0.85f;
    params.repeatChance = 0.30f;
    params.reverseChance = 0.35f;
    params.pitchRange = 12.0f;
    params.pitchChance = 0.80f;
    params.pitchScale = PitchScale::OctaveFifths;
    params.fxChance = 0.90f;
    params.fxIntensity = 0.85f;
    params.declickMs = 6.0f;
    params.dryWet = 1.0f;
    params.outputGainDb = 0.0f;
    params.seed = 46140u;

    assert(SliceChaosEngine::computeNumSlices(4, SliceDivision::Sixteenth) == 16);
    assert(SliceChaosEngine::computeNumSlices(4, SliceDivision::Eighth) == 8);
    assert(SliceChaosEngine::computeNumSlices(2, SliceDivision::Sixteenth) == 8);
    assert(SliceChaosEngine::computeNumSlices(1, SliceDivision::ThirtySecond) == 8);

    std::vector<float> inL(kBlockSize), inR(kBlockSize);
    std::vector<float> outL(kBlockSize), outR(kBlockSize);

    // Feed 2 seconds of dubstep-like modulated saw/sub test signal
    double phase = 0.0;
    double ppq = 0.0;
    const double beatsPerBlock = (140.0 / 60.0) * (kBlockSize / kSampleRate);
    float overallPeak = 0.0f;

    for (int block = 0; block < 375; ++block) {
        for (int i = 0; i < kBlockSize; ++i) {
            const float wobble = 0.5f + 0.5f * std::sin(2.0 * 3.14159265 * (block * kBlockSize + i) / (kSampleRate * 0.25));
            const float sub = 0.6f * std::sin(phase);
            const float saw = 0.3f * static_cast<float>(std::fmod(phase * 2.0, 6.2831853) / 3.14159265 - 1.0);
            const float sig = (sub + saw * wobble) * 0.85f;
            inL[i] = sig;
            inR[i] = sig * 0.95f;
            phase += 2.0 * 3.14159265 * 55.0 / kSampleRate; // A1 sub bass
        }
        params.hostPpq = ppq;
        engine.processStereo(inL.data(), inR.data(), outL.data(), outR.data(), kBlockSize, params);

        assert(isFiniteBuffer(outL));
        assert(isFiniteBuffer(outR));

        overallPeak = std::max(overallPeak, maxAbsBuffer(outL));
        overallPeak = std::max(overallPeak, maxAbsBuffer(outR));
        ppq += beatsPerBlock;
    }

    assert(overallPeak > 0.05f);
    assert(overallPeak <= 1.01f);

    // Verify deterministic pattern generation for same seed
    const auto snapA = engine.getDisplaySnapshot();
    assert(snapA.numSlices == 16);
    assert(snapA.activeSeed == 46140u);
    assert(!snapA.manualMode);

    engine.forceReshuffle(99999u, params);
    const auto snapB = engine.getDisplaySnapshot();
    bool different = false;
    for (int i = 0; i < 16; ++i) {
        if (snapA.slices[i].sourceSlice != snapB.slices[i].sourceSlice ||
            snapA.slices[i].fxType != snapB.slices[i].fxType ||
            std::abs(snapA.slices[i].pitchSemitones - snapB.slices[i].pitchSemitones) > 1e-4f) {
            different = true;
            break;
        }
    }
    assert(different);

    // Reshuffle back to original seed and confirm determinism
    engine.forceReshuffle(46140u, params);
    const auto snapC = engine.getDisplaySnapshot();
    for (int i = 0; i < 16; ++i) {
        assert(snapA.slices[i].sourceSlice == snapC.slices[i].sourceSlice);
        assert(snapA.slices[i].fxType == snapC.slices[i].fxType);
        assert(std::abs(snapA.slices[i].pitchSemitones - snapC.slices[i].pitchSemitones) < 1e-5f);
    }

    // --- NEW: Verify manual per-slice editing API ---
    const auto beforeSwap = engine.getDisplaySnapshot();
    const SliceInfo orig0 = beforeSwap.slices[0];
    const SliceInfo orig5 = beforeSwap.slices[5];

    // 1. swapSlices
    engine.swapSlices(0, 5);
    assert(engine.isManualPatternActive());
    const auto afterSwap = engine.getDisplaySnapshot();
    assert(afterSwap.manualMode);
    assert(afterSwap.slices[0].sourceSlice == orig5.sourceSlice);
    assert(afterSwap.slices[5].sourceSlice == orig0.sourceSlice);

    // 2. setSliceSourceIndex + clamping
    engine.setSliceSourceIndex(2, 11);
    engine.setSliceSourceIndex(3, 999); // clamps to 15
    assert(engine.getDisplaySnapshot().slices[2].sourceSlice == 11);
    assert(engine.getDisplaySnapshot().slices[3].sourceSlice == 15);

    // 3. setSliceFx
    engine.setSliceFx(1, SliceFXType::CombDelay, 0.88f);
    engine.setSliceFx(4, SliceFXType::None);
    assert(engine.getDisplaySnapshot().slices[1].fxType == SliceFXType::CombDelay);
    assert(std::abs(engine.getDisplaySnapshot().slices[1].fxIntensity - 0.88f) < 1e-3f);
    assert(engine.getDisplaySnapshot().slices[4].fxType == SliceFXType::None);
    assert(engine.getDisplaySnapshot().slices[4].fxIntensity == 0.0f);

    // 4. setSlicePitchSemitones + clamping
    engine.setSlicePitchSemitones(0, -12.0f);
    engine.setSlicePitchSemitones(6, 36.0f); // clamps to +24
    assert(std::abs(engine.getDisplaySnapshot().slices[0].pitchSemitones - (-12.0f)) < 1e-3f);
    assert(std::abs(engine.getDisplaySnapshot().slices[6].pitchSemitones - 24.0f) < 1e-3f);

    // 5. setSliceReversed
    engine.setSliceReversed(7, true);
    assert(engine.getDisplaySnapshot().slices[7].reversed == true);

    // 6. Manual edits survive minor probabilistic parameter changes
    params.shuffleChance = 0.12f;
    engine.processStereo(inL.data(), inR.data(), outL.data(), outR.data(), kBlockSize, params);
    assert(isFiniteBuffer(outL) && isFiniteBuffer(outR));
    assert(engine.getDisplaySnapshot().slices[1].fxType == SliceFXType::CombDelay);
    assert(std::abs(engine.getDisplaySnapshot().slices[0].pitchSemitones - (-12.0f)) < 1e-3f);

    // 7. Pattern state serialization round-trip
    std::array<SliceInfo, SliceChaosEngine::kMaxSlices> savedSlices{};
    int savedNum = 0;
    bool savedManual = false;
    engine.getPatternState(savedSlices, savedNum, savedManual);
    assert(savedNum == 16 && savedManual == true);

    // forceReshuffle clears manual mode
    engine.forceReshuffle(77777u, params);
    assert(!engine.isManualPatternActive());

    // Restore saved manual pattern
    engine.applyPatternState(savedSlices, savedNum, savedManual);
    assert(engine.isManualPatternActive());
    assert(engine.getDisplaySnapshot().slices[1].fxType == SliceFXType::CombDelay);
    assert(engine.getDisplaySnapshot().slices[2].sourceSlice == 11);
    assert(std::abs(engine.getDisplaySnapshot().slices[0].pitchSemitones - (-12.0f)) < 1e-3f);
    assert(engine.getDisplaySnapshot().slices[7].reversed == true);

    // Verify Freeze mode holds pattern even when seed changes
    params.freezePattern = true;
    params.seed = 12345u;
    engine.processStereo(inL.data(), inR.data(), outL.data(), outR.data(), kBlockSize, params);
    const auto snapFrozen = engine.getDisplaySnapshot();
    assert(snapFrozen.frozen == true);
    assert(snapFrozen.slices[1].fxType == SliceFXType::CombDelay);

    // Verify PitchShifter and SliceFX individually across all FX types
    SliceFX fx;
    fx.prepare(kSampleRate);
    for (int t = 0; t < static_cast<int>(SliceFXType::Count); ++t) {
        fx.reset();
        for (int i = 0; i < 512; ++i) {
            float l = 0.5f * std::sin(0.05f * i);
            float r = 0.5f * std::cos(0.05f * i);
            fx.processStereo(static_cast<SliceFXType>(t), 0.9f, i / 512.0f, 0.5f, l, r);
            assert(std::isfinite(l) && std::isfinite(r));
        }
    }

    std::cout << "ALL DSP UNIT TESTS PASSED! peak=" << overallPeak
              << " slices=" << snapA.numSlices
              << " manual_edits=OK state_roundtrip=OK\n";
    return 0;
}
