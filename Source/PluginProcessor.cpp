#include "PluginProcessor.h"
#include "PluginEditor.h"

SliceChaosAudioProcessor::SliceChaosAudioProcessor()
    : AudioProcessor(BusesProperties()
                         .withInput("Input", juce::AudioChannelSet::stereo(), true)
                         .withOutput("Output", juce::AudioChannelSet::stereo(), true)),
      apvts_(*this, nullptr, "PARAMETERS", SliceChaos::createParameterLayout()) {
}

void SliceChaosAudioProcessor::prepareToPlay(double sampleRate, int samplesPerBlock) {
    engine_.prepare(sampleRate, samplesPerBlock);
}

void SliceChaosAudioProcessor::releaseResources() {
    engine_.reset();
}

bool SliceChaosAudioProcessor::isBusesLayoutSupported(const BusesLayout& layouts) const {
    const auto& outSet = layouts.getMainOutputChannelSet();
    if (outSet != juce::AudioChannelSet::mono() && outSet != juce::AudioChannelSet::stereo()) {
        return false;
    }
    return layouts.getMainInputChannelSet() == outSet;
}

SliceChaos::EngineParams SliceChaosAudioProcessor::gatherEngineParams(
    bool hostPlaying, double hostBpm, double hostPpq) const {
    SliceChaos::EngineParams p;
    p.hostPlaying = hostPlaying;
    p.hostBpm     = hostBpm;
    p.hostPpq     = hostPpq;

    p.syncToHost  = apvts_.getRawParameterValue(SliceChaos::ParamIDs::syncToHost)->load() > 0.5f;
    p.internalBpm = static_cast<double>(apvts_.getRawParameterValue(SliceChaos::ParamIDs::internalBpm)->load());

    const int divIdx = static_cast<int>(apvts_.getRawParameterValue(SliceChaos::ParamIDs::division)->load());
    p.division = static_cast<SliceChaos::SliceDivision>(
        juce::jlimit(0, static_cast<int>(SliceChaos::SliceDivision::Count) - 1, divIdx));

    const int loopIdx = static_cast<int>(apvts_.getRawParameterValue(SliceChaos::ParamIDs::loopLength)->load());
    static constexpr int kLoopBeatsMap[3] = { 1, 2, 4 };
    p.loopBeats = kLoopBeatsMap[juce::jlimit(0, 2, loopIdx)];

    p.shuffleChance = apvts_.getRawParameterValue(SliceChaos::ParamIDs::shuffle)->load() * 0.01f;
    p.repeatChance  = apvts_.getRawParameterValue(SliceChaos::ParamIDs::repeat)->load() * 0.01f;
    p.reverseChance = apvts_.getRawParameterValue(SliceChaos::ParamIDs::reverse)->load() * 0.01f;

    p.pitchRange  = apvts_.getRawParameterValue(SliceChaos::ParamIDs::pitchRange)->load();
    p.pitchChance = apvts_.getRawParameterValue(SliceChaos::ParamIDs::pitchChance)->load() * 0.01f;
    const int scaleIdx = static_cast<int>(apvts_.getRawParameterValue(SliceChaos::ParamIDs::pitchScale)->load());
    p.pitchScale = static_cast<SliceChaos::PitchScale>(
        juce::jlimit(0, static_cast<int>(SliceChaos::PitchScale::Count) - 1, scaleIdx));

    p.fxChance    = apvts_.getRawParameterValue(SliceChaos::ParamIDs::fxChance)->load() * 0.01f;
    p.fxIntensity = apvts_.getRawParameterValue(SliceChaos::ParamIDs::fxIntensity)->load() * 0.01f;

    p.declickMs    = apvts_.getRawParameterValue(SliceChaos::ParamIDs::declickMs)->load();
    p.dryWet       = apvts_.getRawParameterValue(SliceChaos::ParamIDs::dryWet)->load() * 0.01f;
    p.outputGainDb = apvts_.getRawParameterValue(SliceChaos::ParamIDs::outputGain)->load();

    p.seed = static_cast<uint32_t>(
        juce::jmax(1, static_cast<int>(apvts_.getRawParameterValue(SliceChaos::ParamIDs::seed)->load())));
    p.freezePattern = apvts_.getRawParameterValue(SliceChaos::ParamIDs::freeze)->load() > 0.5f;

    return p;
}

void SliceChaosAudioProcessor::processBlock(juce::AudioBuffer<float>& buffer, juce::MidiBuffer&) {
    juce::ScopedNoDenormals noDenormals;

    const int numSamples = buffer.getNumSamples();
    const int numChannels = buffer.getNumChannels();
    if (numSamples == 0 || numChannels == 0) return;

    bool hostPlaying = false;
    double hostBpm = 140.0;
    double hostPpq = 0.0;

    if (auto* ph = getPlayHead()) {
        if (auto pos = ph->getPosition()) {
            hostPlaying = pos->getIsPlaying();
            if (auto bpmOpt = pos->getBpm()) hostBpm = *bpmOpt;
            if (auto ppqOpt = pos->getPpqPosition()) hostPpq = *ppqOpt;
        }
    }

    auto params = gatherEngineParams(hostPlaying, hostBpm, hostPpq);

    if (reshuffleRequested_.exchange(false, std::memory_order_acq_rel)) {
        engine_.forceReshuffle(params.seed, params);
    }

    const float* inL = buffer.getReadPointer(0);
    const float* inR = (numChannels > 1) ? buffer.getReadPointer(1) : inL;
    float* outL = buffer.getWritePointer(0);
    float* outR = (numChannels > 1) ? buffer.getWritePointer(1) : outL;

    engine_.processStereo(inL, inR, outL, outR, numSamples, params);
}

void SliceChaosAudioProcessor::randomizeSeed() {
    auto* param = apvts_.getParameter(SliceChaos::ParamIDs::seed);
    if (param == nullptr) return;

    juce::Random& rng = juce::Random::getSystemRandom();
    const int newSeed = 1 + rng.nextInt(99998);
    const float norm = param->convertTo0to1(static_cast<float>(newSeed));
    param->beginChangeGesture();
    param->setValueNotifyingHost(norm);
    param->endChangeGesture();

    reshuffleRequested_.store(true, std::memory_order_release);
}

void SliceChaosAudioProcessor::triggerReshuffle() {
    reshuffleRequested_.store(true, std::memory_order_release);
}

void SliceChaosAudioProcessor::swapSlices(int slotA, int slotB) { engine_.swapSlices(slotA, slotB); }
void SliceChaosAudioProcessor::setSliceSourceIndex(int slot, int sourceIndex) { engine_.setSliceSourceIndex(slot, sourceIndex); }
void SliceChaosAudioProcessor::setSliceFxMask(int slot, uint32_t fxMask) { engine_.setSliceFxMask(slot, fxMask); }
void SliceChaosAudioProcessor::toggleSliceFxBit(int slot, uint32_t fxBit) { engine_.toggleSliceFxBit(slot, fxBit); }
void SliceChaosAudioProcessor::setSliceFilterMode(int slot, SliceChaos::FilterMode mode) { engine_.setSliceFilterMode(slot, mode); }
void SliceChaosAudioProcessor::setSliceFxIntensity(int slot, float intensity) { engine_.setSliceFxIntensity(slot, intensity); }
void SliceChaosAudioProcessor::setSlicePitchSemitones(int slot, float semitones) { engine_.setSlicePitchSemitones(slot, semitones); }
void SliceChaosAudioProcessor::setSliceReversed(int slot, bool reversed) { engine_.setSliceReversed(slot, reversed); }
void SliceChaosAudioProcessor::setSliceLength(int slot, float lengthRatio) { engine_.setSliceLength(slot, lengthRatio); }
void SliceChaosAudioProcessor::setSliceGain(int slot, float gain) { engine_.setSliceGain(slot, gain); }
void SliceChaosAudioProcessor::setSliceCustomRegion(int slot, float startNorm, float endNorm) { engine_.setSliceCustomRegion(slot, startNorm, endNorm); }
void SliceChaosAudioProcessor::clearSliceCustomRegion(int slot) { engine_.clearSliceCustomRegion(slot); }
int SliceChaosAudioProcessor::addCustomSlice(float startNorm, float endNorm) { return engine_.addCustomSlice(startNorm, endNorm); }
bool SliceChaosAudioProcessor::removeSlice(int slot) { return engine_.removeSlice(slot); }

void SliceChaosAudioProcessor::getStateInformation(juce::MemoryBlock& destData) {
    auto state = apvts_.copyState();
    std::unique_ptr<juce::XmlElement> xml(state.createXml());
    if (xml != nullptr) {
        std::array<SliceChaos::SliceInfo, SliceChaos::SliceChaosEngine::kMaxSlices> slices{};
        int numSlices = 16;
        bool isManual = false;
        engine_.getPatternState(slices, numSlices, isManual);

        auto* patXml = xml->createNewChildElement("CUSTOM_PATTERN");
        patXml->setAttribute("version", 2);
        patXml->setAttribute("numSlices", numSlices);
        patXml->setAttribute("manual", isManual ? 1 : 0);

        for (int i = 0; i < numSlices; ++i) {
            const auto& sl = slices[static_cast<size_t>(i)];
            auto* slotXml = patXml->createNewChildElement("SLICE");
            slotXml->setAttribute("idx", i);
            slotXml->setAttribute("src", sl.sourceSlice);
            slotXml->setAttribute("pitch", static_cast<double>(sl.pitchSemitones));
            slotXml->setAttribute("rev", sl.reversed ? 1 : 0);
            slotXml->setAttribute("rep", sl.repeated ? 1 : 0);
            slotXml->setAttribute("fxMask", static_cast<int>(sl.fxMask));
            slotXml->setAttribute("fltMode", static_cast<int>(sl.filterMode));
            slotXml->setAttribute("fxA", static_cast<double>(sl.fxParamA));
            slotXml->setAttribute("fxInt", static_cast<double>(sl.fxIntensity));
            slotXml->setAttribute("len", static_cast<double>(sl.lengthRatio));
            slotXml->setAttribute("gain", static_cast<double>(sl.gain));
            slotXml->setAttribute("useReg", sl.useCustomRegion ? 1 : 0);
            slotXml->setAttribute("regS", static_cast<double>(sl.regionStart));
            slotXml->setAttribute("regE", static_cast<double>(sl.regionEnd));
        }

        copyXmlToBinary(*xml, destData);
    }
}

void SliceChaosAudioProcessor::setStateInformation(const void* data, int sizeInBytes) {
    std::unique_ptr<juce::XmlElement> xmlState(getXmlFromBinary(data, sizeInBytes));
    if (xmlState != nullptr && xmlState->hasTagName(apvts_.state.getType())) {
        auto* patXml = xmlState->getChildByName("CUSTOM_PATTERN");
        std::array<SliceChaos::SliceInfo, SliceChaos::SliceChaosEngine::kMaxSlices> slices{};
        int numSlices = 0;
        bool isManual = false;

        if (patXml != nullptr) {
            numSlices = juce::jlimit(1, SliceChaos::SliceChaosEngine::kMaxSlices,
                                     patXml->getIntAttribute("numSlices", 16));
            isManual = (patXml->getIntAttribute("manual", 0) != 0);

            for (auto* slotXml : patXml->getChildWithTagNameIterator("SLICE")) {
                const int idx = slotXml->getIntAttribute("idx", -1);
                if (idx >= 0 && idx < numSlices) {
                    SliceChaos::SliceInfo info;
                    info.sourceSlice = slotXml->getIntAttribute("src", idx);
                    info.pitchSemitones = static_cast<float>(slotXml->getDoubleAttribute("pitch", 0.0));
                    info.reversed = (slotXml->getIntAttribute("rev", 0) != 0);
                    info.repeated = (slotXml->getIntAttribute("rep", 0) != 0);
                    info.fxMask = static_cast<uint32_t>(slotXml->getIntAttribute("fxMask", 0));
                    info.filterMode = static_cast<SliceChaos::FilterMode>(
                        juce::jlimit(0, static_cast<int>(SliceChaos::FilterMode::Count) - 1,
                                     slotXml->getIntAttribute("fltMode", 0)));
                    info.fxParamA = static_cast<float>(slotXml->getDoubleAttribute("fxA", 0.5));
                    info.fxIntensity = static_cast<float>(slotXml->getDoubleAttribute("fxInt", 0.75));
                    info.lengthRatio = static_cast<float>(slotXml->getDoubleAttribute("len", 1.0));
                    info.gain = static_cast<float>(slotXml->getDoubleAttribute("gain", 1.0));
                    info.useCustomRegion = (slotXml->getIntAttribute("useReg", 0) != 0);
                    info.regionStart = static_cast<float>(slotXml->getDoubleAttribute("regS", 0.0));
                    info.regionEnd = static_cast<float>(slotXml->getDoubleAttribute("regE", 0.125));
                    slices[static_cast<size_t>(idx)] = info;
                }
            }
            xmlState->removeChildElement(patXml, true);
        }

        apvts_.replaceState(juce::ValueTree::fromXml(*xmlState));

        if (numSlices > 0 && isManual) {
            engine_.applyPatternState(slices, numSlices, true);
        }
    }
}

juce::AudioProcessorEditor* SliceChaosAudioProcessor::createEditor() {
    return new SliceChaosAudioProcessorEditor(*this);
}

juce::AudioProcessor* JUCE_CALLTYPE createPluginFilter() {
    return new SliceChaosAudioProcessor();
}
