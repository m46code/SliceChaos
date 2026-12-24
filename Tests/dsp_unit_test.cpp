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
            phase += 2.0 * 3.14159265 * 55.0 / kSampleRate;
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

    // Determinism check
    const auto snapA = engine.getDisplaySnapshot();
    assert(snapA.numSlices == 16);
    assert(snapA.activeSeed == 46140u);
    assert(!snapA.manualMode);

    engine.forceReshuffle(99999u, params);
    const auto snapB = engine.getDisplaySnapshot();
    bool different = false;
    for (int i = 0; i < 16; ++i) {
        if (snapA.slices[i].sourceSlice != snapB.slices[i].sourceSlice ||
            snapA.slices[i].fxMask != snapB.slices[i].fxMask ||
            std::abs(snapA.slices[i].pitchSemitones - snapB.slices[i].pitchSemitones) > 1e-4f) {
            different = true;
            break;
        }
    }
    assert(different);

    engine.forceReshuffle(46140u, params);
    const auto snapC = engine.getDisplaySnapshot();
    for (int i = 0; i < 16; ++i) {
        assert(snapA.slices[i].sourceSlice == snapC.slices[i].sourceSlice);
        assert(snapA.slices[i].fxMask == snapC.slices[i].fxMask);
        assert(std::abs(snapA.slices[i].pitchSemitones - snapC.slices[i].pitchSemitones) < 1e-5f);
    }

    // --- v1.2 Manual Editing Tests ---
    // 1. swapSlices
    const SliceInfo orig0 = snapC.slices[0];
    const SliceInfo orig5 = snapC.slices[5];
    engine.swapSlices(0, 5);
    assert(engine.isManualPatternActive());
    assert(engine.getDisplaySnapshot().slices[0].sourceSlice == orig5.sourceSlice);
    assert(engine.getDisplaySnapshot().slices[5].sourceSlice == orig0.sourceSlice);

    // 2. Slice shortening (lengthRatio)
    engine.setSliceLength(0, 0.35f);
    engine.setSliceLength(1, 0.01f); // clamps to 0.05
    assert(std::abs(engine.getDisplaySnapshot().slices[0].lengthRatio - 0.35f) < 1e-3f);
    assert(std::abs(engine.getDisplaySnapshot().slices[1].lengthRatio - 0.05f) < 1e-3f);

    // 3. Per-slice volume (gain)
    engine.setSliceGain(0, 1.55f);
    engine.setSliceGain(2, 5.0f); // clamps to 2.0
    assert(std::abs(engine.getDisplaySnapshot().slices[0].gain - 1.55f) < 1e-3f);
    assert(std::abs(engine.getDisplaySnapshot().slices[2].gain - 2.0f) < 1e-3f);

    // 4. Stacked Multi-FX bitmask + FilterMode + Per-slice FX Intensity
    const uint32_t comboMask = FXBit::Fold | FXBit::Bitcrush | FXBit::Filter | FXBit::CombDelay;
    engine.setSliceFxMask(1, comboMask);
    engine.setSliceFilterMode(1, FilterMode::BP);
    engine.setSliceFxIntensity(1, 0.62f);
    assert(engine.getDisplaySnapshot().slices[1].fxMask == comboMask);
    assert(engine.getDisplaySnapshot().slices[1].filterMode == FilterMode::BP);
    assert(std::abs(engine.getDisplaySnapshot().slices[1].fxIntensity - 0.62f) < 1e-3f);
    assert(countActiveFx(comboMask) == 4);

    engine.toggleSliceFxBit(1, FXBit::Bitcrush); // remove BIT
    assert((engine.getDisplaySnapshot().slices[1].fxMask & FXBit::Bitcrush) == 0u);
    assert((engine.getDisplaySnapshot().slices[1].fxMask & FXBit::Fold) != 0u);

    // 5. Custom slice addition & waveform region picker bounds
    const int newSlot = engine.addCustomSlice(0.25f, 0.60f);
    assert(newSlot == 16);
    assert(engine.getDisplaySnapshot().numSlices == 17);
    assert(engine.getDisplaySnapshot().slices[16].useCustomRegion == true);
    assert(std::abs(engine.getDisplaySnapshot().slices[16].regionStart - 0.25f) < 1e-3f);
    assert(std::abs(engine.getDisplaySnapshot().slices[16].regionEnd - 0.60f) < 1e-3f);

    // Edit existing slice region
    engine.setSliceCustomRegion(3, 0.10f, 0.45f);
    assert(engine.getDisplaySnapshot().slices[3].useCustomRegion == true);
    assert(std::abs(engine.getDisplaySnapshot().slices[3].regionEnd - 0.45f) < 1e-3f);

    // Process audio with stacked multi-FX, shortened slice, boosted gain, and custom slice active
    engine.processStereo(inL.data(), inR.data(), outL.data(), outR.data(), kBlockSize, params);
    assert(isFiniteBuffer(outL) && isFiniteBuffer(outR));

    // 6. State serialization round-trip preserves ALL v1.2 fields
    std::array<SliceInfo, SliceChaosEngine::kMaxSlices> savedSlices{};
    int savedNum = 0;
    bool savedManual = false;
    engine.getPatternState(savedSlices, savedNum, savedManual);
    assert(savedNum == 17 && savedManual == true);

    engine.forceReshuffle(77777u, params);
    assert(!engine.isManualPatternActive());
    assert(engine.getDisplaySnapshot().numSlices == 16);

    engine.applyPatternState(savedSlices, savedNum, savedManual);
    const auto restored = engine.getDisplaySnapshot();
    assert(restored.numSlices == 17 && restored.manualMode == true);
    assert(std::abs(restored.slices[0].lengthRatio - 0.35f) < 1e-3f);
    assert(std::abs(restored.slices[0].gain - 1.55f) < 1e-3f);
    assert(restored.slices[1].filterMode == FilterMode::BP);
    assert(std::abs(restored.slices[1].fxIntensity - 0.62f) < 1e-3f);
    assert(restored.slices[16].useCustomRegion == true);
    assert(std::abs(restored.slices[16].regionStart - 0.25f) < 1e-3f);

    // 7. Remove custom slice cleanly
    assert(engine.removeSlice(16) == true);
    assert(engine.getDisplaySnapshot().numSlices == 16);

    // 8. Stress test all FX combinations stacked together in SliceFX
    SliceFX fx;
    fx.prepare(kSampleRate);
    const uint32_t allMask = FXBit::Fold | FXBit::Bitcrush | FXBit::Filter | FXBit::RingMod | FXBit::CombDelay;
    for (int m = 0; m < 3; ++m) {
        fx.reset();
        for (int i = 0; i < 512; ++i) {
            float l = 0.8f * std::sin(0.05f * i);
            float r = 0.8f * std::cos(0.05f * i);
            fx.processStereo(allMask, static_cast<FilterMode>(m), 0.95f, i / 512.0f, 0.5f, l, r);
            assert(std::isfinite(l) && std::isfinite(r));
        }
    }

    std::cout << "ALL DSP UNIT TESTS PASSED! peak=" << overallPeak
              << " v1.2_multiFX=OK length=OK gain=OK custom_region=OK roundtrip=OK\n";
    return 0;
}
