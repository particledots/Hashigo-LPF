// Hashigo LPF engine: a four-pole transistor-ladder-style low-pass filter with a three-input mixer, inspired by the
// Instruō tràigh and àradh (not a copy, not affiliated). Plain C++17, no plugin code.
//
// The plugin wrapper hands it the settings (Params), the MIDI notes and the audio; the engine hands stereo audio back.
// Everything with a nonlinear part runs at 2x, 4x (the default) or 8x the project's sample rate (the Quality menu;
// halved at 88.2 / 96 kHz and quartered at 176.4 / 192 kHz, never below 1x) and is brought back down with a steep filter.
//
// Signal flow, per side (left and right each have their own ladder):
//   inputs  In 1: the track (or Logic's side chain, while the track has been silent for 2 s and the side chain plays:
//           how Logic feeds a MIDI-controlled effect), or the side chain. In 2: Sub (a square one octave below In 1's
//           signal, from a divider, as on the tràigh Signature Edition) or the side chain. In 3: Sub (one octave below
//           In 2's signal) or the side chain. Any of the three: Noise (white, a separate one per side) or Note saw (a
//           band-limited saw at the last note's pitch), both 0.5 at their peaks.
//   mixer   each input's level (audio taper below the centre, unity at the centre, up to +18 dB above it) and, above the
//           centre, a soft clip (band-limited, at the oversampled rate). In àradh mode only In 1 is heard.
//   VCA     àradh mode only: before (Pre) or after (Post) the ladder. Its gain is Bias (+ the CV, if assigned) plus the
//           Strike envelope (unity at its peak).
//   ladder  four one-pole stages in a loop with negative feedback k (Resonance), "zero-delay feedback": each sample is
//           solved exactly, so the loop has no extra delay and stays in tune. The feedback and the input pass through a
//           saturator (tanh) at the ladder's input: warm overdrive, and it holds a self-oscillating sine at a steady
//           size without changing its pitch. k = 4 is where it starts to sing (90% of the knob). In àradh mode the
//           input is raised by half the passband's loss (auto-gain compensation).
//   then    Level -> Mix with the dry In 1 signal -> Limit (soft knee, from PEDWAR) -> down to the project rate.
//
// Cutoff: the knob (20 Hz .. 20 kHz) + Fine + key tracking (Keys x the last MIDI note from middle C) with Pitch Snap /
// Scale / Key on the knobs' part, + the Strike envelope x Sweep, + the CV, + the 1V/Oct modulation input (Depth x
// 4 octaves x its source); then linear FM (the cutoff moves in proportion to itself) at the oversampled rate.
//
// Modulation (0.2.0, at the project rate): LFO 1 and LFO 2 (0.01 .. 20 Hz or synced to Logic's tempo and bar; seven
// shapes, band-limited), the Envelope (an ADSR held while a note is held), the follower, the note sine and the side
// chain. They reach the sound only through the FM, Strike by, CV and 1V/Oct menus; with all of those on their 0.1.0
// entries (and no Noise or Note saw in the mixer) the sound is exactly 0.1.0's, sample for sample (the engine test
// compares it with a frozen copy). Changing a menu to or from a new source cross-fades (20 ms).
//
// àradh extras (at the project rate): the Strike envelope (1 ms rise, falls 60 dB in the Decay time; struck by notes,
// the gate, or the Strike button), the envelope follower (Pre: the mixer's output, Post: the ladder's output; 0 .. 8 V),
// the comparator gate (5 V while the follower is above Threshold), and the CV input (Normal = what the Gate/Follow toggle
// sends, or the side chain as +-5 V) with its Amount and four targets: VCA, Cutoff, Resonance, Decay.

#pragma once
#include "Nonlinear.h"
#include "Params.h"
#include "Pitch.h"
#include "Resampling.h"

#include <algorithm>
#include <atomic>
#include <cmath>

namespace hl
{
    class Engine
    {
    public:
        static constexpr int kMaxFactor = 8;
        static constexpr int kNumQualities = 3;
        static int factorFor (int quality, double sampleRate)
        {
            const int base = quality <= 0 ? 2 : (quality >= 2 ? 8 : 4);
            const int div = sampleRate >= 176000.0 ? 4 : (sampleRate >= 88000.0 ? 2 : 1);
            return base / div < 1 ? 1 : base / div;
        }
        static constexpr double kQualityFade = 0.004;   // seconds: fade out, and back in, when Quality changes
        static constexpr double kSidechainHold = 2.0;   // seconds of track silence before the side chain takes over
        static constexpr double kSat = 2.9;             // the ladder's saturation level (its tanh: T tanh (x / T))
        static constexpr double kMixClip = 2.0;         // the mixer's soft clip: linear up to 1, flat at 2.5
        static constexpr double kSeed = 1.0e-3;         // the tiny noise that lets the ladder start singing by itself
        static constexpr float kMinHz = 5.0f;

        Engine();

        void prepare (double sampleRate, int maxBlockSize);
        void reset();

        // Audio thread only (the wrapper calls these from its processBlock, in time order).
        void setParams (const Params& p) { params = p; }
        void noteOn (int note, float velocity);
        void noteOff (int note);
        void allNotesOff();
        // Logic's tempo and song position, once per block before process(). ppq < 0: unknown. Synced LFOs follow the bar
        // while Logic plays, and run on at the tempo while it is stopped.
        void setTransport (double bpm, bool playing, double ppq);

        // inL / inR: the track (inR may be nullptr: mono). sideL / sideR: Logic's side chain (either may be nullptr).
        // outL / outR: numSamples each. Never writes to the inputs.
        void process (const float* inL, const float* inR, const float* sideL, const float* sideR, float* outL, float* outR,
                      int numSamples);

        int latencySamples() const { return latencyAll; }
        int oversamplingFactor() const { return fac; }

        // The cutoff the knobs, Fine, key tracking and Pitch Snap ask for (before Strike, CV and FM), for 'note'.
        static float targetHz (float cutoffKnob, float fineCents, float keys, int note, int snap, int scale, int key);

        // For the panel (any thread).
        float cutoffNow() const        { return shownHz.load (std::memory_order_relaxed); }    // Hz, with Strike and CV
        float kNow() const             { return shownK.load (std::memory_order_relaxed); }     // the feedback now
        float strikeNow() const        { return shownStrike.load (std::memory_order_relaxed); } // 0 .. 1
        int strikeCount() const        { return strikes.load (std::memory_order_relaxed); }
        float vcaNow() const           { return shownVca.load (std::memory_order_relaxed); }   // the VCA's gain now
        float followVolts() const      { return shownFollow.load (std::memory_order_relaxed); } // 0 .. 8
        float followDb() const         { return shownFollowDb.load (std::memory_order_relaxed); }
        bool gateOn() const            { return shownGate.load (std::memory_order_relaxed); }
        float cvVolts() const          { return shownCv.load (std::memory_order_relaxed); }    // after Amount
        float inPeak (int input) const { return inMeter[std::clamp (input, 0, 2)].load (std::memory_order_relaxed); }
        float outPeak (int sd) const   { return outMeter[std::clamp (sd, 0, 1)].load (std::memory_order_relaxed); }
        bool sidechainFeeding() const  { return scFeeding.load (std::memory_order_relaxed); }
        float lfoNow (int k) const     { return shownLfo[std::clamp (k, 0, 1)].load (std::memory_order_relaxed); }    // -1 .. 1
        float envNow() const           { return shownEnv.load (std::memory_order_relaxed); }   // 0 .. 1
        float octNow() const           { return shownOct.load (std::memory_order_relaxed); }   // octaves (the 1V/Oct input)

    private:
        struct Ramp      // linear move towards a target, used for every switch so none of them clicks
        {
            float v = 0.0f;
            void to (float target, float step) { v = v < target ? std::min (target, v + step) : std::max (target, v - step); }
        };

        // The divider: a square one octave below its input (it flips on every second rising zero crossing of the input's
        // own cycle, so it changes sign once per input cycle), as loud as the input, band-limited (polyBLEP; one sample late).
        struct Sub
        {
            bool high = false, below = true;
            float prev = 0.0f, env = 0.0f, amp = 0.0f, held = 0.0f, carry = 0.0f;
            float next (float x, float att, float rel);
        };

        struct Ladder
        {
            double s[4] = {};
            double u = 0.0;
            double hpX = 0.0, hpY = 0.0;          // the output's DC blocker
        };

        // A menu's source, cross-faded (20 ms) when it changes to or from a new (0.2.0) source; 0.1.0's own entries
        // switch as they did in 0.1.0.
        struct Slot
        {
            int cur = 0, prev = 0;
            float w = 1.0f;                       // 0 .. 1: from prev to cur
            void want (int s, bool fade, float step)
            {
                if (s != cur) { if (fade) { prev = cur; w = 0.0f; } else w = 1.0f; cur = s; }
                else if (w < 1.0f) w = std::min (1.0f, w + step);
            }
            bool uses (int s) const { return cur == s || (w < 1.0f && prev == s); }
        };
        struct Lfo
        {
            double phase = 0.0;
            float r0 = 0.0f, r1 = 0.0f;           // the random shapes' last and next values
            unsigned seed = 1u;
            float s1 = 0.0f, s2 = 0.0f;           // the band-limiting smoother
            float raw (int shape) const;
            float random();
        };

        void setQuality (int q);
        void schedule (float strike, int gate);   // a note's strike and the Envelope's gate (+1 on, -1 off), due when
                                                  // its sound reaches the ladder
        void resetModulation();
        void updatePitch();
        double tickLadder (Ladder& L, double x, double G, double k) const;

        Params params;
        double sr = 48000.0, osRate = 192000.0;
        int fac = 4;
        double maxHz = 22000.0;

        // smoothed controls (project rate)
        float logF = 10.0f, tLogF = 10.0f;        // log2 Hz (knobs, Fine, keys)
        float resKnob = 0.5f, biasKnob = 0.5f, decayKnob = 0.5f, sweepOct = 3.0f;
        float gIn[3] = {}, level = 1.0f, mix = 1.0f, fmAmt = 0.0f, cvAmt = 0.0f;
        float smoothPitch = 0.1f, smoothKnob = 0.05f, rampStep = 0.01f, slowStep = 0.001f;
        Ramp side, aradh, pre, limitOn, fmOn, drive[3];
        Ramp cvOn[4];

        Sub sub[2];                               // In 2's divider (from In 1), In 3's (from In 2)
        float subAtt = 0.1f, subRel = 0.01f;
        Ladder ladder[2];
        nl::Adaa1<nl::Knee> clip[3][2];
        nl::Adaa1<nl::Knee> lim[2];
        double prevG = 0.0, prevLogHz = 10.0, prevVcaPre = 1.0, prevVcaPost = 1.0, prevCg = 1.0;
        double hpR = 0.9999;
        unsigned seedState = 0x2545F491u;

        // Strike
        struct Event { long long due; float strike; int gate; };
        static constexpr int kMaxEvents = 256;
        Event events[kMaxEvents] {};
        int evHead = 0, evCount = 0;
        long long clock = 0;
        int trigDelay = 0;
        float strikeEnv = 0.0f, strikePeak = 0.0f, pendingStrike = 0.0f, attackStep = 0.01f;
        int strikeStage = 0;                      // 0 idle, 1 rising, 2 falling
        bool lastStrikeParam = false, lastGate = false;

        // follower, gate, CV
        float follow = 0.0f, followPreAbs = 0.0f, followPostAbs = 0.0f;
        bool gate = false;
        float gateSlew = 0.0f, gateStep = 0.01f, cvNow = 0.0f;

        // Quality
        static constexpr int kNumSignals = 4;     // In 1, In 2, In 3, the dry In 1
        Upsampler up[kNumQualities][kNumSignals][2];
        Decimator dec[kNumQualities][2];
        int qActive = 1, qPhase = 0, qWait = 0;
        float qGain = 1.0f, qStep = 0.01f;
        int latencyAll = 0;
        int extraDelay[kNumQualities] = {};
        static constexpr int kDelayLen = 64;
        float delL[kDelayLen] = {}, delR[kDelayLen] = {};
        int delPos = 0;
        int scHold = 0, trackHold = 0, holdSamples = 96000;

        // notes
        int noteStack[128] = {};
        int stackSize = 0;
        int noteNow = 60;
        double nsPhase = 0.0;                     // the note sine (FM source), per oversampled sample

        // modulation (0.2.0)
        Lfo lfo[2];
        float lfoOut[2] = {};
        double lfoInc[2] = {};
        float lfoSmooth = 0.1f;
        double bpm = 120.0, ppqNow = -1.0;
        bool hostPlaying = false, transportNew = false;
        float envVal = 0.0f, envAttackStep = 0.01f, envDecayMul = 0.999f, envReleaseMul = 0.999f, envSus = 0.6f;
        int envStage = 0;                         // 0 idle, 1 attack, 2 decay / sustain, 3 release
        Slot fmSlot, cvSlot, octSlot;
        float octDep = 0.0f;
        unsigned noiseState[2] = { 0x1234567u, 0x89ABCDEu };
        double sawPhase = 0.0;

        std::atomic<float> shownHz, shownK, shownStrike, shownVca, shownFollow, shownFollowDb, shownCv, inMeter[3], outMeter[2];
        std::atomic<float> shownLfo[2], shownEnv, shownOct;
        std::atomic<bool> shownGate { false }, scFeeding { false };
        std::atomic<int> strikes { 0 };
    };
} // namespace hl
