#include "Parameters.h"
#include <hashigo/Params.h>
#include <hashigo/Scales.h>

namespace HlParams
{
namespace
{
    using Layout = juce::AudioProcessorValueTreeState::ParameterLayout;
    using TextFn = std::function<juce::String (float, int)>;

    juce::String u8 (const char* s) { return juce::String (juce::CharPointer_UTF8 (s)); }

    void addFloat (Layout& l, const char* id, const juce::String& name, float lo, float hi, float def, TextFn text)
    {
        l.add (std::make_unique<juce::AudioParameterFloat> (
            juce::ParameterID { id, 1 }, name, juce::NormalisableRange<float> (lo, hi, 0.0f), def,
            juce::AudioParameterFloatAttributes().withStringFromValueFunction (std::move (text))));
    }
    void addChoice (Layout& l, const char* id, const juce::String& name, const juce::StringArray& items, int def)
    {
        l.add (std::make_unique<juce::AudioParameterChoice> (juce::ParameterID { id, 1 }, name, items, def));
    }
    void addBool (Layout& l, const char* id, const juce::String& name, bool def)
    {
        l.add (std::make_unique<juce::AudioParameterBool> (juce::ParameterID { id, 1 }, name, def));
    }
    juce::String dbText (float db, bool plus = true)
    {
        if (db <= -119.0f) return "-inf dB";
        const bool small = std::fabs (db) < 9.95f;
        return (plus && db > 0.05f ? "+" : "") + (small ? juce::String (db, 1) : juce::String (juce::roundToInt (db))) + " dB";
    }
}

juce::StringArray in1Sources()          { return { "Track", "Side chain", "Noise", "Note saw" }; }
juce::StringArray inSubSources (int in) { return { in == 2 ? "Sub (from In 1)" : "Sub (from In 2)", "Side chain", "Noise", "Note saw" }; }
juce::StringArray fmSources()           { return { "Off", "Note sine", "Side chain", "LFO 1", "LFO 2", "Envelope" }; }
juce::StringArray strikeSources()       { return { "Notes", "Gate", "Notes or Gate", "LFO 1", "LFO 2" }; }
juce::StringArray cvSources()           { return { "Normal (Gate/Follow)", "Side chain", "LFO 1", "LFO 2", "Envelope", "Note sine" }; }
juce::StringArray octSources()          { return { "Off", "LFO 1", "LFO 2", "Envelope", "Follower", "Note sine", "Side chain" }; }
juce::StringArray lfoShapes()           { return { "Sine", "Triangle", "Saw up", "Saw down", "Square", "Random steps", "Random smooth" }; }

juce::StringArray scaleNames()
{
    juce::StringArray s { "Off" };
    for (const auto& sc : hl::scales::kScales) s.add (sc.name);
    return s;
}

juce::StringArray keyNames() { return { "C", "C#", "D", "D#", "E", "F", "F#", "G", "G#", "A", "A#", "B" }; }

juce::String mixLevelText (float v) { const float g = hl::mixGain (v); return dbText (g <= 1.0e-6f ? -120.0f : 20.0f * std::log10 (g)); }

juce::String cutoffText (float v)
{
    char buf[32];
    hl::formatHz (hl::cutoffHz (v), buf, (int) sizeof (buf));
    return buf;
}

juce::String fineText (float cents)
{
    const int c = juce::roundToInt (cents);
    return (c > 0 ? "+" : "") + juce::String (c) + " ct";
}

juce::String resonanceText (float v)
{
    if (v >= hl::kOscAt) return "SELF-OSC";
    const float d = hl::peakDb (hl::resonanceK (v));
    if (d < 0.05f) return "0 dB";
    return "+" + juce::String (d, 1) + " dB";
}

juce::String percentText (float v) { return juce::String (juce::roundToInt (v * 100.0f)) + "%"; }
juce::String signedPercentText (float v) { const int p = juce::roundToInt (v * 100.0f); return (p > 0 ? "+" : "") + juce::String (p) + "%"; }
juce::String levelText (float v) { return dbText (hl::levelDb (v)); }
juce::String biasText (float v) { return dbText (hl::vcaDb (v)); }

juce::String decayText (float v)
{
    const float s = hl::decaySeconds (v);
    return s < 1.0f ? juce::String (juce::roundToInt (s * 1000.0f)) + " ms" : juce::String (s, 2) + " s";
}

juce::String sweepText (float v) { return "+" + juce::String (v * hl::kSweepMaxOct, 1) + " oct"; }

juce::String msText (float ms)
{
    if (ms >= 1000.0f) return juce::String (ms / 1000.0f, 2) + " s";
    return (ms < 9.95f ? juce::String (ms, 1) : juce::String (juce::roundToInt (ms))) + " ms";
}

juce::String thresholdText (float db) { return dbText (db, false); }

juce::String lfoRateText (float v, bool sync)
{
    if (sync) return hl::kDivisionNames[hl::divisionIndex (v)];
    const float hz = hl::lfoHz (v);
    return juce::String (hz, hz < 1.0f ? 2 : 1) + " Hz";
}

juce::String octDepthText (float v)
{
    const float o = v * hl::kOctModMax;
    return (o > 0.004f ? "+" : "") + juce::String (o, 1) + " oct";
}

juce::AudioProcessorValueTreeState::ParameterLayout createLayout()
{
    Layout l;
    const hl::Params d;
    auto textOf = [] (juce::String (*fn) (float)) { return [fn] (float v, int) { return fn (v); }; };

    addChoice (l, mode, "Mode", { u8 ("tr\xc3\xa0igh"), u8 ("\xc3\xa0radh") }, d.mode);
    // mixer
    addChoice (l, in1Source, "In 1 source", in1Sources(), d.in1Source);
    addFloat (l, in1Level, "In 1 level", 0.0f, 1.0f, d.in1Level, textOf (mixLevelText));
    addChoice (l, in2Source, "In 2 source", inSubSources (2), d.in2Source);
    addFloat (l, in2Level, "In 2 level", 0.0f, 1.0f, d.in2Level, textOf (mixLevelText));
    addChoice (l, in3Source, "In 3 source", inSubSources (3), d.in3Source);
    addFloat (l, in3Level, "In 3 level", 0.0f, 1.0f, d.in3Level, textOf (mixLevelText));
    // filter
    addFloat (l, cutoff, "Cutoff", 0.0f, 1.0f, d.cutoff, textOf (cutoffText));
    addFloat (l, fine, "Fine", -600.0f, 600.0f, d.fine, textOf (fineText));
    addFloat (l, resonance, "Resonance", 0.0f, 1.0f, d.resonance, textOf (resonanceText));
    addFloat (l, keys, "Keys", 0.0f, 1.0f, d.keys, textOf (percentText));
    addChoice (l, pitchSnap, "Pitch Snap", { "Off", "Semitones", "Steps" }, 0);
    addChoice (l, pitchScale, "Pitch Scale", scaleNames(), 0);
    addChoice (l, pitchKey, "Key", keyNames(), 0);
    // FM
    addChoice (l, fmSource, "FM source", fmSources(), d.fmSource);
    addFloat (l, fmAmount, "FM amount", 0.0f, 1.0f, d.fmAmount, textOf (percentText));
    // output
    addFloat (l, level, "Level", 0.0f, 1.0f, d.level, textOf (levelText));
    addFloat (l, mix, "Mix", 0.0f, 1.0f, d.mix, textOf (percentText));
    addBool (l, limit, "Limit", d.limit);
    addChoice (l, quality, "Quality", { "2x", "4x", "8x" }, d.quality);
    // àradh: VCA
    addChoice (l, vcaRoute, "VCA route", { "Pre", "Post" }, d.vcaRoute);
    addFloat (l, bias, "Bias", 0.0f, 1.0f, d.bias, textOf (biasText));
    // àradh: Strike
    addChoice (l, strikeBy, "Strike by", strikeSources(), d.strikeBy);
    addFloat (l, decay, "Decay", 0.0f, 1.0f, d.decay, textOf (decayText));
    addFloat (l, sweep, "Sweep", 0.0f, 1.0f, d.sweep, textOf (sweepText));
    addBool (l, velocity, "Velocity", d.velocity);
    addBool (l, strike, "Strike", d.strike);
    // àradh: Follower and Gate
    addChoice (l, followFrom, "Follow from", { "Pre", "Post" }, d.followFrom);
    addFloat (l, followAttack, "Follow attack", 0.0f, 1.0f, d.followAttack, [] (float v, int) { return msText (hl::followAttackMs (v)); });
    addFloat (l, followRelease, "Follow release", 0.0f, 1.0f, d.followRelease, [] (float v, int) { return msText (hl::followReleaseMs (v)); });
    addFloat (l, threshold, "Threshold", -60.0f, 0.0f, d.threshold, textOf (thresholdText));
    addChoice (l, toCv, "To CV", { "Off", "Follow", "Gate" }, d.toCv);
    // àradh: CV
    addChoice (l, cvSource, "CV source", cvSources(), d.cvSource);
    addFloat (l, cvAmount, "CV amount", -1.0f, 1.0f, d.cvAmount, textOf (signedPercentText));
    addBool (l, cvVca, "CV to VCA", d.cvVca);
    addBool (l, cvCutoff, "CV to Cutoff", d.cvCutoff);
    addBool (l, cvRes, "CV to Resonance", d.cvRes);
    addBool (l, cvDecay, "CV to Decay", d.cvDecay);
    // milestone 2 (modulation)
    auto rate = [] (float v, int) { return lfoRateText (v, false); };
    addFloat (l, lfo1Rate, "LFO 1 rate", 0.0f, 1.0f, d.lfoRate[0], rate);
    addChoice (l, lfo1Shape, "LFO 1 shape", lfoShapes(), d.lfoShape[0]);
    addBool (l, lfo1Sync, "LFO 1 sync", d.lfoSync[0]);
    addFloat (l, lfo2Rate, "LFO 2 rate", 0.0f, 1.0f, d.lfoRate[1], rate);
    addChoice (l, lfo2Shape, "LFO 2 shape", lfoShapes(), d.lfoShape[1]);
    addBool (l, lfo2Sync, "LFO 2 sync", d.lfoSync[1]);
    addFloat (l, envAttack, "Envelope attack", 0.0f, 1.0f, d.envAttack, [] (float v, int) { return msText (hl::envAttackMs (v)); });
    addFloat (l, envDecay, "Envelope decay", 0.0f, 1.0f, d.envDecay, [] (float v, int) { return msText (hl::envTimeMs (v)); });
    addFloat (l, envSustain, "Envelope sustain", 0.0f, 1.0f, d.envSustain, textOf (percentText));
    addFloat (l, envRelease, "Envelope release", 0.0f, 1.0f, d.envRelease, [] (float v, int) { return msText (hl::envTimeMs (v)); });
    addChoice (l, octSource, "1V/Oct source", octSources(), d.octSource);
    addFloat (l, octDepth, "1V/Oct depth", -1.0f, 1.0f, d.octDepth, textOf (octDepthText));
    return l;
}
}
