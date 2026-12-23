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

    // Query DAW host tempo & transport position (JUCE 8 Optional API)
    bool hostPlaying = false;
    double hostBpm = 140.0;
    double hostPpq = 0.0;

    if (auto* ph = getPlayHead()) {
        if (auto pos = ph->getPosition()) {
            hostPlaying = pos->getIsPlaying();
            if (auto bpmOpt = pos->getBpm()) {
                hostBpm = *bpmOpt;
            }
            if (auto ppqOpt = pos->getPpqPosition()) {
                hostPpq = *ppqOpt;
            }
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

void SliceChaosAudioProcessor::getStateInformation(juce::MemoryBlock& destData) {
    auto state = apvts_.copyState();
    std::unique_ptr<juce::XmlElement> xml(state.createXml());
    if (xml != nullptr) {
        copyXmlToBinary(*xml, destData);
    }
}

void SliceChaosAudioProcessor::setStateInformation(const void* data, int sizeInBytes) {
    std::unique_ptr<juce::XmlElement> xmlState(getXmlFromBinary(data, sizeInBytes));
    if (xmlState != nullptr && xmlState->hasTagName(apvts_.state.getType())) {
        apvts_.replaceState(juce::ValueTree::fromXml(*xmlState));
    }
}

juce::AudioProcessorEditor* SliceChaosAudioProcessor::createEditor() {
    return new SliceChaosAudioProcessorEditor(*this);
}

juce::AudioProcessor* JUCE_CALLTYPE createPluginFilter() {
    return new SliceChaosAudioProcessor();
}
