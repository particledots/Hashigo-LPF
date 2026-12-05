// Hashigo LPF engine: the factory presets (Logic's preset menu and the panel's). Header only, plain C++17.
//
// A preset starts from the first-load settings and changes what it needs. It never changes Pitch Snap, Scale, Key or
// Quality (nor Zoom): those are kept from the settings in use (presetParams' 'keep').
//
// Level matching (0.2.0): each preset's Level is set so that it comes out as loud as the test material goes in, within
// 1 dB, averaged over pink noise, a drum loop and a bass line (each at -18 dB RMS). Presets that make their own sound
// from notes (marked byNotes) are played with the bass line's notes and matched to the same -18 dB RMS. The engine test
// measures this on every build ("--match" prints the Level that would match).
//
// Seven are the patch examples of the manuals: from tràigh's, Sine Waveform Generator and Audio Rate Filter (tràigh's
// East Coast Synth Voice needs an outside VCA, so the àradh version is used); from àradh's, East Coast Synth Voice, West
// Coast Synth Voice, Compressor, Expander and Noise Gate. àradh's Impulse Envelope Extractor is left out: it is about the
// Gate/Follow jack's output, which a plugin cannot send out. Where a manual patches in a keyboard or a sequencer, the
// MIDI notes do it; where it patches in an envelope generator, the Envelope does.

#pragma once
#include "Params.h"

namespace hl
{
namespace presets
{
    struct Info
    {
        const char* name;          // Logic's preset menu, and the panel's list
        const char* shortName;     // the panel's menu pill
        const char* line1;         // the panel's two lines about it
        const char* line2;
        bool byNotes;              // makes its own sound when notes play (matched with notes)
    };

    inline constexpr int kNumPresets = 15;
    inline constexpr Info kInfo[kNumPresets] = {
        { "Init",                    "INIT",          "first-load settings",       "",                     false },
        { "East Coast Synth Voice",  "E COAST VOICE", "\xc3\xa0radh manual patch", "play notes",           true },
        { "Sine Waveform Generator", "SINE GEN",      "tr\xc3\xa0igh manual patch", "play notes",          true },
        { "Audio Rate Filter",       "AUDIO RATE",    "tr\xc3\xa0igh manual patch", "notes set the rate",  false },
        { "West Coast Synth Voice",  "W COAST VOICE", "\xc3\xa0radh manual patch", "play notes",           true },
        { "Compressor",              "COMPRESSOR",    "\xc3\xa0radh manual patch", "follower on the VCA",  false },
        { "Expander",                "EXPANDER",      "\xc3\xa0radh manual patch", "follower on the VCA",  false },
        { "Noise Gate",              "NOISE GATE",    "\xc3\xa0radh manual patch", "gate on the VCA",      false },
        { "Warm Drive",              "WARM DRIVE",    "three inputs, two subs",    "driven",               false },
        { "Bar Sweep",               "BAR SWEEP",     "LFO 1, one bar",            "on 1V/Oct",            false },
        { "Eighth Wobble",           "WOBBLE",        "LFO 2, eighth notes",       "on 1V/Oct",            false },
        { "Auto Wah",                "AUTO WAH",      "the follower",              "on 1V/Oct",            false },
        { "Random Steps",            "RND STEPS",     "LFO 1, sixteenths",         "random steps, 1V/Oct", false },
        { "Struck Eighths",          "STRUCK 8THS",   "LFO 1 strikes",             "every eighth note",    false },
        { "Drum Pings",              "DRUM PINGS",    "the gate strikes",          "on every hit",         false },
    };

    // Each preset's Level (dB), from level matching (Init keeps the first-load +6.4 dB).
    inline constexpr float kLevelDb[kNumPresets] = { 0.0f, -0.4f, -6.0f, 10.4f, 2.4f, 0.3f, -4.2f, -8.4f,
                                                     3.4f, 6.9f, 7.8f, 6.9f, 7.1f, 10.2f, 4.8f };

    // The Level knob for a level in dB (the inverse of levelGain).
    inline float levelKnobFor (float dB)
    {
        if (dB <= 0.0f) return kLevelUnity * std::pow (10.0f, dB / 60.0f);
        return kLevelUnity + (1.0f - kLevelUnity) * std::min (dB, 12.0f) / 12.0f;
    }
    // The Rate knob position that picks a synced length (kDivisionNames), in the middle of its step.
    inline float divisionKnob (int index) { return ((float) index + 0.5f) / (float) kNumDivisions; }
    // The Rate knob position for a free rate in Hz.
    inline float rateKnob (float hz) { return std::log (hz / 0.01f) / std::log (2000.0f); }
    // Knob positions for times.
    inline float envAttackKnob (float ms) { return std::log (ms / 0.5f) / std::log (4000.0f); }
    inline float envTimeKnob (float ms) { return std::log (ms / 5.0f) / std::log (2000.0f); }
    inline float decayKnobFor (float s) { return std::log (s / 0.010f) / std::log (500.0f); }
    inline float followAttackKnob (float ms) { return std::log (ms / 0.1f) / std::log (1000.0f); }
    inline float followReleaseKnob (float ms) { return std::log (ms / 5.0f) / std::log (400.0f); }

    // The settings without the matched Level (used by the level matching).
    inline Params presetBase (int index, const Params& keep)
    {
        Params p;                                         // the first-load settings
        p.snap = keep.snap; p.scale = keep.scale; p.key = keep.key; p.quality = keep.quality;
        // àradh presets where nothing should strike (the manual's patch has nothing in Strike): Strike by Gate with the
        // gate's Threshold at the top, following the mixer, which never gets there at unity
        auto noStrike = [&p] { p.strikeBy = StrikeGate; p.threshold = 0.0f; p.followFrom = FollowPre; };
        switch (std::clamp (index, 0, kNumPresets - 1))
        {
            case 1:   // East Coast Synth Voice (àradh manual): a saw at the note, VCA Post at Bias 0, the Envelope into
                      // the CV on the VCA and the cutoff, key tracking
                p.mode = ModeAradh;
                p.in1Source = In1NoteSaw; p.in1Level = 0.5f;
                p.cutoff = cutoffKnobFor (330.0f); p.resonance = 0.45f; p.keys = 1.0f;
                p.vcaRoute = RoutePost; p.bias = 0.0f;
                noStrike();
                p.cvSource = CvEnv; p.cvAmount = 0.5f; p.cvVca = true; p.cvCutoff = true;
                p.envAttack = envAttackKnob (3.0f); p.envDecay = envTimeKnob (250.0f); p.envSustain = 0.55f; p.envRelease = envTimeKnob (180.0f);
                break;
            case 2:   // Sine Waveform Generator (tràigh manual): Resonance full, no input, the notes play it (Keys at C4);
                      // àradh mode's own VCA, opened by the Envelope, stands in for the outside VCA
                p.mode = ModeAradh;
                p.in1Level = 0.0f;
                p.cutoff = cutoffKnobFor (261.62556f); p.resonance = 1.0f; p.keys = 1.0f;
                p.vcaRoute = RoutePost; p.bias = 0.0f;
                noStrike();
                p.cvSource = CvEnv; p.cvAmount = 0.45f; p.cvVca = true;
                p.envAttack = envAttackKnob (6.0f); p.envDecay = envTimeKnob (400.0f); p.envSustain = 0.7f; p.envRelease = envTimeKnob (300.0f);
                break;
            case 3:   // Audio Rate Filter (tràigh manual): the track and its sub, an audio-rate sine (the note's) into the
                      // 1V/Oct input and into linear FM at full
                p.in1Level = 0.5f; p.in2Level = 0.3f;
                p.cutoff = cutoffKnobFor (900.0f); p.resonance = 0.7f; p.keys = 0.0f;
                p.fmSource = FmNoteSine; p.fmAmount = 1.0f;
                p.octSource = OctNoteSine; p.octDepth = 0.15f;
                break;
            case 4:   // West Coast Synth Voice (àradh manual): a saw at the note, VCA Pre at Bias 0, the notes strike
                p.mode = ModeAradh;
                p.in1Source = In1NoteSaw; p.in1Level = 0.5f;
                p.cutoff = cutoffKnobFor (250.0f); p.resonance = 0.5f; p.keys = 1.0f;
                p.vcaRoute = RoutePre; p.bias = 0.0f;
                p.strikeBy = StrikeNotes; p.velocity = true; p.decay = decayKnobFor (0.45f); p.sweep = 0.5f;
                break;
            case 5:   // Compressor (àradh manual): VCA Pre, cutoff full, no resonance, the follower into the CV on the
                      // VCA with a negative Amount (the threshold), Bias as make-up gain
                p.mode = ModeAradh;
                p.cutoff = 1.0f; p.resonance = 0.0f; p.keys = 0.0f;
                p.vcaRoute = RoutePre; p.bias = 0.56f;
                p.toCv = ToCvFollow; p.followFrom = FollowPost;
                p.followAttack = followAttackKnob (3.0f); p.followRelease = followReleaseKnob (120.0f);
                p.cvSource = CvNormal; p.cvAmount = -0.6f; p.cvVca = true;
                break;
            case 6:   // Expander (àradh manual): VCA Post at Bias 0, the follower into the CV on the VCA, Amount up
                p.mode = ModeAradh;
                p.cutoff = 1.0f; p.resonance = 0.0f; p.keys = 0.0f;
                p.vcaRoute = RoutePost; p.bias = 0.0f;
                p.toCv = ToCvFollow; p.followFrom = FollowPost;
                p.followAttack = followAttackKnob (2.0f); p.followRelease = followReleaseKnob (150.0f);
                p.cvSource = CvNormal; p.cvAmount = 1.0f; p.cvVca = true;
                break;
            case 7:   // Noise Gate (àradh manual): VCA Post at Bias 0, the gate (following the input) into the CV on the
                      // VCA at full Amount, a quick attack and a long release
                p.mode = ModeAradh;
                p.cutoff = 1.0f; p.resonance = 0.0f; p.keys = 0.0f;
                p.vcaRoute = RoutePost; p.bias = 0.0f;
                p.toCv = ToCvGate; p.followFrom = FollowPre; p.threshold = -36.0f;
                p.followAttack = followAttackKnob (0.5f); p.followRelease = followReleaseKnob (400.0f);
                p.cvSource = CvNormal; p.cvAmount = 1.0f; p.cvVca = true;
                break;
            case 8:   // Warm Drive: the track driven, with both subs under it
                p.in1Level = 0.68f; p.in2Level = 0.36f; p.in3Level = 0.22f;
                p.cutoff = cutoffKnobFor (1500.0f); p.resonance = 0.35f; p.keys = 0.0f;
                break;
            case 9:   // Bar Sweep: LFO 1 (triangle, one bar) on the 1V/Oct input, +-2 octaves
                p.cutoff = cutoffKnobFor (800.0f); p.resonance = 0.6f; p.keys = 0.0f;
                p.lfoShape[0] = ShapeTriangle; p.lfoSync[0] = true; p.lfoRate[0] = divisionKnob (3);
                p.octSource = OctLfo1; p.octDepth = 0.5f;
                break;
            case 10:  // Eighth Wobble: LFO 2 (sine, eighth notes) on the 1V/Oct input
                p.in1Level = 0.58f;
                p.cutoff = cutoffKnobFor (450.0f); p.resonance = 0.7f; p.keys = 0.0f;
                p.lfoShape[1] = ShapeSine; p.lfoSync[1] = true; p.lfoRate[1] = divisionKnob (10);
                p.octSource = OctLfo2; p.octDepth = 0.4f;
                break;
            case 11:  // Auto Wah: the follower (from the mixer) on the 1V/Oct input
                p.cutoff = cutoffKnobFor (300.0f); p.resonance = 0.72f; p.keys = 0.0f;
                p.followFrom = FollowPre; p.followAttack = followAttackKnob (4.0f); p.followRelease = followReleaseKnob (120.0f);
                p.octSource = OctFollow; p.octDepth = 1.0f;
                break;
            case 12:  // Random Steps: LFO 1 (random steps, sixteenths) on the 1V/Oct input
                p.cutoff = cutoffKnobFor (900.0f); p.resonance = 0.65f; p.keys = 0.0f;
                p.lfoShape[0] = ShapeRandomSteps; p.lfoSync[0] = true; p.lfoRate[0] = divisionKnob (13);
                p.octSource = OctLfo1; p.octDepth = 0.35f;
                break;
            case 13:  // Struck Eighths: àradh, VCA Post nearly closed, LFO 1 (eighth notes) strikes
                p.mode = ModeAradh;
                p.cutoff = cutoffKnobFor (700.0f); p.resonance = 0.5f; p.keys = 0.0f;
                p.vcaRoute = RoutePost; p.bias = 0.06f;
                p.lfoSync[0] = true; p.lfoRate[0] = divisionKnob (10);
                p.strikeBy = StrikeLfo1; p.decay = decayKnobFor (0.24f); p.sweep = 0.4f;
                break;
            case 14:  // Drum Pings: àradh, the gate (from the input) strikes a ringing low ladder on every hit
                p.mode = ModeAradh;
                p.cutoff = cutoffKnobFor (160.0f); p.resonance = 0.86f; p.keys = 0.0f;
                p.vcaRoute = RoutePost; p.bias = 0.3f;
                p.strikeBy = StrikeGate; p.followFrom = FollowPre; p.threshold = -30.0f;
                p.followAttack = followAttackKnob (1.0f); p.followRelease = followReleaseKnob (60.0f);
                p.decay = decayKnobFor (0.35f); p.sweep = 0.5f;
                break;
            default: break;                               // Init
        }
        return p;
    }

    inline Params presetParams (int index, const Params& keep)
    {
        Params p = presetBase (index, keep);
        const int i = std::clamp (index, 0, kNumPresets - 1);
        if (i > 0) p.level = levelKnobFor (kLevelDb[i]);
        return p;
    }
} // namespace presets
} // namespace hl
