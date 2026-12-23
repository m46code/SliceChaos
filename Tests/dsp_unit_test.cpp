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
    assert(overallPeak <= 1.01f); // Soft limiter keeps peaks under control

    // Verify deterministic pattern generation for same seed
    const auto snapA = engine.getDisplaySnapshot();
    assert(snapA.numSlices == 16);
    assert(snapA.activeSeed == 46140u);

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

    // Verify Freeze mode holds pattern even when seed changes
    params.freezePattern = true;
    params.seed = 12345u;
    engine.processStereo(inL.data(), inR.data(), outL.data(), outR.data(), kBlockSize, params);
    const auto snapFrozen = engine.getDisplaySnapshot();
    assert(snapFrozen.frozen == true);
    assert(snapFrozen.activeSeed == 46140u); // Pattern stayed locked!

    std::cout << "ALL DSP UNIT TESTS PASSED! peak=" << overallPeak
              << " slices=" << snapA.numSlices << "\n";
    return 0;
}
