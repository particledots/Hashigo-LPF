// Hashigo LPF engine self-test. Plain C++, no plugin code, no Logic: the build workflow runs it on every push and fails if
// any check fails. Every measurement is made on the sound the engine produces. The numbers promised in the plan (ring
// times, where self-oscillation starts, how closely it stays in tune, the Strike times) are checked here.

#include <hashigo/Engine.h>

#include <chrono>
#include <cmath>
#include <cstdio>
#include <functional>
#include <memory>
#include <random>
#include <vector>

using namespace hl;

static int checks = 0, failures = 0;

#define CHECK(cond, ...)                                                   \
    do {                                                                   \
        ++checks;                                                          \
        if (! (cond)) {                                                    \
            std::printf ("FAIL line %d: %s   ", __LINE__, #cond);          \
            std::printf (__VA_ARGS__);                                     \
            std::printf ("\n");                                            \
            ++failures;                                                    \
        }                                                                  \
    } while (0)

static constexpr double kPi = 3.14159265358979323846;

// ------------------------------------------------------------------------------------------------ helpers

struct Out { std::vector<float> l, r; };
using Src = std::function<void (long i, float& l, float& r, float& sl, float& sr)>;
struct Note { long at; int note; float vel; bool on; };

// Runs an engine for 'seconds' in blocks of 'block'. before(i) runs before each block (to change settings).
static void run (Engine& e, double sr, double seconds, const Src& src, Out& out, int block = 256,
                 const std::vector<Note>& notes = {}, const std::function<void (long)>& before = {}, bool sideChain = false)
{
    const long total = (long) std::lround (seconds * sr);
    std::vector<float> il ((size_t) block), ir ((size_t) block), sl ((size_t) block), srr ((size_t) block), ol ((size_t) block), orr ((size_t) block);
    const long base = (long) out.l.size();
    long done = 0;
    size_t ni = 0;
    while (done < total)
    {
        int n = (int) std::min<long> (block, total - done);
        if (before) before (done);
        // stop the block at the next note so it lands on its sample
        while (ni < notes.size() && notes[ni].at <= base + done)
        {
            if (notes[ni].on) e.noteOn (notes[ni].note, notes[ni].vel); else e.noteOff (notes[ni].note);
            ++ni;
        }
        if (ni < notes.size() && notes[ni].at < base + done + n) n = (int) (notes[ni].at - base - done);
        for (int i = 0; i < n; ++i)
        {
            float a = 0, b = 0, c = 0, d = 0;
            if (src) src (base + done + i, a, b, c, d);
            il[(size_t) i] = a; ir[(size_t) i] = b; sl[(size_t) i] = c; srr[(size_t) i] = d;
        }
        e.process (il.data(), ir.data(), sideChain ? sl.data() : nullptr, sideChain ? srr.data() : nullptr, ol.data(), orr.data(), n);
        for (int i = 0; i < n; ++i) { out.l.push_back (ol[(size_t) i]); out.r.push_back (orr[(size_t) i]); }
        done += n;
    }
}

static Src sine (double sr, double hz, float amp)
{
    return [=] (long i, float& l, float& r, float&, float&) { l = r = amp * (float) std::sin (2.0 * kPi * hz * (double) i / sr); };
}
static Src noise (unsigned seed, float amp)
{
    auto g = std::make_shared<std::mt19937> (seed);
    return [=] (long, float& l, float& r, float&, float&) { std::uniform_real_distribution<float> u (-1.0f, 1.0f); l = amp * u (*g); r = amp * u (*g); };
}
// Pink noise (equal energy per octave; Paul Kellet's filter).
static Src pink (unsigned seed, float amp)
{
    struct St { std::mt19937 g; double b[7] = {}; };
    auto st = std::make_shared<St>();
    st->g.seed (seed);
    return [=] (long, float& l, float& r, float&, float&)
    {
        std::uniform_real_distribution<double> u (-1.0, 1.0);
        auto& b = st->b;
        const double w = u (st->g);
        b[0] = 0.99886 * b[0] + w * 0.0555179; b[1] = 0.99332 * b[1] + w * 0.0750759; b[2] = 0.96900 * b[2] + w * 0.1538520;
        b[3] = 0.86650 * b[3] + w * 0.3104856; b[4] = 0.55000 * b[4] + w * 0.5329522; b[5] = -0.7616 * b[5] - w * 0.0168980;
        const double p = b[0] + b[1] + b[2] + b[3] + b[4] + b[5] + b[6] + w * 0.5362;
        b[6] = w * 0.115926;
        l = r = (float) (amp * p * 0.11);
    };
}

static double rmsOf (const std::vector<float>& v, size_t a, size_t b)
{
    b = std::min (b, v.size());
    double s = 0.0;
    for (size_t i = a; i < b; ++i) s += (double) v[i] * v[i];
    return b > a ? std::sqrt (s / (double) (b - a)) : 0.0;
}
static double peakOf (const std::vector<float>& v, size_t a, size_t b)
{
    b = std::min (b, v.size());
    double m = 0.0;
    for (size_t i = a; i < b; ++i) m = std::max (m, (double) std::fabs (v[i]));
    return m;
}
static double amplitudeAt (const std::vector<float>& v, size_t a, size_t b, double hz, double sr)
{
    b = std::min (b, v.size());
    double re = 0.0, im = 0.0, ws = 0.0;
    for (size_t i = a; i < b; ++i)
    {
        const double w = 0.5 - 0.5 * std::cos (2.0 * kPi * (double) (i - a) / (double) (b - a - 1));
        re += w * v[i] * std::cos (2.0 * kPi * hz * (double) i / sr);
        im += w * v[i] * std::sin (2.0 * kPi * hz * (double) i / sr);
        ws += w;
    }
    return 2.0 * std::sqrt (re * re + im * im) / ws;
}
static double db (double x) { return 20.0 * std::log10 (std::max (1.0e-12, x)); }
// The frequency of a steady tone, from its rising zero crossings (interpolated).
static double frequencyOf (const std::vector<float>& v, size_t a, size_t b, double sr)
{
    b = std::min (b, v.size());
    double first = -1.0, last = -1.0;
    int n = 0;
    for (size_t i = a + 1; i < b; ++i)
        if (v[i - 1] < 0.0f && v[i] >= 0.0f)
        {
            const double t = (double) (i - 1) + (double) (-v[i - 1]) / (double) (v[i] - v[i - 1]);
            if (first < 0.0) first = t;
            last = t;
            ++n;
        }
    return n > 1 ? (double) (n - 1) * sr / (last - first) : 0.0;
}
// How long a decaying sound takes to fall 60 dB: a straight line fitted to its level (in 1 ms steps) from 10 dB to 50 dB
// below its peak.
// With 'hz' given, the level is read at that frequency only (so the resampling filters' faint ringing far above it does
// not count); otherwise it is the plain peak level.
static double t60Of (const std::vector<float>& v, size_t from, double sr, double hiDb = -10.0, double loDb = -50.0, double hz = 0.0)
{
    const int win = std::max (8, (int) (0.001 * sr));
    std::vector<double> lv;
    for (size_t i = from; i + (size_t) (2 * win) < v.size(); i += (size_t) win)
        lv.push_back (db (hz > 0.0 ? amplitudeAt (v, i, i + (size_t) (2 * win), hz, sr) : peakOf (v, i, i + (size_t) win)));
    size_t ip = 0;
    for (size_t i = 0; i < lv.size(); ++i) if (lv[i] > lv[ip]) ip = i;
    double sx = 0, sy = 0, sxx = 0, sxy = 0;
    int n = 0;
    for (size_t i = ip; i < lv.size(); ++i)
    {
        const double d = lv[i] - lv[ip];
        if (d < loDb) break;
        if (d > hiDb) continue;
        const double t = (double) i * win / sr;
        sx += t; sy += d; sxx += t * t; sxy += t * d; ++n;
    }
    if (n < 3) return 0.0;
    const double slope = (n * sxy - sx * sy) / (n * sxx - sx * sx);
    return slope < 0.0 ? -60.0 / slope : 1.0e9;
}

static Params plain()                   // a neutral starting point: In 1 at unity, Level 0 dB, no limiter
{
    Params p;
    p.in1Level = 0.5f;
    p.level = kLevelUnity;
    p.limit = false;
    return p;
}
static Engine* make (const Params& p, double sr)
{
    auto* e = new Engine();
    e->setParams (p);
    e->prepare (sr, 512);
    return e;
}

// ------------------------------------------------------------------------------------------------ 1. the filter

static void testFilter()
{
    const double sr = 48000.0;
    auto gainAt = [&] (Params p, double hz)
    {
        std::unique_ptr<Engine> e (make (p, sr));
        Out o;
        run (*e, sr, 1.0, sine (sr, hz, 0.01f), o);
        return db (amplitudeAt (o.l, 24000, 48000, hz, sr) / 0.01);
    };
    Params p = plain();
    p.cutoff = cutoffKnobFor (1000.0f);
    p.resonance = 0.0f;
    const double g50 = gainAt (p, 50.0), g435 = gainAt (p, 435.0), g4k = gainAt (p, 4000.0), g8k = gainAt (p, 8000.0);
    CHECK (std::fabs (g50) < 0.3, "passband at unity (%.2f dB)", g50);
    CHECK (std::fabs (g435 + 3.0) < 0.5, "Resonance 0: 3 dB down at 0.435 x the cutoff (%.2f dB)", g435);
    CHECK (g4k - g8k > 22.0 && g4k - g8k < 25.0, "24 dB per octave above the cutoff (4 to 8 kHz: %.1f dB)", g4k - g8k);
    std::printf ("slope: 4 kHz to 8 kHz %.1f dB per octave; Resonance 0: %.2f dB at 435 Hz (cutoff 1 kHz)\n", g4k - g8k, g435);

    // the peak at 12:00 sits at the cutoff, about 14 dB above the passband
    p.resonance = 0.5f;
    double best = -100.0, bestHz = 0.0;
    for (double hz = 800.0; hz <= 1100.0; hz += 10.0) { const double g = gainAt (p, hz); if (g > best) { best = g; bestHz = hz; } }
    const double pass = gainAt (p, 50.0);
    CHECK (std::fabs (bestHz - 1000.0) < 100.0 && std::fabs ((best - pass) - peakDb (resonanceK (0.5f))) < 1.5,
           "Resonance 12:00: the peak at %.0f Hz, %.1f dB above the passband (expected %.1f)", bestHz, best - pass, peakDb (resonanceK (0.5f)));
    // the passband's loss at 12:00: tràigh the classic loss, àradh half of it (auto-gain compensation)
    p.mode = ModeAradh;
    const double passA = gainAt (p, 50.0);
    const double expectT = -db (1.0 + resonanceK (0.5f)), expectA = expectT * 0.5;
    CHECK (std::fabs (pass - expectT) < 0.7 && std::fabs (passA - expectA) < 0.7,
           "passband at Resonance 12:00: tràigh %.1f dB (expected %.1f), àradh %.1f dB (expected %.1f)", pass, expectT, passA, expectA);
    std::printf ("resonance at 12:00: peak %.1f dB above the passband at %.0f Hz; passband tràigh %.1f dB, àradh %.1f dB\n", best - pass, bestHz, pass, passA);
}

// ------------------------------------------------------------------------------------------------ 2. self-oscillation

static void testSelfOscillation()
{
    const double sr = 48000.0;
    // where it starts: 88% dies away, 92% sings (at the default cutoff, 1.2 kHz)
    {
        Params p = plain();
        p.resonance = 0.88f;
        std::unique_ptr<Engine> e (make (p, sr));
        Out o;
        run (*e, sr, 0.1, noise (3, 0.3f), o);
        run (*e, sr, 2.1, {}, o);
        const double after = db (peakOf (o.l, (size_t) (2.1 * sr), (size_t) (2.2 * sr)));
        CHECK (after < -80.0, "Resonance 88%%: after a burst of noise it is silent within 2 s (%.1f dB)", after);
        p.resonance = 0.92f;
        std::unique_ptr<Engine> e2 (make (p, sr));
        Out o2;
        run (*e2, sr, 2.6, {}, o2);
        const double at05 = db (peakOf (o2.l, (size_t) (0.5 * sr), (size_t) (0.6 * sr))), at25 = db (peakOf (o2.l, (size_t) (2.5 * sr), (size_t) (2.6 * sr)));
        CHECK (at25 > -30.0 && std::fabs (at05 - at25) < 1.5, "Resonance 92%%, no input: a steady sine within 0.5 s (%.1f dB at 0.5 s, %.1f dB at 2.5 s)", at05, at25);
        std::printf ("self-oscillation starts: 88%% silent 2 s after a burst (%.0f dB); 92%% steady within 0.5 s (%.1f dBFS)\n", after, at25);
    }
    // level and purity at full Resonance, Level 0 dB
    {
        double lo = 100.0, hi = -100.0, at1k = 0.0, h3 = 0.0;
        for (double hz : { 50.0, 110.0, 440.0, 1000.0, 3000.0, 8000.0 })
        {
            Params p = plain();
            p.in1Level = 0.0f;
            p.resonance = 1.0f;
            p.cutoff = cutoffKnobFor ((float) hz);
            std::unique_ptr<Engine> e (make (p, sr));
            Out o;
            run (*e, sr, 4.0, {}, o);
            const double f = cutoffHz (p.cutoff);
            const double a = db (peakOf (o.l, (size_t) (3.0 * sr), (size_t) (4.0 * sr)));
            lo = std::min (lo, a); hi = std::max (hi, a);
            if (hz == 1000.0)
            {
                at1k = a;
                h3 = db (amplitudeAt (o.l, (size_t) (3.0 * sr), (size_t) (4.0 * sr), 3.0 * f, sr) / amplitudeAt (o.l, (size_t) (3.0 * sr), (size_t) (4.0 * sr), f, sr));
            }
        }
        CHECK (std::fabs (at1k + 6.0) < 1.5, "full Resonance: the sine at %.1f dBFS (about -6 expected)", at1k);
        CHECK (hi - lo < 3.0, "full Resonance: the sine's level steady within +-1.5 dB from 50 Hz to 8 kHz (%.1f .. %.1f dB)", lo, hi);
        CHECK (h3 < -30.0, "full Resonance: a clean sine (3rd harmonic %.1f dB)", h3);
        std::printf ("self-oscillation: %.1f dBFS at 1 kHz, %.1f .. %.1f dB from 50 Hz to 8 kHz, 3rd harmonic %.1f dB\n", at1k, lo, hi, h3);
    }
    // how closely it stays in tune: every sample rate and Quality
    {
        double worstLow = 0.0, worstHigh = 0.0;
        int runs = 0;
        for (double rate : { 44100.0, 48000.0, 88200.0, 96000.0, 176400.0, 192000.0 })
            for (int q = 0; q < 3; ++q)
                for (double hz : { 55.0, 110.0, 220.0, 440.0, 1000.0, 2000.0, 4000.0, 6000.0, 8000.0, 10000.0 })
                {
                    Params p = plain();
                    p.in1Level = 0.0f;
                    p.resonance = 1.0f;
                    p.quality = q;
                    p.cutoff = cutoffKnobFor ((float) hz);
                    std::unique_ptr<Engine> e (make (p, rate));
                    Out o;
                    const double len = hz < 150.0 ? 3.5 : 1.6;
                    run (*e, rate, len, {}, o, 512);
                    const double f = frequencyOf (o.l, (size_t) ((len - 1.0) * rate), o.l.size(), rate);
                    const double cents = 1200.0 * std::log2 (f / (double) cutoffHz (p.cutoff));
                    (hz <= 4000.0 ? worstLow : worstHigh) = std::max (hz <= 4000.0 ? worstLow : worstHigh, std::fabs (cents));
                    ++runs;
                }
        CHECK (worstLow <= 5.0, "in tune within 5 cents from 55 Hz to 4 kHz at every sample rate and Quality (worst %.2f)", worstLow);
        CHECK (worstHigh <= 15.0, "in tune within 15 cents from 6 to 10 kHz (worst %.2f)", worstHigh);
        std::printf ("tuning at full Resonance (%d runs, 44.1 to 192 kHz, every Quality): worst %.2f cents to 4 kHz, %.2f cents to 10 kHz\n", runs, worstLow, worstHigh);
    }
    // key tracking: Cutoff at C4, Keys 100%: plays the notes; Keys 50%: half
    {
        Params p = plain();
        p.in1Level = 0.0f;
        p.resonance = 1.0f;
        p.cutoff = cutoffKnobFor (261.62556f);
        double worst = 0.0;
        for (int n : { 36, 48, 55, 60, 67, 72, 84, 96 })
        {
            std::unique_ptr<Engine> e (make (p, sr));
            Out o;
            run (*e, sr, 3.0, {}, o, 256, { { 0, n, 1.0f, true } });
            const double want = 261.62556 * std::exp2 ((n - 60) / 12.0);
            const double f = frequencyOf (o.l, (size_t) (2.0 * sr), o.l.size(), sr);
            worst = std::max (worst, std::fabs (1200.0 * std::log2 (f / want)));
        }
        CHECK (worst <= 5.0, "Keys 100%%: notes C2 to C7 play in tune (worst %.2f cents)", worst);
        p.keys = 0.5f;
        std::unique_ptr<Engine> e (make (p, sr));
        Out o;
        run (*e, sr, 1.6, {}, o, 256, { { 0, 72, 1.0f, true } });
        const double f = frequencyOf (o.l, (size_t) (0.6 * sr), o.l.size(), sr);
        const double semis = 12.0 * std::log2 (f / 261.62556);
        CHECK (std::fabs (semis - 6.0) < 0.05, "Keys 50%%: an octave up moves it 6 semitones (%.3f)", semis);
        std::printf ("key tracking: Keys 100%% worst %.2f cents (C2 to C7); Keys 50%%: %.2f semitones for an octave\n", worst, semis);
    }
    // Pitch Snap, Scale, Key (on the knobs' part)
    {
        const float a = Engine::targetHz (cutoffKnobFor (270.0f), 0.0f, 1.0f, 60, 1, 0, 0);   // 0.55 semitone above C4 -> C#4
        const float b = Engine::targetHz (cutoffKnobFor (270.0f), 0.0f, 1.0f, 60, 0, 0, 0);
        const float c = Engine::targetHz (cutoffKnobFor (277.0f), 0.0f, 1.0f, 60, 0, 1, 0);   // Major in C: C# is not in it
        CHECK (std::fabs (a - 277.18f) < 0.05f && std::fabs (b - 270.0f) < 0.2f, "Snap Semitones lands on C#4 (%.2f Hz), Off leaves it (%.2f)", a, b);
        CHECK (std::fabs (c - 261.63f) < 0.05f || std::fabs (c - 293.66f) < 0.05f, "Scale Major in C: never C# (%.2f Hz)", c);
    }
}

// ------------------------------------------------------------------------------------------------ 3. ring times

static void testRings()
{
    const double sr = 48000.0;
    struct R { float res; double want; const char* name; };
    for (const R r : { R { 0.5f, 0.012, "12:00" }, R { 0.8333f, 0.095, "3:00" }, R { 0.88f, 0.33, "3:25" } })
    {
        Params p = plain();
        p.resonance = r.res;
        p.cutoff = cutoffKnobFor (1000.0f);
        std::unique_ptr<Engine> e (make (p, sr));
        Out o;
        run (*e, sr, 2.0, [] (long i, float& l, float& rr, float&, float&) { l = rr = i == 2000 ? 0.05f : 0.0f; }, o);
        const double t = t60Of (o.l, 1900, sr, -10.0, -50.0, cutoffHz (p.cutoff));
        CHECK (std::fabs (t / r.want - 1.0) < 0.25, "Resonance %s: a ring falls 60 dB in %.0f ms at 1 kHz (stated %.0f ms)", r.name, t * 1000.0, r.want * 1000.0);
        std::printf ("ring at Resonance %s, 1 kHz: %.0f ms to 60 dB down (stated %.0f ms)\n", r.name, t * 1000.0, r.want * 1000.0);
    }
}

// ------------------------------------------------------------------------------------------------ 4. àradh: VCA, Strike

static Params aradhPlain()
{
    Params p = plain();
    p.mode = ModeAradh;
    p.resonance = 0.0f;
    p.cutoff = 1.0f;
    p.sweep = 0.0f;
    p.bias = 0.0f;
    return p;
}

static void testStrike()
{
    const double sr = 48000.0;
    // the envelope's shape: struck by a note, VCA Post, Bias 0, a steady tone in
    for (float dk : { 0.0f, 0.5f, 1.0f })
    {
        Params p = aradhPlain();
        p.decay = dk;
        std::unique_ptr<Engine> e (make (p, sr));
        Out o;
        const double len = dk > 0.9f ? 7.0 : 1.5;
        run (*e, sr, len, sine (sr, 3000.0, 0.3f), o, 64, { { (long) (0.2 * sr), 60, 1.0f, true } });
        const double want = decaySeconds (dk);
        const double t = t60Of (o.l, (size_t) (0.19 * sr), sr, -6.0, -46.0);
        const double tol = dk < 0.1f ? 0.35 : 0.15;
        CHECK (std::fabs (t / want - 1.0) < tol, "Decay %.0f%%: a strike falls 60 dB in %.3f s (stated %.3f s)", dk * 100.0f, t, want);
        if (dk == 0.5f)
        {
            // the rise: 10% to 90% of the peak
            const size_t s0 = (size_t) (0.19 * sr);
            const double pk = peakOf (o.l, s0, s0 + (size_t) (0.05 * sr));
            size_t a = 0, b = 0;
            const int win = 16;
            for (size_t i = s0; i < s0 + (size_t) (0.05 * sr); i += 4)
            {
                const double v = peakOf (o.l, i, i + (size_t) win);
                if (a == 0 && v > 0.1 * pk) a = i;
                if (b == 0 && v > 0.9 * pk) { b = i; break; }
            }
            const double rise = (double) (b - a) / sr;
            CHECK (rise < 0.0025, "a strike rises in about 1 ms (10%% to 90%%: %.2f ms)", rise * 1000.0);
            const double before = db (peakOf (o.l, (size_t) (0.05 * sr), (size_t) (0.15 * sr)));
            CHECK (before < -80.0, "VCA Post, Bias 0: silent before the strike (%.1f dB)", before);
            std::printf ("strike: rises in %.2f ms; ", rise * 1000.0);
        }
        std::printf ("Decay %.0f%%: falls 60 dB in %.3f s (stated %.3f s)\n", dk * 100.0f, t, want);
    }
    // a strike at full Resonance with no input: a sine at the note's pitch for the Decay time
    {
        Params p = aradhPlain();
        p.resonance = 1.0f;
        p.cutoff = cutoffKnobFor (261.62556f);
        p.in1Level = 0.0f;
        std::unique_ptr<Engine> e (make (p, sr));
        Out o;
        run (*e, sr, 3.0, {}, o, 64, { { (long) (1.5 * sr), 67, 1.0f, true } });
        const double before = db (peakOf (o.l, (size_t) (1.0 * sr), (size_t) (1.45 * sr)));
        const double f = frequencyOf (o.l, (size_t) (1.52 * sr), (size_t) (1.62 * sr), sr);
        const double want = 261.62556 * std::exp2 (7.0 / 12.0);
        const double t = t60Of (o.l, (size_t) (1.49 * sr), sr, -6.0, -46.0);
        CHECK (before < -80.0, "full Resonance, VCA Post, Bias 0: silent until struck (%.1f dB)", before);
        CHECK (std::fabs (1200.0 * std::log2 (f / want)) < 5.0, "the struck sine plays the note (%.2f Hz, want %.2f)", f, want);
        CHECK (std::fabs (t / decaySeconds (0.5f) - 1.0) < 0.15, "the struck sine falls 60 dB in the Decay time (%.3f s)", t);
        std::printf ("strike at full Resonance: a sine at %.2f Hz (note G4), silent before (%.0f dB), falls 60 dB in %.3f s\n", f, before, t);
    }
    // Sweep: the strike lifts the cutoff by Sweep at its peak; Velocity sets the height
    {
        Params p = aradhPlain();
        p.cutoff = cutoffKnobFor (500.0f);
        p.sweep = 0.6f;
        p.decay = 1.0f;
        std::unique_ptr<Engine> e (make (p, sr));
        Out o;
        run (*e, sr, 0.1, {}, o, 32);
        e->noteOn (60, 1.0f);
        run (*e, sr, 0.004 + (double) e->latencySamples() / sr, {}, o, 32);
        const double oct = std::log2 (e->cutoffNow() / 500.0);
        CHECK (std::fabs (oct - 3.0) < 0.15, "Sweep +3 oct: the strike lifts the cutoff %.2f octaves", oct);
        Params v = aradhPlain();
        v.decay = 1.0f;
        std::unique_ptr<Engine> ev (make (v, sr));
        Out ov;
        run (*ev, sr, 0.1, {}, ov, 32);
        ev->noteOn (60, 0.5f);
        run (*ev, sr, 0.004 + (double) ev->latencySamples() / sr, {}, ov, 32);
        const float half = ev->strikeNow();
        v.velocity = false;
        ev->setParams (v);
        ev->noteOn (62, 0.5f);
        run (*ev, sr, 0.004 + (double) ev->latencySamples() / sr, {}, ov, 32);
        CHECK (std::fabs (half - 0.5f) < 0.03f && ev->strikeNow() > 0.97f, "Velocity: half velocity strikes half as high (%.2f); Velocity off: full (%.2f)", half, ev->strikeNow());
        std::printf ("sweep: +%.2f octaves at the peak; velocity 0.5 strikes %.2f high\n", oct, half);
    }
    // the Strike button, and tràigh mode ignoring strikes
    {
        Params p = aradhPlain();
        std::unique_ptr<Engine> e (make (p, sr));
        Out o;
        run (*e, sr, 0.05, {}, o);
        p.strike = true;
        e->setParams (p);
        run (*e, sr, 0.01, {}, o);
        CHECK (e->strikeCount() == 1 && e->strikeNow() > 0.5f, "the Strike button strikes (%d)", e->strikeCount());
        Params t = plain();
        std::unique_ptr<Engine> et (make (t, sr));
        Out ot;
        run (*et, sr, 0.3, sine (sr, 200.0, 0.2f), ot, 256, { { 2000, 60, 1.0f, true } });
        CHECK (et->strikeCount() == 0, "tràigh mode: notes do not strike");
    }
}

static void testVca()
{
    const double sr = 48000.0;
    auto levelWith = [&] (Params p, double secs = 1.0)
    {
        std::unique_ptr<Engine> e (make (p, sr));
        Out o;
        run (*e, sr, secs, sine (sr, 100.0, 0.05f), o);
        return db (amplitudeAt (o.l, (size_t) (secs * sr) / 2, (size_t) (secs * sr), 100.0, sr) / 0.05);
    };
    Params p = aradhPlain();
    p.bias = 0.5f;
    const double unity = levelWith (p);
    p.bias = 0.25f;
    const double quarter = levelWith (p);
    p.bias = 1.0f;
    const double top = levelWith (p);
    CHECK (std::fabs (unity) < 0.3 && std::fabs (quarter + 12.0) < 0.5 && std::fabs (top - 12.0) < 0.5,
           "Bias: unity at the centre (%.2f dB), -12 dB at the quarter (%.2f), +12 dB at full (%.2f)", unity, quarter, top);
    // full Resonance with Bias 0: Post silences the sine; Pre lets it drone (it needs no input)
    p = aradhPlain();
    p.resonance = 1.0f;
    p.cutoff = cutoffKnobFor (440.0f);
    p.in1Level = 0.0f;
    std::unique_ptr<Engine> post (make (p, sr));
    Out op;
    run (*post, sr, 2.0, {}, op);
    p.vcaRoute = RoutePre;
    std::unique_ptr<Engine> pre (make (p, sr));
    Out oq;
    run (*pre, sr, 2.0, {}, oq);
    const double dPost = db (peakOf (op.l, 72000, 96000)), dPre = db (peakOf (oq.l, 72000, 96000));
    CHECK (dPost < -80.0 && dPre > -12.0, "full Resonance, Bias 0: Post silent (%.1f dB), Pre drones (%.1f dB)", dPost, dPre);
    // Pre with Bias above unity drives the ladder harder (more harmonics)
    Params d = aradhPlain();
    d.vcaRoute = RoutePre;
    d.bias = 1.0f;
    std::unique_ptr<Engine> hot (make (d, sr));
    Out oh;
    run (*hot, sr, 0.5, sine (sr, 200.0, 0.5f), oh);
    d.bias = 0.5f;
    std::unique_ptr<Engine> cool (make (d, sr));
    Out oc;
    run (*cool, sr, 0.5, sine (sr, 200.0, 0.5f), oc);
    const double hHot = db (amplitudeAt (oh.l, 12000, 24000, 600.0, sr) / amplitudeAt (oh.l, 12000, 24000, 200.0, sr));
    const double hCool = db (amplitudeAt (oc.l, 12000, 24000, 600.0, sr) / amplitudeAt (oc.l, 12000, 24000, 200.0, sr));
    CHECK (hHot > hCool + 10.0, "VCA Pre with Bias at full saturates the ladder (3rd harmonic %.1f dB, at unity %.1f dB)", hHot, hCool);
    std::printf ("VCA: Bias unity %.2f dB, quarter %.2f dB, full %.2f dB; full Resonance Bias 0: Post %.0f dB, Pre %.1f dB; Pre drive 3rd harmonic %.1f dB\n",
                 unity, quarter, top, dPost, dPre, hHot);
}

// ------------------------------------------------------------------------------------------------ 5. mixer, subs, FM

static void testMixer()
{
    const double sr = 48000.0;
    auto at = [&] (Params p, const Src& s, double hz, double secs = 1.0)
    {
        std::unique_ptr<Engine> e (make (p, sr));
        Out o;
        run (*e, sr, secs, s, o);
        return amplitudeAt (o.l, (size_t) (secs * sr) / 2, (size_t) (secs * sr), hz, sr);
    };
    Params p = plain();
    p.resonance = 0.0f;
    p.cutoff = 1.0f;
    const double c = db (at (p, sine (sr, 100.0, 0.05f), 100.0) / 0.05);
    p.in1Level = 0.25f;
    const double q = db (at (p, sine (sr, 100.0, 0.05f), 100.0) / 0.05);
    p.in1Level = 0.75f;
    const double up = db (at (p, sine (sr, 100.0, 0.05f), 100.0) / 0.05);
    p.in1Level = 0.0f;
    const double off = db (at (p, sine (sr, 100.0, 0.05f), 100.0));
    CHECK (std::fabs (c) < 0.3 && std::fabs (q + 12.0) < 0.5 && std::fabs (up - 9.0) < 0.5 && off < -100.0,
           "In 1: unity at the centre (%.2f dB), -12 dB at the quarter (%.2f), +9 dB at 3/4 (%.2f), silent at the bottom (%.0f)", c, q, up, off);
    // drive: a loud sine at full In 1 level gets odd harmonics (the soft clip)
    p.in1Level = 1.0f;
    std::unique_ptr<Engine> e (make (p, sr));
    Out o;
    run (*e, sr, 1.0, sine (sr, 200.0, 0.5f), o);
    const double h3 = db (amplitudeAt (o.l, 24000, 48000, 600.0, sr) / amplitudeAt (o.l, 24000, 48000, 200.0, sr));
    CHECK (h3 > -30.0, "In 1 at full: soft overdrive (3rd harmonic %.1f dB)", h3);
    std::printf ("mixer: In 1 centre %.2f dB, quarter %.2f dB, 3/4 %.2f dB, bottom silent; full drive 3rd harmonic %.1f dB\n", c, q, up, h3);

    // the dividers: In 2 = an octave below In 1 (In 1 itself muted), In 3 = an octave below In 2
    Params s = plain();
    s.resonance = 0.0f;
    s.cutoff = 1.0f;
    s.in1Level = 0.0f;
    s.in2Level = 0.5f;
    const double s110 = at (s, sine (sr, 220.0, 0.3f), 110.0), s220 = at (s, sine (sr, 220.0, 0.3f), 220.0);
    s.in2Level = 0.0f;
    s.in3Level = 0.5f;
    const double s55 = at (s, sine (sr, 220.0, 0.3f), 55.0), s110b = at (s, sine (sr, 220.0, 0.3f), 110.0);
    CHECK (s110 > 0.15 && s220 < 0.02 * s110, "Sub on In 2: a square one octave below In 1 (110 Hz %.3f, 220 Hz %.4f)", s110, s220);
    CHECK (s55 > 0.15 && s110b < 0.02 * s55, "Sub on In 3: one octave below In 2 (55 Hz %.3f)", s55);
    // band-limited: little folding back from a high square (In 1 at 1234 Hz: the sub at 617 Hz; its aliases at 7895 and 1725 Hz)
    s.in3Level = 0.0f;
    s.in2Level = 0.5f;
    std::unique_ptr<Engine> es (make (s, sr));
    Out os;
    run (*es, sr, 2.0, sine (sr, 1234.0, 0.3f), os);
    const double fund = amplitudeAt (os.l, 48000, 96000, 617.0, sr);
    const double al1 = db (amplitudeAt (os.l, 48000, 96000, 7895.0, sr) / fund), al2 = db (amplitudeAt (os.l, 48000, 96000, 1725.0, sr) / fund);
    CHECK (al1 < -40.0 && al2 < -50.0, "the sub is band-limited (aliases at 7895 Hz %.1f dB, 1725 Hz %.1f dB)", al1, al2);
    std::printf ("sub: 110 Hz from 220 Hz (%.3f), 55 Hz on In 3 (%.3f); aliases %.1f dB and %.1f dB\n", s110, s55, al1, al2);

    // àradh mode hears In 1 only
    s.mode = ModeAradh;
    s.bias = 0.5f;
    const double aS = at (s, sine (sr, 220.0, 0.3f), 110.0);
    CHECK (aS < 0.001, "àradh mode: In 2 is not heard (%.5f)", aS);

    // linear FM: the note sine moves a self-oscillating ladder, making sidebands; not in àradh mode
    Params f = plain();
    f.in1Level = 0.0f;
    f.resonance = 1.0f;
    f.cutoff = cutoffKnobFor (1000.0f);
    f.fmSource = FmNoteSine;
    f.fmAmount = 0.3f;
    const double fc = cutoffHz (f.cutoff);
    const double sb = db (at (f, {}, fc + 261.63, 2.0) / at (f, {}, fc, 2.0));
    f.fmAmount = 0.0f;
    const double sb0 = db (at (f, {}, fc + 261.63, 2.0) / at (f, {}, fc, 2.0));
    f.fmAmount = 0.3f;
    f.mode = ModeAradh;
    f.bias = 0.5f;
    const double sbA = db (at (f, {}, fc + 261.63, 2.0) / at (f, {}, fc, 2.0));
    CHECK (sb > -30.0 && sb0 < -60.0 && sbA < -60.0, "linear FM: sidebands with the note sine (%.1f dB), none at 0 (%.1f), none in àradh mode (%.1f)", sb, sb0, sbA);
    std::printf ("FM: note sine at 30%% makes sidebands at %.1f dB (none at 0: %.0f dB)\n", sb, sb0);
}

// ------------------------------------------------------------------------------------------------ 6. follower, gate, CV

static void testFollowerAndCv()
{
    const double sr = 48000.0;
    // the follower: rises with Attack, falls with Release; the gate opens above Threshold
    {
        Params p = aradhPlain();
        p.bias = 0.5f;
        p.followFrom = FollowPre;
        p.followAttack = 0.5663f;     // 5 ms
        p.followRelease = 0.5f;       // 100 ms
        std::unique_ptr<Engine> e (make (p, sr));
        Out o;
        std::vector<float> v;
        run (*e, sr, 1.0, [] (long i, float& l, float& r, float&, float&) { l = r = (i < 24000) ? 0.5f * (float) std::sin (2.0 * kPi * 500.0 * i / 48000.0) : 0.0f; },
             o, 48, {}, [&] (long) { v.push_back (e->followVolts()); });
        const double top = v[24000 / 48 - 1];
        size_t up63 = 0, down37 = 0;
        for (size_t i = 0; i < v.size(); ++i) { if (up63 == 0 && v[i] > 0.63 * top) up63 = i; }
        for (size_t i = 24000 / 48; i < v.size(); ++i) { if (down37 == 0 && v[i] < 0.37 * top) down37 = i; }
        const double tUp = (double) up63 * 48 / sr, tDown = (double) (down37 - 24000 / 48) * 48 / sr;
        CHECK (top > 3.0 && top < 4.2, "follower: a 0.5 sine reads about 4 V (%.2f V)", top);
        CHECK (tUp < 0.012 && tDown > 0.06 && tDown < 0.15, "follower: Attack 5 ms (63%% in %.1f ms), Release 100 ms (37%% in %.0f ms)", tUp * 1000.0, tDown * 1000.0);
        std::printf ("follower: %.2f V for a 0.5 sine, rises to 63%% in %.1f ms, falls to 37%% in %.0f ms\n", top, tUp * 1000.0, tDown * 1000.0);

        p.threshold = -24.0f;
        std::unique_ptr<Engine> g (make (p, sr));
        Out og;
        run (*g, sr, 0.3, sine (sr, 500.0, 0.25f), og);
        const bool loud = g->gateOn();
        run (*g, sr, 0.6, sine (sr, 500.0, 0.01f), og);
        CHECK (loud && ! g->gateOn(), "gate: open at -12 dB, closed at -40 dB (Threshold -24 dB)");
    }
    // the gate strikes (Strike by Gate): one strike per drum hit
    {
        Params p = aradhPlain();
        p.strikeBy = StrikeGate;
        p.followFrom = FollowPre;
        p.followRelease = 0.3f;
        p.threshold = -20.0f;
        std::unique_ptr<Engine> e (make (p, sr));
        Out o;
        run (*e, sr, 2.0, [] (long i, float& l, float& r, float&, float&)
        {
            const long ph = i % 12000;
            l = r = ph < 2400 ? 0.6f * (float) std::exp (-ph / 400.0) * (float) std::sin (2.0 * kPi * 120.0 * ph / 48000.0) : 0.0f;
        }, o);
        CHECK (e->strikeCount() == 8, "Strike by Gate: one strike per hit (%d strikes for 8 hits)", e->strikeCount());
        std::printf ("gate: %d strikes for 8 drum hits\n", e->strikeCount());
    }
    // the manual's compressor: VCA Pre, the follower (Post) normalled into CV, CV on the VCA with a negative Amount
    {
        auto gainFor = [&] (float amount, float amp)
        {
            Params p = aradhPlain();
            p.vcaRoute = RoutePre;
            p.bias = 0.5f;
            p.toCv = ToCvFollow;
            p.cvVca = true;
            p.cvAmount = amount;
            std::unique_ptr<Engine> e (make (p, sr));
            Out o;
            run (*e, sr, 1.0, sine (sr, 100.0, amp), o);
            return db (amplitudeAt (o.l, 24000, 48000, 100.0, sr) / amp);
        };
        const double loud = gainFor (-0.6f, 0.5f) - gainFor (0.0f, 0.5f), quiet = gainFor (-0.6f, 0.01f) - gainFor (0.0f, 0.01f);
        CHECK (loud < -3.0 && quiet > -1.0, "compressor patch: loud input turned down %.1f dB, quiet %.1f dB", loud, quiet);
        std::printf ("CV compressor: loud input %.1f dB, quiet input %.1f dB\n", loud, quiet);
    }
    // the targets, from the side chain as CV (0.2 = 1 V)
    {
        Params p = aradhPlain();
        p.bias = 0.5f;
        p.cvSource = CvSide;
        p.cvAmount = 1.0f;
        p.cvCutoff = true;
        p.cutoff = cutoffKnobFor (500.0f);
        std::unique_ptr<Engine> e (make (p, sr));
        Out o;
        run (*e, sr, 0.3, [] (long, float& l, float& r, float& sl, float& sr2) { l = r = 0.0f; sl = sr2 = 0.2f; }, o, 256, {}, {}, true);
        const double oct = std::log2 (e->cutoffNow() / 500.0);
        CHECK (std::fabs (oct - 0.5) < 0.03, "CV to Cutoff: 1 V moves it half an octave (%.3f)", oct);
        p.cvCutoff = false;
        p.cvRes = true;
        p.resonance = 0.3f;
        std::unique_ptr<Engine> r (make (p, sr));
        run (*r, sr, 0.3, [] (long, float& l, float& rr, float& sl, float& sr2) { l = rr = 0.0f; sl = sr2 = 0.2f; }, o, 256, {}, {}, true);
        CHECK (std::fabs (r->kNow() - resonanceK (0.5f)) < 0.02f, "CV to Resonance: 1 V moves the knob a fifth of its travel (k %.3f)", r->kNow());
        // Decay: 2.5 V on Decay makes the strike half the knob's travel longer
        p.cvRes = false;
        p.cvDecay = true;
        p.decay = 0.25f;
        std::unique_ptr<Engine> d (make (p, sr));
        Out od;
        run (*d, sr, 1.5, [] (long, float& l, float& rr, float& sl, float& sr2) { l = rr = 0.3f * (float) std::sin (0.4 * 0); sl = sr2 = 0.5f; }, od, 64, {}, {}, true);
        CHECK (d->cvVolts() > 2.4f && d->cvVolts() < 2.6f, "the side chain as CV: 0.5 reads 2.5 V (%.2f)", d->cvVolts());
        std::printf ("CV: 1 V on Cutoff %.3f octaves; on Resonance k %.3f\n", oct, r->kNow());
    }
}

// ------------------------------------------------------------------------------------------------ 7. robustness

static Params randomParams (std::mt19937& g)
{
    std::uniform_real_distribution<float> u (0.0f, 1.0f);
    auto pick = [&] (int n) { return std::uniform_int_distribution<int> (0, n - 1) (g); };
    Params p;
    p.mode = pick (2);
    p.in1Source = pick (kNumIn1Sources); p.in1Level = u (g);
    p.in2Source = pick (kNumInSubSources); p.in2Level = u (g);
    p.in3Source = pick (kNumInSubSources); p.in3Level = u (g);
    p.cutoff = u (g); p.fine = -600.0f + 1200.0f * u (g); p.resonance = u (g); p.keys = u (g);
    p.snap = pick (3); p.scale = pick (29); p.key = pick (12);
    p.fmSource = pick (kNumFmSources); p.fmAmount = u (g);
    p.level = u (g); p.mix = u (g); p.limit = pick (2) == 1; p.quality = pick (3);
    p.vcaRoute = pick (2); p.bias = u (g);
    p.strikeBy = pick (kNumStrikeBy); p.decay = u (g); p.sweep = u (g); p.velocity = pick (2) == 1; p.strike = pick (2) == 1;
    p.followFrom = pick (2); p.followAttack = u (g); p.followRelease = u (g); p.threshold = -60.0f * u (g); p.toCv = pick (kNumToCv);
    p.cvSource = pick (kNumCvSources); p.cvAmount = -1.0f + 2.0f * u (g);
    p.cvVca = pick (2) == 1; p.cvCutoff = pick (2) == 1; p.cvRes = pick (2) == 1; p.cvDecay = pick (2) == 1;
    return p;
}

static void testRobustness()
{
    // random automation every 32 samples, with notes and the side chain, at 44.1 to 192 kHz: finite and bounded
    for (double rate : { 44100.0, 96000.0, 192000.0 })
    {
        std::mt19937 g (11u + (unsigned) rate);
        Engine e;
        e.setParams (randomParams (g));
        e.prepare (rate, 512);
        Out o;
        int ticks = 0;
        std::vector<Note> notes;
        for (int k = 0; k < 400; ++k) notes.push_back ({ (long) (k * rate * 0.02), 24 + (k * 7) % 80, 0.3f + 0.7f * (float) ((k * 13) % 10) / 10.0f, (k % 3) != 2 });
        run (e, rate, 8.0, [&] (long i, float& l, float& r, float& sl, float& sr2)
        {
            l = 0.5f * (float) std::sin (2.0 * kPi * 110.0 * i / rate) + 0.2f * (float) std::sin (2.0 * kPi * 3100.0 * i / rate);
            r = 0.5f * (float) std::sin (2.0 * kPi * 165.0 * i / rate);
            sl = sr2 = 0.4f * (float) std::sin (2.0 * kPi * 70.0 * i / rate);
        }, o, 32, notes, [&] (long) { e.setParams (randomParams (g)); ++ticks; }, true);
        bool finite = true;
        double mx = 0.0;
        for (size_t i = 0; i < o.l.size(); ++i)
        {
            finite = finite && std::isfinite (o.l[i]) && std::isfinite (o.r[i]);
            mx = std::max (mx, (double) std::max (std::fabs (o.l[i]), std::fabs (o.r[i])));
        }
        CHECK (finite && mx < 16.0, "random settings every 32 samples at %.0f Hz with notes and side chain: finite and bounded (max %.2f)", rate, mx);
        std::printf ("held random automation at %.0f Hz: %d changes, max output %.2f\n", rate, ticks, mx);
    }

    // every switch flipped on a low sine: no clicks (the sound's sharpest step stays near that of the plain sine)
    {
        const double sr = 48000.0;
        auto sharpest = [&] (bool flip)
        {
            Params p;
            p.resonance = 0.4f;
            p.cutoff = cutoffKnobFor (2000.0f);
            p.in2Level = 0.4f;
            p.decay = 0.8f;
            Engine e;
            e.setParams (p);
            e.prepare (sr, 512);
            Out o;
            int step = 0;
            run (e, sr, 4.0, sine (sr, 80.0, 0.3f), o, 256, {}, [&] (long i)
            {
                if (! flip || i < 24000 || (i / 256) % 20 != 0) return;
                ++step;
                switch (step % 9)
                {
                    case 0: p.mode = 1 - p.mode; break;
                    case 1: p.vcaRoute = 1 - p.vcaRoute; break;
                    case 2: p.limit = ! p.limit; break;
                    case 3: p.in2Source = (p.in2Source + 1) % 2; break;
                    case 4: p.cvVca = ! p.cvVca; break;
                    case 5: p.cvCutoff = ! p.cvCutoff; break;
                    case 6: p.toCv = (p.toCv + 1) % kNumToCv; break;
                    case 7: p.fmSource = p.fmSource == FmOff ? FmNoteSine : FmOff; break;
                    default: p.in1Level = p.in1Level > 0.55f ? 0.5f : 0.6f; break;
                }
                p.cvAmount = 0.3f;
                e.setParams (p);
            });
            double worst = 0.0;
            for (size_t i = 24002; i < o.l.size(); ++i)
                worst = std::max (worst, (double) std::fabs (o.l[i] - 2.0f * o.l[i - 1] + o.l[i - 2]));
            return worst;
        };
        const double plainStep = sharpest (false), flipped = sharpest (true);
        CHECK (flipped < 4.0 * plainStep + 1.0e-4, "switches flipped while a low sine plays: no clicks (sharpest step %.5f, plain %.5f)", flipped, plainStep);
        std::printf ("switches flipped: sharpest step %.5f against %.5f for the plain sine\n", flipped, plainStep);
    }

    // Quality: switching while playing makes no click, and the latency is the same at every Quality
    {
        const double sr = 48000.0;
        Params p = plain();
        Engine e;
        e.setParams (p);
        e.prepare (sr, 512);
        const int lat = e.latencySamples();
        Out o;
        int q = 1;
        run (e, sr, 3.0, sine (sr, 100.0, 0.3f), o, 256, {}, [&] (long i) { if (i > 12000 && (i / 256) % 40 == 0) { q = (q + 1) % 3; p.quality = q; e.setParams (p); } });
        double worst = 0.0;
        for (size_t i = 12002; i < o.l.size(); ++i) worst = std::max (worst, (double) std::fabs (o.l[i] - 2.0f * o.l[i - 1] + o.l[i - 2]));
        CHECK (worst < 0.01, "Quality switched while playing: no click (sharpest step %.5f)", worst);
        CHECK (e.latencySamples() == lat && lat > 0, "the same latency at every Quality (%d samples)", lat);
    }

    // silence in, silence out
    for (int mode : { 0, 1 })
    {
        Params p;
        p.mode = mode;
        Engine e;
        e.setParams (p);
        e.prepare (48000.0, 512);
        Out o;
        run (e, 48000.0, 1.0, {}, o, 256, { { 1000, 60, 1.0f, true } });
        CHECK (peakOf (o.l, 0, o.l.size()) == 0.0, "%s mode, first-load settings: silence in, silence out (%.3g)", mode ? "àradh" : "tràigh", peakOf (o.l, 0, o.l.size()));
    }
}

// ------------------------------------------------------------------------------------------------ 8. aliasing, first load, CPU

static void testAliasing()
{
    const double sr = 48000.0;
    const char* names[3] = { "2x", "4x", "8x" };
    const double limits[3] = { -45.0, -60.0, -70.0 };
    for (int q = 0; q < 3; ++q)
    {
        Params p = plain();
        p.in1Level = 1.0f;          // full drive
        p.resonance = 0.3f;
        p.cutoff = 1.0f;
        p.quality = q;
        std::unique_ptr<Engine> e (make (p, sr));
        Out o;
        run (*e, sr, 1.0, sine (sr, 5000.0, 0.5f), o);
        const double f = amplitudeAt (o.l, 24000, 48000, 5000.0, sr);
        // odd harmonics 7 x 5 kHz and 9 x 5 kHz fold back to 13 kHz and 3 kHz
        const double a = std::max (amplitudeAt (o.l, 24000, 48000, 13000.0, sr), amplitudeAt (o.l, 24000, 48000, 3000.0, sr));
        CHECK (db (a / f) < limits[q], "aliasing at Quality %s: %.1f dB (limit %.0f)", names[q], db (a / f), limits[q]);
        std::printf ("aliasing at Quality %s (5 kHz at full drive): %.1f dB\n", names[q], db (a / f));
    }
}

static void testFirstLoad()
{
    const double sr = 48000.0;
    Engine e;
    e.setParams (Params());
    e.prepare (sr, 512);
    Out o;
    run (e, sr, 4.0, pink (7, 0.62f), o);
    std::vector<float> in;
    auto src = pink (7, 0.62f);
    for (long i = 0; i < (long) o.l.size(); ++i) { float l, r, a, b; src (i, l, r, a, b); in.push_back (l); }
    const double rel = db (rmsOf (o.l, 24000, o.l.size()) / rmsOf (in, 24000, in.size()));
    const double inDb = db (rmsOf (in, 24000, in.size()));
    const double hi = db (amplitudeAt (o.l, 24000, o.l.size(), 9000.0, sr) / amplitudeAt (in, 24000, in.size(), 9000.0, sr));
    CHECK (std::fabs (rel) < 2.0 && hi < -30.0, "first load: pink noise (%.1f dB RMS) comes out filtered (9 kHz %.1f dB) and as loud as it went in (%.1f dB)", inDb, hi, rel);
    std::printf ("first load: pink noise at %.1f dB RMS comes out %.1f dB louder/quieter, 9 kHz %.1f dB\n", inDb, rel, hi);
}

static void testCpu()
{
    const double sr = 48000.0;
    double pct[3] = {};
    for (int q = 0; q < 3; ++q)
    {
        double worst = 0.0;
        for (int mode : { 0, 1 })
        {
            // the worst case: all three inputs driven (subs on), audio-rate FM (tràigh) or the side chain as CV on every
            // target with the VCA (àradh), high Resonance, the limiter, stereo
            Params p;
            p.quality = q;
            p.mode = mode;
            p.in1Level = p.in2Level = p.in3Level = 0.8f;
            p.fmSource = FmSide; p.fmAmount = 1.0f;
            p.resonance = 0.95f;
            p.vcaRoute = RoutePre; p.cvSource = CvSide; p.cvAmount = 1.0f;
            p.cvVca = p.cvCutoff = p.cvRes = p.cvDecay = true;
            p.strikeBy = StrikeNotesOrGate;
            Engine e;
            e.setParams (p);
            e.prepare (sr, 512);
            Out o;
            std::vector<Note> notes;
            for (int k = 0; k < 40; ++k) notes.push_back ({ (long) (k * sr * 0.25), 40 + k % 24, 1.0f, true });
            const auto t0 = std::chrono::steady_clock::now();
            run (e, sr, 10.0, [&] (long i, float& l, float& r, float& sl, float& sr2)
            {
                l = 0.5f * (float) std::sin (2.0 * kPi * 110.0 * i / sr); r = 0.5f * (float) std::sin (2.0 * kPi * 111.0 * i / sr);
                sl = sr2 = 0.3f * (float) std::sin (2.0 * kPi * 300.0 * i / sr);
            }, o, 512, notes, {}, true);
            const double secs = std::chrono::duration<double> (std::chrono::steady_clock::now() - t0).count();
            worst = std::max (worst, secs / 10.0 * 100.0);
        }
        pct[q] = worst;
    }
    std::printf ("CPU: worst case (all inputs driven, audio-rate FM or CV on every target, notes, stereo), %% of one core at 48 kHz: 2x %.2f, 4x %.2f, 8x %.2f\n",
                 pct[0], pct[1], pct[2]);
    CHECK (pct[0] < 10.0 && pct[1] < 15.0 && pct[2] < 30.0, "CPU limits (2x under 10%%, 4x under 15%%, 8x under 30%%): %.2f, %.2f, %.2f", pct[0], pct[1], pct[2]);
}

int main()
{
    testFilter();
    testSelfOscillation();
    testRings();
    testStrike();
    testVca();
    testMixer();
    testFollowerAndCv();
    testRobustness();
    testAliasing();
    testFirstLoad();
    testCpu();
    std::printf ("engine tests: %d checks, %d failed\n", checks, failures);
    return failures == 0 ? 0 : 1;
}
