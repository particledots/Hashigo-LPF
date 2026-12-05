// Hashigo LPF engine: every setting the engine reads, and the curves that turn knob positions into sound settings.
// Plain C++17, no plugin code.
//
// The list matches the plugin's full control list, which was fixed in the first build (0.1.0, milestone 1) so that saved
// projects never change. The milestone 2 settings (modulation, Noise and Note saw) were already here in 0.1.0 (stored,
// silent); they work from 0.2.0.

#pragma once

#include <algorithm>
#include <cmath>
#include <cstdio>

namespace hl
{
    enum Mode { ModeTraigh = 0, ModeAradh = 1 };

    // The three mixer inputs. In 1's menu starts with the track; In 2's and In 3's with Sub (an octave-down square made
    // from the input before it, the tràigh Signature Edition's dividers). Noise (white, a separate one on each side) and
    // Note saw (a band-limited saw at the last note's pitch) from 0.2.0.
    enum In1Source { In1Track = 0, In1Side, In1Noise, In1NoteSaw, kNumIn1Sources };
    enum InSubSource { InSub = 0, InSide, InNoise, InNoteSaw, kNumInSubSources };

    // What drives the linear FM input (LFO 1, LFO 2, Envelope: from 0.2.0).
    enum FmSource { FmOff = 0, FmNoteSine, FmSide, FmLfo1, FmLfo2, FmEnv, kNumFmSources };

    enum VcaRoute { RoutePre = 0, RoutePost = 1 };
    // What strikes the impulse envelope (the Strike button always does; LFO 1 and LFO 2, from 0.2.0: once per cycle, where
    // its square would rise).
    enum StrikeBy { StrikeNotes = 0, StrikeGate, StrikeNotesOrGate, StrikeLfo1, StrikeLfo2, kNumStrikeBy };
    enum FollowFrom { FollowPre = 0, FollowPost = 1 };
    // What the Gate/Follow toggle sends into the CV input when the CV menu is on Normal (the hardware's normalling).
    enum ToCv { ToCvOff = 0, ToCvFollow, ToCvGate, kNumToCv };
    // The CV input's source (LFO 1, LFO 2, Envelope, Note sine: from 0.2.0).
    enum CvSource { CvNormal = 0, CvSide, CvLfo1, CvLfo2, CvEnv, CvNoteSine, kNumCvSources };
    // The 1V/Oct modulation input's source (from 0.2.0).
    enum OctSource { OctOff = 0, OctLfo1, OctLfo2, OctEnv, OctFollow, OctNoteSine, OctSide, kNumOctSources };
    enum LfoShape { ShapeSine = 0, ShapeTriangle, ShapeSawUp, ShapeSawDown, ShapeSquare, ShapeRandomSteps, ShapeRandomSmooth, kNumShapes };

    // ------------------------------------------------------------------------------------------------ curves

    // An input level (0..1), as the tràigh Signature Edition's faders: an audio taper below the centre (silent at the
    // bottom, -12 dB at the quarter point, 0 dB at the centre), then up to +18 dB of drive into a soft clip at the top.
    inline float mixGain (float v)
    {
        v = std::clamp (v, 0.0f, 1.0f);
        if (v <= 0.5f) { const float x = v / 0.5f; return x * x; }
        return std::pow (10.0f, 18.0f * (v - 0.5f) / 0.5f / 20.0f);
    }

    // Cutoff (0..1): 20 Hz .. 20 kHz, exponential. The cutoff is where the resonance peaks and where the filter sings
    // when it self-oscillates (so it plays in tune); with no resonance the sound is 3 dB down at 0.435 of it.
    inline constexpr float kCutMinHz = 20.0f, kCutMaxHz = 20000.0f;
    inline float cutoffHz (float v) { return kCutMinHz * std::pow (1000.0f, std::clamp (v, 0.0f, 1.0f)); }
    inline float cutoffKnobFor (float hz) { return std::log (std::clamp (hz, kCutMinHz, kCutMaxHz) / kCutMinHz) / std::log (1000.0f); }

    // Resonance (0..1) as the ladder's feedback k. k = 4 is where a four-pole ladder starts to self-oscillate: that is
    // at 90% of the knob (about 3:50 on the dial). Above it k rises to 4.6 at full, so the sine starts quickly and stays
    // steady (its size is held by the saturation in the loop).
    inline constexpr float kOscAt = 0.9f, kKOsc = 4.0f, kKMax = 4.6f;
    inline float resonanceK (float v)
    {
        v = std::clamp (v, 0.0f, 1.0f);
        if (v <= kOscAt) return kKOsc * std::pow (v / kOscAt, 0.6f);
        return kKOsc + (kKMax - kKOsc) * (v - kOscAt) / (1.0f - kOscAt);
    }
    // The resonant peak's height above the passband (dB), for a quiet signal: what the panel and Logic show.
    inline float peakDb (float k)
    {
        if (k <= 0.001f) return 0.0f;
        if (k >= 3.999f) return 99.0f;                   // self-oscillating
        float best = 0.0f;
        for (int i = 0; i <= 400; ++i)                   // |1 / ((jw + 1)^4 + k)|, relative to its value at DC
        {
            const float w = 0.3f + 0.9f * (float) i / 400.0f;
            const float re0 = 1.0f, im0 = w;            // (1 + jw)
            const float re2 = re0 * re0 - im0 * im0, im2 = 2.0f * re0 * im0;
            const float re4 = re2 * re2 - im2 * im2 + k, im4 = 2.0f * re2 * im2;
            best = std::max (best, (1.0f + k) / std::sqrt (re4 * re4 + im4 * im4));
        }
        return 20.0f * std::log10 (best);
    }
    // àradh mode's auto-gain compensation: the input is raised by half the passband's loss (in dB).
    inline float gainComp (float k) { return std::sqrt (1.0f + std::max (0.0f, k)); }

    // Fine: -600 .. +600 cents.  Keys (key tracking): 0 .. 1 (1 = one semitone per note, from middle C).

    // FM amount (0..1): at full, the cutoff moves by up to its own value (linear FM, no through-zero).

    // Output Level (0..1): silent at 0, 0 dB at 0.75, +12 dB at full.
    inline constexpr float kLevelUnity = 0.75f;
    inline float levelGain (float v)
    {
        v = std::clamp (v, 0.0f, 1.0f);
        if (v <= kLevelUnity) { const float r = v / kLevelUnity; return r * r * r; }
        return std::pow (10.0f, 12.0f * (v - kLevelUnity) / (1.0f - kLevelUnity) / 20.0f);
    }
    inline float levelDb (float v) { const float g = levelGain (v); return g <= 1.0e-6f ? -120.0f : 20.0f * std::log10 (g); }

    // VCA Bias (0..1, and beyond with CV): closed at 0, unity at the centre (square law), up to +12 dB at full; CV can push
    // it further, to +18 dB.
    inline float vcaGain (float c)
    {
        c = std::clamp (c, 0.0f, 1.25f);
        if (c <= 0.5f) { const float x = c / 0.5f; return x * x; }
        return std::pow (10.0f, 12.0f * (c - 0.5f) / 0.5f / 20.0f);
    }
    inline float vcaDb (float c) { const float g = vcaGain (c); return g <= 1.0e-6f ? -120.0f : 20.0f * std::log10 (g); }

    // Strike Decay (0..1): 10 ms .. 5 s, the time the impulse envelope takes to fall 60 dB (0.22 s at the centre).
    inline float decaySeconds (float v) { return 0.010f * std::pow (500.0f, std::clamp (v, 0.0f, 1.0f)); }
    // Sweep: 0 .. 5 octaves (how far a strike lifts the cutoff at its peak; our addition: the module's depth is fixed).
    inline constexpr float kSweepMaxOct = 5.0f;

    // Follower Attack (0..1): 0.1 .. 100 ms.  Release (0..1): 5 ms .. 2 s.  Threshold: -60 .. 0 dB.
    inline float followAttackMs (float v) { return 0.1f * std::pow (1000.0f, std::clamp (v, 0.0f, 1.0f)); }
    inline float followReleaseMs (float v) { return 5.0f * std::pow (400.0f, std::clamp (v, 0.0f, 1.0f)); }

    // The CV input in volts, as on the module: the follower 0 .. 8 V (8 V at full scale), the gate 5 V, the side chain
    // +-5 V at full scale. At full Amount: the VCA reaches unity at 3.6 V (from Bias 0), the cutoff moves 0.5 octave per
    // volt, Resonance and Decay move their knob's whole travel at 5 V.
    inline constexpr float kFollowVolts = 8.0f, kGateVolts = 5.0f, kAudioVolts = 5.0f;
    inline constexpr float kCvVcaVolts = 7.2f, kCvOctPerVolt = 0.5f, kCvKnobVolts = 5.0f;

    // Modulation (fixed in 0.1.0, so the controls' read-outs never change; working from 0.2.0).
    // LFO rate 0.01 .. 20 Hz. The LFOs are -1 .. +1, band-limited (two one-pole smoothers at about 160 Hz).
    inline float lfoHz (float v) { return 0.01f * std::pow (2000.0f, std::clamp (v, 0.0f, 1.0f)); }
    // The Envelope (ADSR, 0 .. 1, held while a note is held): Attack 0.5 ms .. 2 s (straight up to the top); Decay and
    // Release 5 ms .. 10 s (the time to go 99% of the way, to Sustain or to nothing).
    inline float envAttackMs (float v) { return 0.5f * std::pow (4000.0f, std::clamp (v, 0.0f, 1.0f)); }
    inline float envTimeMs (float v) { return 5.0f * std::pow (2000.0f, std::clamp (v, 0.0f, 1.0f)); }
    // The 1V/Oct modulation input: Depth -1 .. +1 moves the cutoff up to +-4 octaves for a full-size source (an LFO at its
    // peak, the Envelope at the top, the follower at 8 V, the note sine or the side chain at full scale).
    inline constexpr float kOctModMax = 4.0f;
    // The new sources in the CV menu, in volts: the LFOs and the note sine +-5 V, the Envelope 0 .. 8 V.
    inline constexpr float kLfoVolts = 5.0f, kEnvVolts = 8.0f, kNoteSineVolts = 5.0f;
    // Noise and Note saw as mixer sources: 0.5 at their peaks (as loud as each other: -10.8 dB RMS before the level).
    inline constexpr float kSourcePeak = 0.5f;

    // LFO Sync on: the Rate knob picks one of these lengths of one cycle (in beats; a bar is 4 beats), slowest first.
    inline constexpr int kNumDivisions = 16;
    inline constexpr double kDivisionBeats[kNumDivisions] = { 32.0, 16.0, 8.0, 4.0, 2.0, 1.5, 4.0 / 3.0, 1.0, 0.75, 2.0 / 3.0,
                                                              0.5, 0.375, 1.0 / 3.0, 0.25, 1.0 / 6.0, 0.125 };
    inline constexpr const char* kDivisionNames[kNumDivisions] = { "8 bars", "4 bars", "2 bars", "1 bar", "1/2", "1/4 dot",
                                                                   "1/2 trip", "1/4", "1/8 dot", "1/4 trip", "1/8", "1/16 dot",
                                                                   "1/8 trip", "1/16", "1/16 trip", "1/32" };
    inline int divisionIndex (float v) { return std::clamp ((int) (std::clamp (v, 0.0f, 1.0f) * (float) kNumDivisions), 0, kNumDivisions - 1); }

    // "1.20 kHz" / "640 Hz" / "45.3 Hz"
    inline void formatHz (float hz, char* buf, int size)
    {
        if (hz >= 1000.0f) std::snprintf (buf, (size_t) size, "%.2f kHz", hz / 1000.0f);
        else if (hz >= 100.0f) std::snprintf (buf, (size_t) size, "%.0f Hz", hz);
        else std::snprintf (buf, (size_t) size, "%.1f Hz", hz);
    }

    // ------------------------------------------------------------------------------------------------ settings

    struct Params
    {
        int mode = ModeTraigh;
        // mixer
        int in1Source = In1Track;
        float in1Level = 0.62f;               // a little drive above unity (+4.3 dB)
        int in2Source = InSub;
        float in2Level = 0.0f;
        int in3Source = InSub;
        float in3Level = 0.0f;
        // filter
        float cutoff = 0.5927165f;            // 1.20 kHz
        float fine = 0.0f;                    // cents
        float resonance = 0.5f;               // 12:00
        float keys = 1.0f;
        int snap = 0, scale = 0, key = 0;     // Pitch Snap (Off / Semitones / Steps), Scale (Off + 28), Key (C .. B)
        // FM
        int fmSource = FmOff;
        float fmAmount = 0.2f;
        // output
        float level = 0.8833f;                // +6.4 dB: the first-load sound about as loud as the dry track
        float mix = 1.0f;
        bool limit = true;
        int quality = 1;                      // 0 = 2x, 1 = 4x, 2 = 8x oversampling (halved at 88.2 kHz and up)
        // àradh: VCA
        int vcaRoute = RoutePost;
        float bias = 0.5f;                    // unity
        // àradh: Strike
        int strikeBy = StrikeNotes;
        float decay = 0.5f;                   // 0.22 s
        float sweep = 0.6f;                   // +3 octaves
        bool velocity = true;
        bool strike = false;                  // the Strike button (a rising edge strikes)
        // àradh: Follower and Gate
        int followFrom = FollowPost;
        float followAttack = 0.5663f;         // 5 ms
        float followRelease = 0.5f;           // 100 ms
        float threshold = -24.0f;             // dB
        int toCv = ToCvFollow;
        // àradh: CV
        int cvSource = CvNormal;
        float cvAmount = 0.0f;                // -1 .. +1
        bool cvVca = false, cvCutoff = false, cvRes = false, cvDecay = false;
        // modulation (stored since 0.1.0, working from 0.2.0)
        float lfoRate[2] = { 0.4f, 0.55f };
        int lfoShape[2] = { ShapeSine, ShapeSine };
        bool lfoSync[2] = { false, false };
        float envAttack = 0.2f, envDecay = 0.45f, envSustain = 0.6f, envRelease = 0.5f;
        int octSource = OctOff;
        float octDepth = 0.0f;                // -1 .. +1 (x 4 octaves)
    };
} // namespace hl
