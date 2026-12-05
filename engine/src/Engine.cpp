#include "hashigo/Engine.h"

#include <cstring>

namespace hl
{
namespace
{
    constexpr double kPi = 3.14159265358979323846;

    inline float onePoleCoef (double seconds, double rate) { return (float) (1.0 - std::exp (-1.0 / (seconds * rate))); }

    // tanh as a [7/6] Pade approximation, exact enough here (error under 2e-7 up to |x| = 3, then held at +-1).
    inline double fastTanh (double x)
    {
        if (x > 4.9) return 1.0;
        if (x < -4.9) return -1.0;
        const double x2 = x * x;
        const double a = x * (135135.0 + x2 * (17325.0 + x2 * (378.0 + x2)));
        const double b = 135135.0 + x2 * (62370.0 + x2 * (3150.0 + 28.0 * x2));
        const double r = a / b;
        return r > 1.0 ? 1.0 : (r < -1.0 ? -1.0 : r);
    }
}

Engine::Engine()
{
    shownHz.store (1200.0f);
    shownK.store (0.0f);
    shownStrike.store (0.0f);
    shownVca.store (1.0f);
    shownFollow.store (0.0f);
    shownFollowDb.store (-120.0f);
    shownCv.store (0.0f);
    for (auto& m : inMeter) m.store (0.0f);
    for (auto& m : outMeter) m.store (0.0f);
    for (auto& m : shownLfo) m.store (0.0f);
    shownEnv.store (0.0f);
    shownOct.store (0.0f);
    for (auto& l : lim) l.fn = { 0.6, 0.4 };                   // the PEDWAR master limiter: linear to 0.6, flat at 1.0
    for (auto& row : clip) for (auto& c : row) c.fn = { 0.5, 0.75 };   // x kMixClip: linear to 1.0, flat at 2.5
}

float Engine::targetHz (float cutoffKnob, float fineCents, float keys, int note, int snap, int scale, int key)
{
    keys = std::clamp (keys, 0.0f, 1.0f);
    const float kt = keys * (float) (note - 60);
    const float hz = cutoffHz (cutoffKnob);
    if (! pitch::active (snap, scale))
        return hz * std::exp2 ((fineCents / 100.0f + kt) / 12.0f);
    const int base = keys >= 0.5f ? note : pitch::kBaseNote;
    const float off = pitch::quantize (pitch::offsetOf (hz, fineCents), snap, scale, key, base);
    return pitch::hzOf (off + kt);
}

void Engine::prepare (double sampleRate, int)
{
    sr = sampleRate > 0.0 ? sampleRate : 48000.0;
    // Every Quality's filters are made now (never on the audio thread), and the latency is made the same for all three.
    latencyAll = 0;
    int own[kNumQualities] = {};
    for (int q = 0; q < kNumQualities; ++q)
    {
        const int f = factorFor (q, sr);
        for (auto& sig : up[q]) for (auto& u : sig) u.prepare (sr, f);
        for (auto& d : dec[q]) d.prepare (sr, f);
        own[q] = (int) std::lround (up[q][0][0].latency() + dec[q][0].latency() - (double) (f - 1) / f);
        latencyAll = std::max (latencyAll, own[q]);
    }
    for (int q = 0; q < kNumQualities; ++q) extraDelay[q] = std::min (kDelayLen - 1, latencyAll - own[q]);
    qStep = (float) (1.0 / (kQualityFade * sr));

    smoothPitch = onePoleCoef (0.003, sr);
    smoothKnob  = onePoleCoef (0.010, sr);
    rampStep    = (float) (1.0 / (0.020 * sr));     // switches cross-fade over 20 ms
    slowStep    = (float) (1.0 / (0.020 * sr));
    attackStep  = (float) (1.0 / (0.001 * sr));     // the Strike envelope rises in 1 ms
    gateStep    = (float) (1.0 / (0.001 * sr));     // the gate's edges take 1 ms
    subAtt      = onePoleCoef (0.001, sr);
    subRel      = onePoleCoef (0.030, sr);
    holdSamples = (int) (kSidechainHold * sr);
    lfoSmooth   = onePoleCoef (0.001, sr);          // two of these: the LFOs' band limit (about 160 Hz)
    reset();
}

void Engine::reset()
{
    for (auto& set : up) for (auto& sig : set) for (auto& u : sig) u.reset();
    for (auto& set : dec) for (auto& d : set) d.reset();
    setQuality (std::clamp (params.quality, 0, kNumQualities - 1));
    qPhase = 0; qGain = 1.0f; qWait = 0;
    std::fill (std::begin (delL), std::end (delL), 0.0f);
    std::fill (std::begin (delR), std::end (delR), 0.0f);
    delPos = 0;

    const Params& P = params;
    updatePitch();
    logF = tLogF;
    resKnob = std::clamp (P.resonance, 0.0f, 1.0f);
    biasKnob = std::clamp (P.bias, 0.0f, 1.0f);
    decayKnob = std::clamp (P.decay, 0.0f, 1.0f);
    sweepOct = std::clamp (P.sweep, 0.0f, 1.0f) * kSweepMaxOct;
    aradh.v = P.mode == ModeAradh ? 1.0f : 0.0f;
    pre.v = P.vcaRoute == RoutePre ? 1.0f : 0.0f;
    limitOn.v = P.limit ? 1.0f : 0.0f;
    fmOn.v = P.fmSource != FmOff ? 1.0f : 0.0f;
    const float lv[3] = { P.in1Level, P.in2Level, P.in3Level };
    for (int i = 0; i < 3; ++i)
    {
        gIn[i] = mixGain (lv[i]) * (i > 0 ? 1.0f - aradh.v : 1.0f);
        drive[i].v = lv[i] > 0.5f ? 1.0f : 0.0f;
    }
    level = levelGain (P.level);
    mix = std::clamp (P.mix, 0.0f, 1.0f);
    fmAmt = std::clamp (P.fmAmount, 0.0f, 1.0f);
    cvAmt = std::clamp (P.cvAmount, -1.0f, 1.0f);
    const bool cvT[4] = { P.cvVca, P.cvCutoff, P.cvRes, P.cvDecay };
    for (int t = 0; t < 4; ++t) cvOn[t].v = cvT[t] ? 1.0f : 0.0f;
    side.v = 0.0f;
    for (auto& s : sub) s = Sub();
    for (auto& L : ladder) L = Ladder();
    for (auto& row : clip) for (auto& c : row) c.unprime();
    for (auto& l : lim) l.unprime();
    prevLogHz = logF;
    prevG = -1.0;
    const float k0 = resonanceK (resKnob);
    prevCg = 1.0 + aradh.v * (gainComp (k0) - 1.0);
    const float g0 = vcaGain (biasKnob);
    prevVcaPre = 1.0 + aradh.v * pre.v * (g0 - 1.0);
    prevVcaPost = 1.0 + aradh.v * (1.0f - pre.v) * (g0 - 1.0);
    evHead = evCount = 0;
    clock = 0;
    strikeEnv = strikePeak = pendingStrike = 0.0f;
    strikeStage = 0;
    lastStrikeParam = P.strike;
    lastGate = gate = false;
    follow = followPreAbs = followPostAbs = 0.0f;
    gateSlew = cvNow = 0.0f;
    nsPhase = 0.0;
    scHold = trackHold = 0;
    scFeeding.store (false);
    shownHz.store (std::exp2 (logF));
    shownK.store (k0);
    shownStrike.store (0.0f);
    shownVca.store (g0);
    resetModulation();
}

void Engine::setQuality (int q)
{
    qActive = q;
    fac = factorFor (q, sr);
    osRate = sr * fac;
    maxHz = std::min (24000.0, 0.42 * osRate);
    hpR = std::exp (-2.0 * kPi * 4.0 / osRate);          // the output's DC blocker: 4 Hz
    trigDelay = std::clamp ((int) std::lround (up[q][0][0].latency()), 0, 250);
    for (auto& d : dec[q]) d.reset();
    prevG = -1.0;                                        // worked out again for the new rate
}

void Engine::updatePitch()
{
    const float hz = targetHz (params.cutoff, params.fine, params.keys, noteNow, params.snap, params.scale, params.key);
    tLogF = std::log2 (std::max (1.0f, hz));
}

// ------------------------------------------------------------------------------------------------ notes

void Engine::noteOn (int note, float velocity)
{
    note = std::clamp (note, 0, 127);
    for (int i = 0; i < stackSize; ++i)
        if (noteStack[i] == note)
        {
            std::memmove (noteStack + i, noteStack + i + 1, sizeof (int) * (size_t) (stackSize - i - 1));
            --stackSize;
            break;
        }
    if (stackSize < 128) noteStack[stackSize++] = note;
    noteNow = note;                                               // last note wins
    updatePitch();
    const Params& P = params;
    float strike = 0.0f;
    if (P.mode == ModeAradh && (P.strikeBy == StrikeNotes || P.strikeBy == StrikeNotesOrGate))
        strike = P.velocity ? std::max (0.02f, std::clamp (velocity, 0.0f, 1.0f)) : 1.0f;
    schedule (strike, 1);                                         // and the Envelope starts (again)
}

void Engine::schedule (float strike, int gate)
{
    if (evCount == kMaxEvents) { evHead = (evHead + 1) % kMaxEvents; --evCount; }     // (never in practice)
    events[(evHead + evCount) % kMaxEvents] = { clock + trigDelay, strike, gate };
    ++evCount;
}

void Engine::noteOff (int note)
{
    for (int i = 0; i < stackSize; ++i)
        if (noteStack[i] == note)
        {
            std::memmove (noteStack + i, noteStack + i + 1, sizeof (int) * (size_t) (stackSize - i - 1));
            --stackSize;
            if (stackSize == 0) schedule (0.0f, -1);              // the last note let go: the Envelope's release
            break;
        }
    // Releasing the sounding note goes back to a note still held; with none held, the pitch stays where it was.
    if (note == noteNow && stackSize > 0) { noteNow = noteStack[stackSize - 1]; updatePitch(); }
}

void Engine::allNotesOff()
{
    if (stackSize > 0) schedule (0.0f, -1);
    stackSize = 0;
}

// ------------------------------------------------------------------------------------------------ modulation (0.2.0)

void Engine::setTransport (double tempo, bool playing, double ppq)
{
    bpm = (tempo > 1.0 && tempo < 2000.0) ? tempo : 120.0;
    hostPlaying = playing;
    ppqNow = ppq;
    transportNew = true;
}

float Engine::Lfo::random()
{
    seed ^= seed << 13; seed ^= seed >> 17; seed ^= seed << 5;
    return (float) ((double) seed / 4294967295.0 * 2.0 - 1.0);
}

// The shapes before band-limiting (from MODUQUAD). Each cycle starts where the square rises.
float Engine::Lfo::raw (int shape) const
{
    const float p = (float) phase;
    switch (shape)
    {
        case ShapeTriangle:     return p < 0.25f ? 4.0f * p : (p < 0.75f ? 2.0f - 4.0f * p : 4.0f * p - 4.0f);
        case ShapeSawUp:        return 2.0f * p - 1.0f;
        case ShapeSawDown:      return 1.0f - 2.0f * p;
        case ShapeSquare:       return p < 0.5f ? 1.0f : -1.0f;
        case ShapeRandomSteps:  return r1;
        case ShapeRandomSmooth: return r0 + (r1 - r0) * (0.5f - 0.5f * (float) std::cos (kPi * (double) p));
        default:                return (float) std::sin (2.0 * kPi * phase);
    }
}

void Engine::resetModulation()
{
    const Params& P = params;
    for (int k = 0; k < 2; ++k)
    {
        auto& L = lfo[k];
        L.phase = 0.0;
        L.seed = k == 0 ? 0x9E3779B9u : 0x7F4A7C15u;
        L.r0 = L.random();
        L.r1 = L.random();
        L.s1 = L.s2 = lfoOut[k] = L.raw (std::clamp (P.lfoShape[k], 0, kNumShapes - 1));
    }
    envVal = 0.0f;
    envStage = 0;
    fmSlot = Slot(); fmSlot.cur = fmSlot.prev = P.fmSource;
    cvSlot = Slot(); cvSlot.cur = cvSlot.prev = P.cvSource;
    octSlot = Slot(); octSlot.cur = octSlot.prev = P.octSource;
    octDep = std::clamp (P.octDepth, -1.0f, 1.0f);
    noiseState[0] = 0x1234567u; noiseState[1] = 0x89ABCDEu;
    sawPhase = 0.0;
    for (int k = 0; k < 2; ++k) shownLfo[k].store (lfoOut[k]);
    shownEnv.store (0.0f);
    shownOct.store (0.0f);
}

// ------------------------------------------------------------------------------------------------ the divider

float Engine::Sub::next (float x, float att, float rel)
{
    const float a = std::fabs (x);
    env += (a > env ? att : rel) * (a - env);
    if (env < 1.0e-9f) env = 0.0f;
    const float before = high ? amp : -amp;
    amp = 0.8f * env;
    const float h = std::max (1.0e-5f, 0.15f * env);
    float corrPrev = 0.0f, corrCur = 0.0f;
    if (below && x > h && x > prev)
    {
        // a rising crossing of +h between the last sample and this one: the square flips there
        const float t = std::clamp ((h - prev) / (x - prev), 0.0f, 1.0f);
        high = ! high;
        below = false;
        const float jump = (high ? amp : -amp) - before;
        corrPrev = jump * (1.0f - t) * (1.0f - t) * 0.5f;
        corrCur = -jump * t * t * 0.5f;
    }
    else if (! below && x < -h)
        below = true;
    prev = x;
    const float out = held + carry + corrPrev;          // the previous sample, finished
    held = high ? amp : -amp;
    carry = corrCur;
    return out;
}

// ------------------------------------------------------------------------------------------------ the ladder

// One sample of one ladder. Four one-pole stages (trapezoidal, "zero-delay feedback": y = G in + (1 - G) s), with the
// fourth stage's output fed back negatively (k) through the saturator at the input: u = T tanh ((x - k y4) / T). The
// loop is solved for u by Newton's method (it has one solution and the steps never overshoot far: f' >= 1).
double Engine::tickLadder (Ladder& L, double x, double G, double k) const
{
    const double om = 1.0 - G;
    const double G2 = G * G, G3 = G2 * G, G4 = G3 * G;
    const double B = G3 * om * L.s[0] + G2 * om * L.s[1] + G * om * L.s[2] + om * L.s[3];   // y4 = G4 u + B
    const double T = kSat;
    double u = std::clamp ((x - k * B) / (1.0 + k * G4), -T, T);
    for (int it = 0; it < 3; ++it)
    {
        const double th = fastTanh ((x - k * (G4 * u + B)) / T);
        const double f = u - T * th;
        const double fp = 1.0 + k * G4 * (1.0 - th * th);
        u -= f / fp;
    }
    double in = u;
    for (int i = 0; i < 4; ++i)
    {
        const double v = G * (in - L.s[i]);
        const double y = v + L.s[i];
        L.s[i] = y + v;
        in = y;
    }
    L.u = u;
    return in;
}

// ------------------------------------------------------------------------------------------------ audio

void Engine::process (const float* inL, const float* inR, const float* sideL, const float* sideR, float* outL, float* outR,
                      int numSamples)
{
    const Params& P = params;
    updatePitch();
    const int wantQ = std::clamp (P.quality, 0, kNumQualities - 1);
    const bool isAradh = P.mode == ModeAradh;

    // per block: targets
    const float lvTarget[3] = { mixGain (P.in1Level), mixGain (P.in2Level), mixGain (P.in3Level) };
    const bool driveWanted[3] = { P.in1Level > 0.5f, P.in2Level > 0.5f, P.in3Level > 0.5f };
    const float tLevel = levelGain (P.level);
    const float tMix = std::clamp (P.mix, 0.0f, 1.0f);
    const bool fmLive = P.fmSource != FmOff;
    const float tFm = std::clamp (P.fmAmount, 0.0f, 1.0f);
    const float tCv = std::clamp (P.cvAmount, -1.0f, 1.0f);
    const bool cvT[4] = { P.cvVca, P.cvCutoff, P.cvRes, P.cvDecay };
    const float tSweep = std::clamp (P.sweep, 0.0f, 1.0f) * kSweepMaxOct;
    const float fAtt = onePoleCoef (followAttackMs (P.followAttack) * 0.001, sr);
    const float fRel = onePoleCoef (followReleaseMs (P.followRelease) * 0.001, sr);
    const float thr = std::clamp (P.threshold, -60.0f, 0.0f);
    const float noteHz = 261.62556f * std::exp2 ((float) (noteNow - 60) / 12.0f);
    const double nsInc = (double) noteHz / osRate;

    // ---- modulation, once per block: what the time knobs mean now, and the synced LFOs' place in the bar
    {
        envAttackStep = (float) (1.0 / std::max (1.0, envAttackMs (P.envAttack) * 0.001 * sr));
        envDecayMul = (float) std::exp (std::log (0.01) / std::max (1.0, envTimeMs (P.envDecay) * 0.001 * sr));
        envReleaseMul = (float) std::exp (std::log (0.01) / std::max (1.0, envTimeMs (P.envRelease) * 0.001 * sr));
        envSus = std::clamp (P.envSustain, 0.0f, 1.0f);
        for (int k = 0; k < 2; ++k)
            lfoInc[k] = (P.lfoSync[k] ? bpm / 60.0 / kDivisionBeats[divisionIndex (P.lfoRate[k])] : (double) lfoHz (P.lfoRate[k])) / sr;
    }
    bool wrapDue[2] = { false, false };          // a synced LFO moved on to a new cycle at the block's start
    if (transportNew)
    {
        transportNew = false;
        if (hostPlaying && ppqNow >= 0.0)
            for (int k = 0; k < 2; ++k)
                if (P.lfoSync[k])
                {
                    auto& L = lfo[k];
                    const double beats = kDivisionBeats[divisionIndex (P.lfoRate[k])];
                    const double ph = ppqNow / beats - std::floor (ppqNow / beats);
                    if (ph < L.phase - 0.5) { L.phase = ph; wrapDue[k] = true; }         // the bar says a new cycle began
                    else if (ph > L.phase + 0.5) { if (! (L.phase < 0.05 && ph > 0.95)) L.phase = ph; }   // moved back
                    else L.phase = ph;                                                // a small correction
                }
    }
    const float tOctDep = std::clamp (P.octDepth, -1.0f, 1.0f);
    const double sawInc = std::min (0.45, (double) noteHz / sr);
    const bool useNoise = P.in1Source == In1Noise || P.in2Source == InNoise || P.in3Source == InNoise;
    const bool useSaw = P.in1Source == In1NoteSaw || P.in2Source == InNoteSaw || P.in3Source == InNoteSaw;
    auto newFm = [] (int s) { return s == FmLfo1 || s == FmLfo2 || s == FmEnv; };
    auto newCv = [] (int s) { return s == CvLfo1 || s == CvLfo2 || s == CvEnv || s == CvNoteSine; };
    float octLast = 0.0f;

    // the Strike button: a rising edge strikes (in àradh mode)
    if (P.strike && ! lastStrikeParam && isAradh) pendingStrike = std::max (pendingStrike, 1.0f);
    lastStrikeParam = P.strike;

    float peakIn[3] = {}, peakOut[2] = {};
    float sig[kNumSignals][2][kMaxFactor];
    float yL[kMaxFactor], yR[kMaxFactor];
    float sidePrev = 0.0f;
    float lastK = 0.0f;
    double lastHz = 1000.0, lastVca = 1.0;

    for (int i = 0; i < numSamples; ++i)
    {
        // ---- inputs (project rate)
        const float tl = inL != nullptr ? inL[i] : 0.0f;
        const float tr = inR != nullptr ? inR[i] : tl;
        const float sl = sideL != nullptr ? sideL[i] : 0.0f;
        const float sr_ = sideR != nullptr ? sideR[i] : sl;
        if (std::fabs (sl) + std::fabs (sr_) > 1.0e-6f) scHold = holdSamples; else if (scHold > 0) --scHold;
        if (std::fabs (tl) + std::fabs (tr) > 1.0e-6f) trackHold = holdSamples; else if (trackHold > 0) --trackHold;
        side.to ((scHold > 0 && trackHold == 0) ? 1.0f : 0.0f, slowStep);
        const float sideMono = 0.5f * (sl + sr_);
        if (i == 0) sidePrev = sideMono;

        // Noise and Note saw (0.2.0), made only while an input uses them
        float nz[2] = { 0.0f, 0.0f }, saw = 0.0f;
        if (useNoise)
            for (int c = 0; c < 2; ++c)
            {
                unsigned& st = noiseState[c];
                st ^= st << 13; st ^= st >> 17; st ^= st << 5;
                nz[c] = kSourcePeak * (float) ((double) st / 4294967295.0 * 2.0 - 1.0);
            }
        if (useSaw)
        {
            sawPhase += sawInc;
            if (sawPhase >= 1.0) sawPhase -= 1.0;
            const double ph = sawPhase, dt = sawInc;
            double v = 2.0 * ph - 1.0;                              // band-limited at the jump (polyBLEP)
            if (ph < dt) { const double x = ph / dt; v -= x + x - x * x - 1.0; }
            else if (ph > 1.0 - dt) { const double x = (ph - 1.0) / dt; v -= x * x + x + x + 1.0; }
            saw = kSourcePeak * (float) v;
        }

        // the three sources
        float src[3][2] = {};
        switch (P.in1Source)
        {
            case In1Track: src[0][0] = tl + side.v * (sl - tl); src[0][1] = tr + side.v * (sr_ - tr); break;
            case In1Side:  src[0][0] = sl; src[0][1] = sr_; break;
            case In1Noise: src[0][0] = nz[0]; src[0][1] = nz[1]; break;
            case In1NoteSaw: src[0][0] = src[0][1] = saw; break;
            default: break;
        }
        const float sub1 = sub[0].next (0.5f * (src[0][0] + src[0][1]), subAtt, subRel);
        switch (P.in2Source)
        {
            case InSub:  src[1][0] = src[1][1] = sub1; break;
            case InSide: src[1][0] = sl; src[1][1] = sr_; break;
            case InNoise: src[1][0] = nz[0]; src[1][1] = nz[1]; break;
            case InNoteSaw: src[1][0] = src[1][1] = saw; break;
            default: break;
        }
        const float sub2 = sub[1].next (0.5f * (src[1][0] + src[1][1]), subAtt, subRel);
        switch (P.in3Source)
        {
            case InSub:  src[2][0] = src[2][1] = sub2; break;
            case InSide: src[2][0] = sl; src[2][1] = sr_; break;
            case InNoise: src[2][0] = nz[0]; src[2][1] = nz[1]; break;
            case InNoteSaw: src[2][0] = src[2][1] = saw; break;
            default: break;
        }

        // ---- smoothed controls
        aradh.to (isAradh ? 1.0f : 0.0f, rampStep);
        pre.to (P.vcaRoute == RoutePre ? 1.0f : 0.0f, rampStep);
        limitOn.to (P.limit ? 1.0f : 0.0f, rampStep);
        fmOn.to (fmLive ? 1.0f : 0.0f, rampStep);
        for (int t = 0; t < 4; ++t) cvOn[t].to (cvT[t] ? 1.0f : 0.0f, rampStep);
        fmSlot.want (P.fmSource, newFm (P.fmSource) || newFm (fmSlot.cur), rampStep);
        cvSlot.want (P.cvSource, newCv (P.cvSource) || newCv (cvSlot.cur), rampStep);
        octSlot.want (P.octSource, true, rampStep);
        octDep += smoothKnob * (tOctDep - octDep);
        for (int k = 0; k < 3; ++k)
        {
            const float target = lvTarget[k] * (k > 0 ? 1.0f - aradh.v : 1.0f);      // àradh mode: In 1 only
            gIn[k] += smoothKnob * (target - gIn[k]);
            if (gIn[k] < 1.0e-7f && target == 0.0f) gIn[k] = 0.0f;
            drive[k].to (driveWanted[k] ? 1.0f : 0.0f, rampStep);
            peakIn[k] = std::max (peakIn[k], gIn[k] * std::max (std::fabs (src[k][0]), std::fabs (src[k][1])));
        }
        logF += smoothPitch * (tLogF - logF);
        resKnob += smoothKnob * (std::clamp (P.resonance, 0.0f, 1.0f) - resKnob);
        biasKnob += smoothKnob * (std::clamp (P.bias, 0.0f, 1.0f) - biasKnob);
        decayKnob += smoothKnob * (std::clamp (P.decay, 0.0f, 1.0f) - decayKnob);
        sweepOct += smoothKnob * (tSweep - sweepOct);
        level += smoothKnob * (tLevel - level);
        mix += smoothKnob * (tMix - mix);
        fmAmt += smoothKnob * (tFm - fmAmt);
        cvAmt += smoothKnob * (tCv - cvAmt);

        // ---- notes' strikes that are due now
        while (evCount > 0 && events[evHead].due <= clock)
        {
            pendingStrike = std::max (pendingStrike, events[evHead].strike);
            if (events[evHead].gate > 0) envStage = 1;                          // the Envelope starts (from where it is)
            else if (events[evHead].gate < 0 && envStage != 0) envStage = 3;    // and is let go
            evHead = (evHead + 1) % kMaxEvents;
            --evCount;
        }
        ++clock;

        // ---- modulation sources (project rate; 0.2.0). They touch the sound only through the menus.
        bool lfoWrapped[2] = { wrapDue[0], wrapDue[1] };
        wrapDue[0] = wrapDue[1] = false;
        float lfoBefore[2], envBefore = envVal;
        for (int k = 0; k < 2; ++k)
        {
            auto& L = lfo[k];
            lfoBefore[k] = lfoOut[k];
            L.phase += lfoInc[k];
            if (L.phase >= 1.0) { L.phase -= std::floor (L.phase); lfoWrapped[k] = true; }
            if (lfoWrapped[k]) { L.r0 = L.r1; L.r1 = L.random(); }
            const float r = L.raw (std::clamp (P.lfoShape[k], 0, kNumShapes - 1));
            L.s1 += lfoSmooth * (r - L.s1);                       // two one-poles at about 160 Hz: no shape has a hard edge
            L.s2 += lfoSmooth * (L.s1 - L.s2);
            lfoOut[k] = L.s2;
        }
        if (envStage == 1)
        {
            envVal += envAttackStep;
            if (envVal >= 1.0f) { envVal = 1.0f; envStage = 2; }
        }
        else if (envStage == 2) envVal = envSus + (envVal - envSus) * envDecayMul;
        else if (envStage == 3)
        {
            envVal *= envReleaseMul;
            if (envVal < 1.0e-5f) { envVal = 0.0f; envStage = 0; }
        }

        // ---- follower and gate (from the last sample's oversampled audio)
        {
            const float a = P.followFrom == FollowPre ? followPreAbs : followPostAbs;
            follow += (a > follow ? fAtt : fRel) * (a - follow);
            if (follow < 1.0e-9f) follow = 0.0f;
            const float db = follow > 1.0e-6f ? 20.0f * std::log10 (follow) : -120.0f;
            if (! gate && db > thr + 0.5f) gate = true;
            else if (gate && db < thr - 0.5f) gate = false;
            gateSlew = gate ? std::min (1.0f, gateSlew + gateStep) : std::max (0.0f, gateSlew - gateStep);
        }
        const bool gateRose = gate && ! lastGate;
        lastGate = gate;

        // ---- the CV input (volts, after Amount; àradh mode only)
        auto cvVolts = [&] (int s) -> float
        {
            switch (s)
            {
                case CvNormal:   return P.toCv == ToCvFollow ? std::min (kFollowVolts, kFollowVolts * follow)
                                      : (P.toCv == ToCvGate ? kGateVolts * gateSlew : 0.0f);
                case CvSide:     return kAudioVolts * sideMono;
                case CvLfo1:     return kLfoVolts * lfoOut[0];
                case CvLfo2:     return kLfoVolts * lfoOut[1];
                case CvEnv:      return kEnvVolts * envVal;
                case CvNoteSine: return kNoteSineVolts * (float) std::sin (2.0 * kPi * nsPhase);
                default:         return 0.0f;
            }
        };
        float volts = cvVolts (cvSlot.cur);
        if (cvSlot.w < 1.0f) { const float old = cvVolts (cvSlot.prev); volts = old + (volts - old) * cvSlot.w; }
        cvNow = cvAmt * volts * aradh.v;
        const float cvVcaTerm = cvOn[0].v * cvNow / kCvVcaVolts;
        const float cvOct = cvOn[1].v * cvNow * kCvOctPerVolt;
        const float cvResTerm = cvOn[2].v * cvNow / kCvKnobVolts;
        const float cvDecTerm = cvOn[3].v * cvNow / kCvKnobVolts;

        // ---- Strike (àradh mode only)
        {
            float trig = 0.0f;
            if (isAradh)
            {
                trig = pendingStrike;
                if (gateRose && (P.strikeBy == StrikeGate || P.strikeBy == StrikeNotesOrGate)) trig = std::max (trig, 1.0f);
                if ((P.strikeBy == StrikeLfo1 && lfoWrapped[0]) || (P.strikeBy == StrikeLfo2 && lfoWrapped[1])) trig = std::max (trig, 1.0f);
            }
            pendingStrike = 0.0f;
            if (trig > 0.0f)
            {
                strikePeak = trig;
                strikeStage = strikeEnv < trig ? 1 : 2;
                strikes.fetch_add (1, std::memory_order_relaxed);
            }
            if (strikeStage == 1)
            {
                strikeEnv += attackStep;
                if (strikeEnv >= strikePeak) { strikeEnv = strikePeak; strikeStage = 2; }
            }
            else if (strikeStage == 2)
            {
                const double t60 = decaySeconds (std::clamp (decayKnob + cvDecTerm, 0.0f, 1.0f));
                strikeEnv *= (float) std::exp (-6.907755278982137 / (t60 * sr));
                if (strikeEnv < 1.0e-6f) { strikeEnv = 0.0f; strikeStage = 0; }
            }
        }
        const float strikeA = strikeEnv * aradh.v;

        // ---- what the oversampled part needs
        const float k = resonanceK (std::clamp (resKnob + cvResTerm, 0.0f, 1.0f));
        lastK = k;
        const double cg = 1.0 + aradh.v * (gainComp (k) - 1.0);
        const double gv = (double) vcaGain (biasKnob + cvVcaTerm) + strikeA;
        const double gPre = 1.0 + aradh.v * pre.v * (gv - 1.0);
        const double gPost = 1.0 + aradh.v * (1.0f - pre.v) * (gv - 1.0);
        lastVca = gv;
        // the 1V/Oct modulation input (0.2.0): the slow sources here, the note sine per oversampled sample below
        float octCtl = 0.0f, octNs = 0.0f;
        const bool octOn = octSlot.cur != OctOff || (octSlot.w < 1.0f && octSlot.prev != OctOff);
        if (octOn)
        {
            auto value = [&] (int s, float& ns) -> float
            {
                switch (s)
                {
                    case OctLfo1:     return lfoOut[0];
                    case OctLfo2:     return lfoOut[1];
                    case OctEnv:      return envVal;
                    case OctFollow:   return std::min (1.0f, follow);
                    case OctSide:     return sideMono;
                    case OctNoteSine: ns = 1.0f; return 0.0f;
                    default:          return 0.0f;
                }
            };
            float nsCur = 0.0f, nsPrev = 0.0f;
            float v = value (octSlot.cur, nsCur);
            float n = nsCur;
            if (octSlot.w < 1.0f)
            {
                const float old = value (octSlot.prev, nsPrev);
                v = old + (v - old) * octSlot.w;
                n = nsPrev + (nsCur - nsPrev) * octSlot.w;
            }
            octCtl = octDep * kOctModMax * v;
            octNs = octDep * kOctModMax * n;
        }
        float lfF = logF + strikeA * sweepOct + cvOct;
        if (octOn) lfF += octCtl;
        const double lf = (double) lfF;
        // linear FM: the slow sources' value at the start and the end of this sample
        const float fmEnd[3] = { lfoOut[0], lfoOut[1], envVal }, fmStart[3] = { lfoBefore[0], lfoBefore[1], envBefore };
        const double fm = (double) (fmAmt * fmOn.v * (1.0f - aradh.v));
        const double seedAmp = k > kKOsc ? kSeed * std::min (1.0, (double) (k - kKOsc) / (double) (kKMax - kKOsc)) : 0.0;

        // ---- up to the oversampled rate (each input on its own, so its soft clip can run up there)
        const float sv[kNumSignals][2] = { { src[0][0] * gIn[0], src[0][1] * gIn[0] }, { src[1][0] * gIn[1], src[1][1] * gIn[1] },
                                           { src[2][0] * gIn[2], src[2][1] * gIn[2] }, { src[0][0], src[0][1] } };
        bool active[kNumSignals];
        for (int s = 0; s < kNumSignals; ++s) active[s] = s == 3 || gIn[s] > 0.0f || std::fabs (sv[s][0]) + std::fabs (sv[s][1]) > 0.0f;
        for (int q = 0; q < kNumQualities; ++q)
            for (int s = 0; s < kNumSignals; ++s)
                for (int c = 0; c < 2; ++c)
                {
                    if (q == qActive && active[s]) up[q][s][c].process (sv[s][c], sig[s][c]);
                    else up[q][s][c].push (sv[s][c]);
                }
        for (int s = 0; s < 3; ++s)
            if (! active[s]) for (int c = 0; c < 2; ++c) std::fill (sig[s][c], sig[s][c] + fac, 0.0f);

        // ---- the oversampled part
        float preAbs = 0.0f, postAbs = 0.0f;
        const double wl = limitOn.v, mx = mix, lvl = level;
        const double startLf = prevLogHz, startCg = prevCg, startPre = prevVcaPre, startPost = prevVcaPost;
        for (int s = 0; s < fac; ++s)
        {
            const double w = (double) (s + 1) / (double) fac;
            const double lfs = startLf + (lf - startLf) * w;
            const bool nsWanted = octNs != 0.0f || (fm != 0.0 && fmSlot.uses (FmNoteSine));
            const double nsv = nsWanted ? std::sin (2.0 * kPi * nsPhase) : 0.0;
            double hz;
            if (octNs != 0.0f) { hz = std::exp2 (lfs + (double) octNs * nsv); octLast = octCtl + octNs * (float) nsv; }
            else hz = std::exp2 (lfs);
            if (fm != 0.0)
            {
                auto fmSrc = [&] (int fs) -> double
                {
                    switch (fs)
                    {
                        case FmNoteSine: return nsv;
                        case FmSide:     return (double) (sidePrev + (sideMono - sidePrev) * (float) w);
                        case FmLfo1:     return (double) fmStart[0] + (double) (fmEnd[0] - fmStart[0]) * w;
                        case FmLfo2:     return (double) fmStart[1] + (double) (fmEnd[1] - fmStart[1]) * w;
                        case FmEnv:      return (double) fmStart[2] + (double) (fmEnd[2] - fmStart[2]) * w;
                        default:         return 0.0;
                    }
                };
                double src = fmSrc (fmSlot.cur);
                if (fmSlot.w < 1.0f) { const double old = fmSrc (fmSlot.prev); src = old + (src - old) * (double) fmSlot.w; }
                hz *= 1.0 + fm * src;
            }
            nsPhase += nsInc;
            if (nsPhase >= 1.0) nsPhase -= 1.0;
            hz = std::clamp (hz, (double) kMinHz, maxHz);
            const double g = std::tan (kPi * hz / osRate);
            const double G = g / (1.0 + g);
            const double cgs = startCg + (cg - startCg) * w;
            const double gpr = startPre + (gPre - startPre) * w;
            const double gpo = startPost + (gPost - startPost) * w;

            double out[2];
            for (int c = 0; c < 2; ++c)
            {
                double x = 0.0;
                for (int k3 = 0; k3 < 3; ++k3)
                {
                    if (! active[k3]) continue;
                    double v = sig[k3][c][s];
                    const double dw = drive[k3].v;
                    if (dw > 0.0) v += dw * (kMixClip * clip[k3][c].next (v / kMixClip) - v);
                    else clip[k3][c].unprime();
                    x += v;
                }
                preAbs = std::max (preAbs, (float) std::fabs (x));
                double xin = x * gpr * cgs;
                if (seedAmp > 0.0)
                {
                    seedState ^= seedState << 13; seedState ^= seedState >> 17; seedState ^= seedState << 5;
                    xin += seedAmp * ((double) seedState / 4294967295.0 * 2.0 - 1.0);
                }
                auto& L = ladder[c];
                const double y = tickLadder (L, xin, G, (double) k);
                postAbs = std::max (postAbs, (float) std::fabs (y));
                double wet = y * gpo;
                const double hp = wet - L.hpX + hpR * L.hpY;          // the DC blocker
                L.hpX = wet; L.hpY = hp;
                wet = hp * lvl;
                const double dry = (double) sig[3][c][s];
                double o = dry + mx * (wet - dry);
                if (wl > 0.0) o += wl * (lim[c].next (o) - o);
                else lim[c].unprime();
                out[c] = o;
            }
            yL[s] = (float) out[0];
            yR[s] = (float) out[1];
            lastHz = hz;
        }
        prevLogHz = lf; prevCg = cg; prevVcaPre = gPre; prevVcaPost = gPost;
        if (octNs == 0.0f) octLast = octCtl;
        followPreAbs = preAbs;
        followPostAbs = postAbs;
        sidePrev = sideMono;

        float ol = dec[qActive][0].process (yL);
        float orr = dec[qActive][1].process (yR);

        // Quality change: fade out, switch, let the new down-sampling filter fill, fade in (as in PEDWAR).
        if (qPhase != 0 || wantQ != qActive)
        {
            const float sm = qGain * qGain * (3.0f - 2.0f * qGain);
            ol *= sm; orr *= sm;
            if (qPhase == 0) qPhase = 1;
            if (qPhase == 1)
            {
                qGain -= qStep;
                if (qGain <= 0.0f)
                {
                    qGain = 0.0f;
                    setQuality (wantQ);
                    qWait = (int) std::ceil (2.0 * dec[qActive][0].latency()) + 2;
                    qPhase = 2;
                }
            }
            else if (qPhase == 2) { if (--qWait <= 0) qPhase = 3; }
            else if (qPhase == 3)
            {
                if (wantQ != qActive) qPhase = 1;
                else if ((qGain += qStep) >= 1.0f) { qGain = 1.0f; qPhase = 0; }
            }
        }

        // the extra delay that makes the latency the same at every Quality
        delL[delPos] = ol;
        delR[delPos] = orr;
        const int rd = (delPos - extraDelay[qActive] + kDelayLen) % kDelayLen;
        outL[i] = delL[rd];
        outR[i] = delR[rd];
        delPos = (delPos + 1) % kDelayLen;
        peakOut[0] = std::max (peakOut[0], std::fabs (outL[i]));
        peakOut[1] = std::max (peakOut[1], std::fabs (outR[i]));
    }

    // Safety: never keep a broken or vanishing state (denormals).
    for (auto& L : ladder)
    {
        bool ok = std::isfinite (L.u) && std::isfinite (L.hpY);
        for (double s : L.s) ok = ok && std::isfinite (s);
        if (! ok) L = Ladder();
        for (double& s : L.s) if (std::fabs (s) < 1.0e-30) s = 0.0;
        if (std::fabs (L.hpY) < 1.0e-30) L.hpY = 0.0;
    }

    // For the panel
    shownHz.store ((float) std::exp2 (prevLogHz), std::memory_order_relaxed);
    shownK.store (lastK, std::memory_order_relaxed);
    shownStrike.store (strikeEnv * aradh.v, std::memory_order_relaxed);
    shownVca.store ((float) lastVca, std::memory_order_relaxed);
    shownFollow.store (std::min (kFollowVolts, kFollowVolts * follow), std::memory_order_relaxed);
    shownFollowDb.store (follow > 1.0e-6f ? 20.0f * std::log10 (follow) : -120.0f, std::memory_order_relaxed);
    shownGate.store (gate, std::memory_order_relaxed);
    shownCv.store (cvNow, std::memory_order_relaxed);
    for (int k = 0; k < 3; ++k) inMeter[k].store (peakIn[k], std::memory_order_relaxed);
    for (int sd = 0; sd < 2; ++sd) outMeter[sd].store (peakOut[sd], std::memory_order_relaxed);
    scFeeding.store (side.v > 0.5f, std::memory_order_relaxed);
    for (int k = 0; k < 2; ++k) shownLfo[k].store (lfoOut[k], std::memory_order_relaxed);
    shownEnv.store (envVal, std::memory_order_relaxed);
    shownOct.store (octLast, std::memory_order_relaxed);
    (void) lastHz;
}

} // namespace hl
