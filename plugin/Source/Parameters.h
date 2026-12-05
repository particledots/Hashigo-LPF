// Every control of Hashigo LPF, as Logic sees it.
//
// IMPORTANT: these ids, their order, ranges and menu lists were fixed in the first build (0.1.0, milestone 1) and must
// never change. Saved projects and automation refer to them. The milestone 2 controls (modulation, and the Noise and
// Note saw entries of the input menus) were already here in 0.1.0 (stored, shown dimmed) and work from 0.2.0, so nothing
// had to be added in between. If something must be added one day, add it at the END with ParameterID version 2.
//
// Not controls: Zoom (saved with the project), the Preset menu (Logic's own preset list).

#pragma once

#include <juce_audio_processors/juce_audio_processors.h>

namespace HlParams
{
    inline constexpr const char* mode          = "mode";            // tràigh / àradh
    // mixer
    inline constexpr const char* in1Source     = "in1Source";
    inline constexpr const char* in1Level      = "in1Level";
    inline constexpr const char* in2Source     = "in2Source";
    inline constexpr const char* in2Level      = "in2Level";
    inline constexpr const char* in3Source     = "in3Source";
    inline constexpr const char* in3Level      = "in3Level";
    // filter
    inline constexpr const char* cutoff        = "cutoff";
    inline constexpr const char* fine          = "fine";
    inline constexpr const char* resonance     = "resonance";
    inline constexpr const char* keys          = "keys";
    inline constexpr const char* pitchSnap     = "pitchSnap";       // Off / Semitones / Steps
    inline constexpr const char* pitchScale    = "pitchScale";      // Off + 28 scales
    inline constexpr const char* pitchKey      = "pitchKey";        // C .. B
    // FM
    inline constexpr const char* fmSource      = "fmSource";
    inline constexpr const char* fmAmount      = "fmAmount";
    // output
    inline constexpr const char* level         = "level";
    inline constexpr const char* mix           = "mix";
    inline constexpr const char* limit         = "limit";
    inline constexpr const char* quality       = "quality";         // 2x / 4x / 8x
    // àradh: VCA
    inline constexpr const char* vcaRoute      = "vcaRoute";        // Pre / Post
    inline constexpr const char* bias          = "bias";
    // àradh: Strike
    inline constexpr const char* strikeBy      = "strikeBy";
    inline constexpr const char* decay         = "decay";
    inline constexpr const char* sweep         = "sweep";
    inline constexpr const char* velocity      = "velocity";
    inline constexpr const char* strike        = "strike";          // the Strike button
    // àradh: Follower and Gate
    inline constexpr const char* followFrom    = "followFrom";      // Pre / Post
    inline constexpr const char* followAttack  = "followAttack";
    inline constexpr const char* followRelease = "followRelease";
    inline constexpr const char* threshold     = "threshold";
    inline constexpr const char* toCv          = "toCv";            // Off / Follow / Gate
    // àradh: CV
    inline constexpr const char* cvSource      = "cvSource";
    inline constexpr const char* cvAmount      = "cvAmount";
    inline constexpr const char* cvVca         = "cvVca";
    inline constexpr const char* cvCutoff      = "cvCutoff";
    inline constexpr const char* cvRes         = "cvRes";
    inline constexpr const char* cvDecay       = "cvDecay";
    // milestone 2 (modulation)
    inline constexpr const char* lfo1Rate      = "lfo1Rate";
    inline constexpr const char* lfo1Shape     = "lfo1Shape";
    inline constexpr const char* lfo1Sync      = "lfo1Sync";
    inline constexpr const char* lfo2Rate      = "lfo2Rate";
    inline constexpr const char* lfo2Shape     = "lfo2Shape";
    inline constexpr const char* lfo2Sync      = "lfo2Sync";
    inline constexpr const char* envAttack     = "envAttack";
    inline constexpr const char* envDecay      = "envDecay";
    inline constexpr const char* envSustain    = "envSustain";
    inline constexpr const char* envRelease    = "envRelease";
    inline constexpr const char* octSource     = "octSource";
    inline constexpr const char* octDepth      = "octDepth";

    inline constexpr int kNumControls = 50;

    // Menu lists (also used by the panel).
    juce::StringArray in1Sources();
    juce::StringArray inSubSources (int input);       // In 2 ("Sub (from In 1)") or In 3 ("Sub (from In 2)")
    juce::StringArray fmSources();
    juce::StringArray strikeSources();
    juce::StringArray cvSources();
    juce::StringArray octSources();
    juce::StringArray lfoShapes();
    juce::StringArray scaleNames();                   // "Off" + the 28 scales
    juce::StringArray keyNames();

    // The texts Logic shows (and the panel), for the knobs.
    juce::String mixLevelText (float v);
    juce::String cutoffText (float v);
    juce::String fineText (float cents);
    juce::String resonanceText (float v);
    juce::String percentText (float v);
    juce::String signedPercentText (float v);
    juce::String levelText (float v);
    juce::String biasText (float v);
    juce::String decayText (float v);
    juce::String sweepText (float v);
    juce::String msText (float ms);
    juce::String thresholdText (float db);
    juce::String lfoRateText (float v, bool sync);
    juce::String octDepthText (float v);

    juce::AudioProcessorValueTreeState::ParameterLayout createLayout();
}
