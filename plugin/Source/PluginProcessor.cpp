#include "PluginProcessor.h"
#include "PluginEditor.h"

namespace
{
    // The order of the fast-access table (the same as the control list).
    enum Slot
    {
        sMode, sIn1Src, sIn1Lvl, sIn2Src, sIn2Lvl, sIn3Src, sIn3Lvl,
        sCutoff, sFine, sRes, sKeys, sSnap, sScale, sKey,
        sFmSrc, sFmAmt,
        sLevel, sMix, sLimit, sQuality,
        sRoute, sBias,
        sStrikeBy, sDecay, sSweep, sVelocity, sStrike,
        sFollowFrom, sFollowAtt, sFollowRel, sThreshold, sToCv,
        sCvSrc, sCvAmt, sCvVca, sCvCutoff, sCvRes, sCvDecay,
        sLfo1Rate, sLfo1Shape, sLfo1Sync, sLfo2Rate, sLfo2Shape, sLfo2Sync,
        sEnvA, sEnvD, sEnvS, sEnvR, sOctSrc, sOctDepth,
        kSlots
    };
    static_assert (kSlots == HlParams::kNumControls, "every control has a slot");
}

HashigoAudioProcessor::HashigoAudioProcessor()
    : AudioProcessor (BusesProperties()
                          .withInput  ("Input",     juce::AudioChannelSet::stereo(), true)
                          .withInput  ("Sidechain", juce::AudioChannelSet::stereo(), true)
                          .withOutput ("Output",    juce::AudioChannelSet::stereo(), true)),
      apvts (*this, nullptr, "Parameters", HlParams::createLayout())
{
    int i = 0;
    for (auto* base : getParameters())
        if (auto* rp = dynamic_cast<juce::RangedAudioParameter*> (base))
            if (i < HlParams::kNumControls) { prm[i] = rp; p[i++] = apvts.getRawParameterValue (rp->paramID); }
    jassert (i == HlParams::kNumControls);
    // So the panel shows the right values even before Logic starts the audio (Logic prepares it again anyway).
    engine.setParams (readParams());
    engine.prepare (48000.0, 512);
}

hl::Params HashigoAudioProcessor::readParams() const
{
    auto v = [this] (int s) { return p[s]->load (std::memory_order_relaxed); };
    auto n = [this] (int s) { return juce::roundToInt (p[s]->load (std::memory_order_relaxed)); };
    auto b = [this] (int s) { return p[s]->load (std::memory_order_relaxed) > 0.5f; };
    hl::Params P;
    P.mode = n (sMode);
    P.in1Source = n (sIn1Src); P.in1Level = v (sIn1Lvl); P.in2Source = n (sIn2Src); P.in2Level = v (sIn2Lvl);
    P.in3Source = n (sIn3Src); P.in3Level = v (sIn3Lvl);
    P.cutoff = v (sCutoff); P.fine = v (sFine); P.resonance = v (sRes); P.keys = v (sKeys);
    P.snap = n (sSnap); P.scale = n (sScale); P.key = n (sKey);
    P.fmSource = n (sFmSrc); P.fmAmount = v (sFmAmt);
    P.level = v (sLevel); P.mix = v (sMix); P.limit = b (sLimit); P.quality = n (sQuality);
    P.vcaRoute = n (sRoute); P.bias = v (sBias);
    P.strikeBy = n (sStrikeBy); P.decay = v (sDecay); P.sweep = v (sSweep); P.velocity = b (sVelocity); P.strike = b (sStrike);
    P.followFrom = n (sFollowFrom); P.followAttack = v (sFollowAtt); P.followRelease = v (sFollowRel);
    P.threshold = v (sThreshold); P.toCv = n (sToCv);
    P.cvSource = n (sCvSrc); P.cvAmount = v (sCvAmt);
    P.cvVca = b (sCvVca); P.cvCutoff = b (sCvCutoff); P.cvRes = b (sCvRes); P.cvDecay = b (sCvDecay);
    P.lfoRate[0] = v (sLfo1Rate); P.lfoShape[0] = n (sLfo1Shape); P.lfoSync[0] = b (sLfo1Sync);
    P.lfoRate[1] = v (sLfo2Rate); P.lfoShape[1] = n (sLfo2Shape); P.lfoSync[1] = b (sLfo2Sync);
    P.envAttack = v (sEnvA); P.envDecay = v (sEnvD); P.envSustain = v (sEnvS); P.envRelease = v (sEnvR);
    P.octSource = n (sOctSrc); P.octDepth = v (sOctDepth);
    return P;
}

void HashigoAudioProcessor::writeParams (const hl::Params& P)
{
    auto set = [this] (int s, float real)
    {
        auto* r = prm[s];
        const float v = r->convertTo0to1 (real);
        if (std::fabs (r->getValue() - v) > 1.0e-7f) r->setValueNotifyingHost (v);
    };
    auto f = [] (bool b) { return b ? 1.0f : 0.0f; };
    set (sMode, (float) P.mode);
    set (sIn1Src, (float) P.in1Source); set (sIn1Lvl, P.in1Level); set (sIn2Src, (float) P.in2Source); set (sIn2Lvl, P.in2Level);
    set (sIn3Src, (float) P.in3Source); set (sIn3Lvl, P.in3Level);
    set (sCutoff, P.cutoff); set (sFine, P.fine); set (sRes, P.resonance); set (sKeys, P.keys);
    // (Pitch Snap, Scale, Key: never set by a preset)
    set (sFmSrc, (float) P.fmSource); set (sFmAmt, P.fmAmount);
    set (sLevel, P.level); set (sMix, P.mix); set (sLimit, f (P.limit));
    // (Quality: never set by a preset)
    set (sRoute, (float) P.vcaRoute); set (sBias, P.bias);
    set (sStrikeBy, (float) P.strikeBy); set (sDecay, P.decay); set (sSweep, P.sweep); set (sVelocity, f (P.velocity)); set (sStrike, 0.0f);
    set (sFollowFrom, (float) P.followFrom); set (sFollowAtt, P.followAttack); set (sFollowRel, P.followRelease);
    set (sThreshold, P.threshold); set (sToCv, (float) P.toCv);
    set (sCvSrc, (float) P.cvSource); set (sCvAmt, P.cvAmount);
    set (sCvVca, f (P.cvVca)); set (sCvCutoff, f (P.cvCutoff)); set (sCvRes, f (P.cvRes)); set (sCvDecay, f (P.cvDecay));
    set (sLfo1Rate, P.lfoRate[0]); set (sLfo1Shape, (float) P.lfoShape[0]); set (sLfo1Sync, f (P.lfoSync[0]));
    set (sLfo2Rate, P.lfoRate[1]); set (sLfo2Shape, (float) P.lfoShape[1]); set (sLfo2Sync, f (P.lfoSync[1]));
    set (sEnvA, P.envAttack); set (sEnvD, P.envDecay); set (sEnvS, P.envSustain); set (sEnvR, P.envRelease);
    set (sOctSrc, (float) P.octSource); set (sOctDepth, P.octDepth);
}

void HashigoAudioProcessor::setCurrentProgram (int index)
{
    index = juce::jlimit (0, hl::presets::kNumPresets - 1, index);
    writeParams (hl::presets::presetParams (index, readParams()));
    currentPreset = index;
}

void HashigoAudioProcessor::prepareToPlay (double sampleRate, int samplesPerBlock)
{
    engine.setParams (readParams());
    engine.prepare (sampleRate, samplesPerBlock);
    setLatencySamples (engine.latencySamples());
    const size_t n = (size_t) juce::jmax (samplesPerBlock, 16384);
    for (auto* v : { &inL, &inR, &scL, &scR, &outL, &outR }) v->assign (n, 0.0f);
}

bool HashigoAudioProcessor::isBusesLayoutSupported (const BusesLayout& layouts) const
{
    const auto out = layouts.getMainOutputChannelSet();
    if (out != juce::AudioChannelSet::mono() && out != juce::AudioChannelSet::stereo())
        return false;
    auto okInput = [] (const juce::AudioChannelSet& s, bool mayBeOff)
    {
        return (mayBeOff && s.isDisabled()) || s == juce::AudioChannelSet::mono() || s == juce::AudioChannelSet::stereo();
    };
    return layouts.inputBuses.size() == 2
        && okInput (layouts.getChannelSet (true, 0), false)
        && okInput (layouts.getChannelSet (true, 1), true);
}

void HashigoAudioProcessor::handleMidi (const juce::MidiMessage& m)
{
    if (m.isNoteOn())                                engine.noteOn (m.getNoteNumber(), m.getFloatVelocity());
    else if (m.isNoteOff())                          engine.noteOff (m.getNoteNumber());
    else if (m.isAllNotesOff() || m.isAllSoundOff()) engine.allNotesOff();
}

void HashigoAudioProcessor::processBlock (juce::AudioBuffer<float>& buffer, juce::MidiBuffer& midi)
{
    juce::ScopedNoDenormals noDenormals;
    engine.setParams (readParams());
    {
        // Logic's tempo and bar, for the synced LFOs
        double bpm = 120.0, ppq = -1.0;
        bool playing = false;
        if (auto* ph = getPlayHead())
            if (const auto pos = ph->getPosition())
            {
                bpm = pos->getBpm().orFallback (120.0);
                playing = pos->getIsPlaying();
                if (const auto q = pos->getPpqPosition()) ppq = *q;
            }
        engine.setTransport (bpm, playing, ppq);
    }

    const int n = buffer.getNumSamples();
    auto out = getBusBuffer (buffer, false, 0);
    const int numOut = out.getNumChannels();
    if (numOut == 0 || n > (int) outL.size()) { midi.clear(); return; }

    // The inputs and the output share memory, so the inputs are copied out first.
    auto copyIn = [n] (const juce::AudioBuffer<float>& in, std::vector<float>& l, std::vector<float>& r, bool& stereo) -> bool
    {
        if (in.getNumChannels() == 0) return false;
        juce::FloatVectorOperations::copy (l.data(), in.getReadPointer (0), n);
        stereo = in.getNumChannels() > 1;
        if (stereo) juce::FloatVectorOperations::copy (r.data(), in.getReadPointer (1), n);
        return true;
    };
    bool inStereo = false, scStereo = false;
    const bool haveIn = copyIn (getBusBuffer (buffer, true, 0), inL, inR, inStereo);
    bool haveSc = false;
    if (auto* sc = getBus (true, 1); sc != nullptr && sc->isEnabled())
        haveSc = copyIn (getBusBuffer (buffer, true, 1), scL, scR, scStereo);

    // Render up to each MIDI event, then apply it, so strikes and key tracking land exactly where they are in the bar.
    int pos = 0;
    auto renderTo = [&] (int end)
    {
        if (end <= pos) return;
        engine.process (haveIn ? inL.data() + pos : nullptr, haveIn && inStereo ? inR.data() + pos : nullptr,
                        haveSc ? scL.data() + pos : nullptr, haveSc && scStereo ? scR.data() + pos : nullptr,
                        outL.data() + pos, outR.data() + pos, end - pos);
        pos = end;
    };
    for (const auto meta : midi)
    {
        renderTo (juce::jlimit (0, n, meta.samplePosition));
        handleMidi (meta.getMessage());
    }
    renderTo (n);

    if (numOut == 1)
        for (int i = 0; i < n; ++i) out.getWritePointer (0)[i] = 0.5f * (outL[(size_t) i] + outR[(size_t) i]);
    else
    {
        juce::FloatVectorOperations::copy (out.getWritePointer (0), outL.data(), n);
        juce::FloatVectorOperations::copy (out.getWritePointer (1), outR.data(), n);
        for (int c = 2; c < numOut; ++c) out.clear (c, 0, n);
    }
    midi.clear();
}

juce::AudioProcessorEditor* HashigoAudioProcessor::createEditor()
{
    return new HashigoAudioProcessorEditor (*this);
}

void HashigoAudioProcessor::getStateInformation (juce::MemoryBlock& destData)
{
    auto state = apvts.copyState();
    state.setProperty ("zoom", zoom.load(), nullptr);
    state.setProperty ("preset", currentPreset.load(), nullptr);   // the Preset menu's entry (0 = Init)
    if (auto xml = state.createXml())
    {
        xml->setAttribute ("pluginVersion", JucePlugin_VersionString);
        copyXmlToBinary (*xml, destData);
    }
}

void HashigoAudioProcessor::setStateInformation (const void* data, int sizeInBytes)
{
    if (auto xml = getXmlFromBinary (data, sizeInBytes))
        if (xml->hasTagName (apvts.state.getType()))
        {
            const auto tree = juce::ValueTree::fromXml (*xml);
            apvts.replaceState (tree);
            if (tree.hasProperty ("zoom")) setZoom ((int) tree["zoom"]);
            currentPreset = tree.hasProperty ("preset") ? juce::jlimit (0, hl::presets::kNumPresets - 1, (int) tree["preset"]) : 0;
        }
}

juce::AudioProcessor* JUCE_CALLTYPE createPluginFilter()
{
    return new HashigoAudioProcessor();
}
