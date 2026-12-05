// HashigoCheck: runs the plugin layer without a host.
//
//   1. The list of controls is exactly the one fixed in 0.1.0 (same ids, order, ranges, defaults, menu lists), so saved
//      projects and automation keep working. Anything added later must be at the end, version 2.
//   2. Saved projects: this version's state comes back exactly (with the zoom); a project saved by every earlier version
//      (from the golden lists) loads with every control as saved; missing controls get their defaults.
//   3. First load: the defaults make a clearly filtered sound.
//   4. Hosting like Logic: mono, stereo and mono-to-stereo, every sample rate, odd block sizes, bypass, preparing again,
//      MIDI notes striking on their exact sample, the Strike button, the side chain as a MIDI-controlled effect, the
//      latency Logic is told is the real one.
//   5. The panel: every zoom size; "HASHIGO LPF" fits between its ornaments (measured, and in the drawn pixels, at five
//      sizes); every text it draws fits and touches no other (also every knob value over its whole range, every menu
//      entry, and every preset's two lines); no two controls overlap; the dimming rules (the mode, controls that do
//      nothing at the moment, the modulation sources only while something uses them); the fixed artwork is a stored
//      picture; the live update is much lighter than drawing the whole panel.
//   6. Heavy random automation of every control stays finite and bounded.
//   7. CPU of the whole plugin layer (information).
//   8. Presets: Logic's list and the panel's are the same; each sets its controls and keeps Pitch Snap, Scale, Key and
//      Quality; the chosen preset is saved with the project.
//   9. Logic's tempo and bar reach the synced LFOs (a play head like Logic's).
//
// The build workflow runs it on every push and fails if any check fails. "--snapshot <folder>" writes pictures of the
// panel; "--write-golden" writes the 0.1.0 control list (once, for the first build).

#include "PluginEditor.h"
#include "PluginProcessor.h"

#include <chrono>
#include <cmath>
#include <cstdio>
#include <functional>
#include <memory>
#include <random>
#include <vector>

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
using Proc = HashigoAudioProcessor;

static std::vector<juce::RangedAudioParameter*> allParams (Proc& proc)
{
    std::vector<juce::RangedAudioParameter*> v;
    for (auto* base : proc.getParameters())
        if (auto* p = dynamic_cast<juce::RangedAudioParameter*> (base))
            v.push_back (p);
    return v;
}
static float realValue (juce::RangedAudioParameter* p) { return p->convertFrom0to1 (p->getValue()); }
static void setReal (juce::RangedAudioParameter* p, float v) { p->setValueNotifyingHost (p->convertTo0to1 (v)); }
static juce::RangedAudioParameter* param (Proc& proc, const char* id)
{
    return dynamic_cast<juce::RangedAudioParameter*> (proc.getValueTreeState().getParameter (id));
}

// Runs the processor like Logic does: main input (mono or stereo), side chain (optional), stereo or mono output, MIDI.
// A play head like Logic's: a tempo, playing or not, and the place in beats (moved on by the runner).
struct FakePlayHead : public juce::AudioPlayHead
{
    juce::AudioPlayHead::PositionInfo info;
    juce::Optional<juce::AudioPlayHead::PositionInfo> getPosition() const override { return info; }
};

struct Runner
{
    Proc proc;
    double rate;
    int inCh, outCh;
    bool side;
    std::vector<float> outL, outR;

    Runner (double sr, int inChannels = 2, int outChannels = 2, bool sideChain = false, int block = 512)
        : rate (sr), inCh (inChannels), outCh (outChannels), side (sideChain)
    {
        juce::AudioProcessor::BusesLayout layout;
        layout.inputBuses.add (inCh == 1 ? juce::AudioChannelSet::mono() : juce::AudioChannelSet::stereo());
        layout.inputBuses.add (side ? juce::AudioChannelSet::stereo() : juce::AudioChannelSet::disabled());
        layout.outputBuses.add (outCh == 1 ? juce::AudioChannelSet::mono() : juce::AudioChannelSet::stereo());
        const bool ok = proc.setBusesLayout (layout);
        CHECK (ok, "the layout %d in (side chain %d) -> %d out is accepted", inCh, (int) side, outCh);
        proc.setRateAndBufferSizeDetails (sr, block);
        proc.prepareToPlay (sr, block);
    }

    // in (i, l, r, sl, sr): the input and side chain at absolute sample i. notes: MIDI to add to a block (offset, message).
    void run (double seconds, const std::function<void (long, float&, float&, float&, float&)>& in, int block = 512,
              const std::function<void (long, juce::MidiBuffer&, int)>& midiFor = {}, bool bypassed = false,
              const std::function<void (long)>& before = {})
    {
        const long total = (long) (seconds * rate);
        const int chans = std::max (inCh + (side ? 2 : 0), outCh);
        juce::AudioBuffer<float> buf (chans, block);
        long done = 0;
        while (done < total)
        {
            const int n = (int) std::min<long> (block, total - done);
            if (before) before (done);
            buf.setSize (chans, n, false, false, true);
            buf.clear();
            const long start = (long) outL.size();
            for (int i = 0; i < n; ++i)
            {
                float l = 0, r = 0, sl = 0, sr = 0;
                if (in) in (start + i, l, r, sl, sr);
                buf.setSample (0, i, inCh == 1 ? 0.5f * (l + r) : l);
                if (inCh == 2) buf.setSample (1, i, r);
                if (side) { buf.setSample (inCh, i, sl); buf.setSample (inCh + 1, i, sr); }
            }
            juce::MidiBuffer midi;
            if (midiFor) midiFor (start, midi, n);
            if (bypassed) proc.processBlockBypassed (buf, midi);
            else proc.processBlock (buf, midi);
            for (int i = 0; i < n; ++i)
            {
                outL.push_back (buf.getSample (0, i));
                outR.push_back (buf.getSample (outCh == 1 ? 0 : 1, i));
            }
            done += n;
        }
    }
    bool finite (double limit, double& mx) const
    {
        mx = 0.0;
        for (size_t i = 0; i < outL.size(); ++i)
        {
            if (! std::isfinite (outL[i]) || ! std::isfinite (outR[i])) return false;
            mx = std::max (mx, (double) std::max (std::fabs (outL[i]), std::fabs (outR[i])));
        }
        return mx < limit;
    }
};

using In = std::function<void (long, float&, float&, float&, float&)>;
static In tone (double sr, double hz, float amp)
{
    return [=] (long i, float& l, float& r, float&, float&) { l = r = amp * (float) std::sin (2.0 * kPi * hz * (double) i / sr); };
}
static In noiseIn (unsigned seed, float amp)
{
    auto g = std::make_shared<std::mt19937> (seed);
    return [=] (long, float& l, float& r, float&, float&) { std::uniform_real_distribution<float> u (-amp, amp); l = u (*g); r = u (*g); };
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

// ------------------------------------------------------------------------------------------------ 1. the control list

// A value written the same on every computer (4 decimals; the last float digit and "-0" differ between compilers).
static juce::String tidy (float v)
{
    double r = std::round ((double) v * 10000.0) / 10000.0;
    if (r == 0.0) r = 0.0;
    return juce::String (r, 4);
}

static juce::StringArray dumpLayout (Proc& proc)
{
    juce::StringArray lines;
    int i = 0;
    for (auto* p : allParams (proc))
    {
        const auto& r = p->getNormalisableRange();
        juce::String line;
        line << i++ << " " << p->paramID << " v" << p->getVersionHint() << " | " << p->getName (100)
             << " | range " << juce::String (r.start, 4) << ".." << juce::String (r.end, 4) << " step " << juce::String (r.interval, 4)
             << " | default " << tidy (p->convertFrom0to1 (p->getDefaultValue()));
        if (auto* c = dynamic_cast<juce::AudioParameterChoice*> (p)) line << " | choices " << c->choices.joinIntoString (";");
        if (dynamic_cast<juce::AudioParameterBool*> (p) != nullptr) line << " | switch";
        lines.add (line);
    }
    return lines;
}

static juce::Array<juce::File> goldenFiles (const juce::File& dir)
{
    auto files = dir.findChildFiles (juce::File::findFiles, false, "layout-*.txt");
    files.sort();
    return files;
}

static void testControlList (Proc& proc, const juce::File& goldenDir, bool writeGolden)
{
    const auto now = dumpLayout (proc);
    const juce::File first = goldenDir.getChildFile ("layout-0.1.0.txt");
    if (writeGolden)
    {
        first.replaceWithText (now.joinIntoString ("\n") + "\n");
        std::printf ("wrote %s (%d controls)\n", first.getFullPathName().toRawUTF8(), now.size());
        return;
    }
    CHECK (first.existsAsFile(), "the 0.1.0 control list is stored");
    CHECK (now.size() == HlParams::kNumControls, "%d controls", now.size());
    for (const auto& f : goldenFiles (goldenDir))
    {
        juce::StringArray old;
        old.addLines (f.loadFileAsString());
        old.removeEmptyStrings();
        CHECK (now.size() >= old.size(), "%s: control count %d is smaller than the shipped %d", f.getFileName().toRawUTF8(), now.size(), old.size());
        int same = 0;
        for (int i = 0; i < old.size() && i < now.size(); ++i)
        {
            if (old[i] == now[i]) ++same;
            else std::printf ("control %d differs from %s:\n   shipped: %s\n   now:     %s\n", i, f.getFileName().toRawUTF8(), old[i].toRawUTF8(), now[i].toRawUTF8());
        }
        CHECK (same == old.size(), "%s: %d of %d controls identical (ids, order, version, range, default, menus)", f.getFileName().toRawUTF8(), same, old.size());
        for (int i = old.size(); i < now.size(); ++i)
            CHECK (! now[i].contains (" v1 "), "control added after %s must be version 2 or later: %s", f.getFileName().toRawUTF8(), now[i].toRawUTF8());
        std::printf ("control list: %d controls, first %d identical to %s\n", now.size(), same, f.getFileName().toRawUTF8());
    }
    // the identifiers are plain (no hyphens, accents or spaces)
    for (auto* p : allParams (proc))
        CHECK (p->paramID.containsOnly ("abcdefghijklmnopqrstuvwxyzABCDEFGHIJKLMNOPQRSTUVWXYZ0123456789"), "plain id: %s", p->paramID.toRawUTF8());
}

// ------------------------------------------------------------------------------------------------ 2. saved projects

static void compareAll (Proc& a, Proc& b, const char* what)
{
    auto pa = allParams (a), pb = allParams (b);
    CHECK (pa.size() == pb.size(), "%s: control count", what);
    int different = 0;
    for (size_t i = 0; i < pa.size() && i < pb.size(); ++i)
        if (std::fabs (realValue (pa[i]) - realValue (pb[i])) > 1.0e-5f)
        {
            ++different;
            std::printf ("  %s: %s is %g, expected %g\n", what, pb[i]->paramID.toRawUTF8(), realValue (pb[i]), realValue (pa[i]));
        }
    CHECK (different == 0, "%s: %d controls changed", what, different);
}

static void testSavedProjects (const juce::File& goldenDir)
{
    {
        Proc a;
        std::mt19937 g (31);
        for (auto* p : allParams (a)) p->setValueNotifyingHost (std::uniform_real_distribution<float> (0.0f, 1.0f) (g));
        a.setZoom (4);
        juce::MemoryBlock block;
        a.getStateInformation (block);
        Proc b;
        b.setStateInformation (block.getData(), (int) block.getSize());
        compareAll (a, b, "project saved by this version");
        CHECK (b.getZoom() == 4, "zoom saved with the project (%d)", b.getZoom());
        if (auto xml = juce::AudioProcessor::getXmlFromBinary (block.getData(), (int) block.getSize()))
            CHECK (xml->hasTagName ("Parameters") && xml->getNumChildElements() == HlParams::kNumControls, "state layout: %d entries", xml->getNumChildElements());
    }
    for (const auto& f : goldenFiles (goldenDir))
    {
        juce::StringArray old;
        old.addLines (f.loadFileAsString());
        old.removeEmptyStrings();
        const juce::String version = f.getFileNameWithoutExtension().fromFirstOccurrenceOf ("layout-", false, false);
        Proc source;
        std::mt19937 g ((unsigned) version.hashCode());
        juce::XmlElement xml ("Parameters");
        xml.setAttribute ("pluginVersion", version);
        auto ps = allParams (source);
        for (int i = 0; i < old.size() && i < (int) ps.size(); ++i)
        {
            setReal (ps[(size_t) i], ps[(size_t) i]->convertFrom0to1 (std::uniform_real_distribution<float> (0.0f, 1.0f) (g)));
            auto* e = xml.createNewChildElement ("PARAM");
            e->setAttribute ("id", ps[(size_t) i]->paramID);
            e->setAttribute ("value", (double) realValue (ps[(size_t) i]));
        }
        juce::MemoryBlock block;
        juce::AudioProcessor::copyXmlToBinary (xml, block);
        Proc loaded;
        loaded.setStateInformation (block.getData(), (int) block.getSize());
        const juce::String what = "project saved by " + version;
        compareAll (source, loaded, what.toRawUTF8());
        CHECK (loaded.getZoom() == Proc::kDefaultZoom, "%s: default zoom", what.toRawUTF8());
    }
    {
        juce::XmlElement xml ("Parameters");
        auto* e = xml.createNewChildElement ("PARAM"); e->setAttribute ("id", "level"); e->setAttribute ("value", 0.25);
        auto* u = xml.createNewChildElement ("PARAM"); u->setAttribute ("id", "somethingElse"); u->setAttribute ("value", 3.0);
        juce::MemoryBlock block;
        juce::AudioProcessor::copyXmlToBinary (xml, block);
        Proc loaded;
        loaded.setStateInformation (block.getData(), (int) block.getSize());
        CHECK (std::fabs (realValue (param (loaded, "level")) - 0.25f) < 1e-6f, "the saved control comes back");
        CHECK (std::fabs (realValue (param (loaded, "bias")) - hl::Params().bias) < 1e-6f && realValue (param (loaded, "limit")) > 0.5f,
               "missing controls get their defaults");
    }
}

// ------------------------------------------------------------------------------------------------ 3. first load

static void testDefaults()
{
    Runner r (48000.0);
    r.run (2.0, noiseIn (5, 0.3f));
    std::vector<float> in;
    auto src = noiseIn (5, 0.3f);
    for (long i = 0; i < (long) r.outL.size(); ++i) { float l, rr, a, b; src (i, l, rr, a, b); in.push_back (l); }
    const double lvl = 20.0 * std::log10 (rmsOf (r.outL, 4800, 96000) / rmsOf (in, 4800, 96000));
    const double hi = 20.0 * std::log10 (amplitudeAt (r.outL, 4800, 96000, 9000.0, 48000.0) / amplitudeAt (in, 4800, 96000, 9000.0, 48000.0));
    double diff = 0.0;
    for (size_t i = 4800; i < r.outL.size(); ++i) diff += std::fabs (r.outL[i] - r.outR[i]);
    CHECK (lvl > -20.0 && lvl < 3.0 && hi < -30.0, "first load: noise comes out clearly filtered (%.1f dB overall, 9 kHz %.1f dB)", lvl, hi);
    CHECK (diff / (double) r.outL.size() > 1e-3, "first load: left and right stay separate (stereo)");
    std::printf ("first load: noise %.1f dB, 9 kHz %.1f dB\n", lvl, hi);
}

// ------------------------------------------------------------------------------------------------ 4. hosting like Logic

static void testHosting()
{
    struct L { int in, out; };
    for (const L l : { L { 1, 1 }, L { 1, 2 }, L { 2, 2 } })
        for (double sr : { 44100.0, 48000.0, 88200.0, 96000.0, 176400.0, 192000.0 })
        {
            Runner r (sr, l.in, l.out);
            std::mt19937 g ((unsigned) sr + (unsigned) (l.in * 3 + l.out));
            std::uniform_int_distribution<int> u (1, 4096);
            const long total = (long) (1.5 * sr);
            long done = 0;
            while (done < total)
            {
                const int n = (int) std::min<long> (u (g), total - done);
                r.run ((double) n / sr + 0.1 / sr, tone (sr, 330.0, 0.4f), n, [] (long start, juce::MidiBuffer& m, int len)
                {
                    if (start % 7 == 0) m.addEvent (juce::MidiMessage::noteOn (1, 48 + (int) (start % 24), (juce::uint8) 100), len / 2);
                });
                done += n;
            }
            double mx;
            CHECK (r.finite (4.0, mx), "%d in -> %d out at %.0f Hz, odd block sizes, notes: finite (max %.2f)", l.in, l.out, sr, mx);
        }

    // Logic's bypass and preparing again
    {
        Runner r (48000.0);
        r.run (0.5, tone (48000.0, 200.0, 0.5f));
        r.run (0.5, tone (48000.0, 200.0, 0.5f), 512, {}, true);
        r.proc.prepareToPlay (96000.0, 256);
        r.rate = 96000.0;
        r.run (0.5, tone (96000.0, 200.0, 0.5f), 256);
        double mx;
        CHECK (r.finite (4.0, mx), "bypass and a new sample rate: finite (max %.2f)", mx);
    }

    // The latency Logic is told is the real one, at every Quality
    for (int q = 0; q < 3; ++q)
    {
        Runner r (48000.0);
        setReal (param (r.proc, HlParams::mix), 0.0f);
        setReal (param (r.proc, HlParams::quality), (float) q);
        r.proc.prepareToPlay (48000.0, 512);
        r.run (0.1, [] (long i, float& l, float& rr, float&, float&) { l = rr = i == 1000 ? 1.0f : 0.0f; });
        size_t at = 0;
        for (size_t i = 0; i < r.outL.size(); ++i) if (std::fabs (r.outL[i]) > std::fabs (r.outL[at])) at = i;
        CHECK ((int) at - 1000 == r.proc.getLatencySamples() && r.proc.getLatencySamples() > 0,
               "Quality %d: Logic is told %d samples of latency, the sound is %d late", q, r.proc.getLatencySamples(), (int) at - 1000);
    }

    // MIDI: in àradh mode a note strikes on its exact sample (VCA Post, Bias 0: silent until struck)
    {
        Runner r (48000.0);
        using namespace HlParams;
        setReal (param (r.proc, mode), 1.0f);
        setReal (param (r.proc, bias), 0.0f);
        setReal (param (r.proc, cutoff), 1.0f);
        setReal (param (r.proc, resonance), 0.0f);
        r.proc.prepareToPlay (48000.0, 512);
        r.run (0.05, tone (48000.0, 1000.0, 0.3f), 512, [] (long start, juce::MidiBuffer& m, int) { if (start == 1024) m.addEvent (juce::MidiMessage::noteOn (1, 60, (juce::uint8) 127), 300); });
        size_t first = 0;
        for (size_t i = 0; i < r.outL.size(); ++i) if (std::fabs (r.outL[i]) > 1.0e-2f) { first = i; break; }
        const long expect = 1024 + 300 + r.proc.getLatencySamples();
        CHECK (std::labs ((long) first - expect) <= 3, "a note strikes where it is in the block (sound starts at %zu, note at %ld)", first, expect);
    }

    // The Strike button strikes (àradh mode), through the plugin's own control
    {
        Runner r (48000.0);
        using namespace HlParams;
        setReal (param (r.proc, mode), 1.0f);
        setReal (param (r.proc, bias), 0.0f);
        r.run (0.05, tone (48000.0, 300.0, 0.3f));
        setReal (param (r.proc, strike), 1.0f);
        r.run (0.02, tone (48000.0, 300.0, 0.3f));
        setReal (param (r.proc, strike), 0.0f);
        r.run (0.05, tone (48000.0, 300.0, 0.3f));
        CHECK (r.proc.getEngine().strikeCount() == 1 && peakOf (r.outL, 2400, r.outL.size()) > 0.05,
               "the Strike button strikes once (%d), and is heard", r.proc.getEngine().strikeCount());
    }

    // A MIDI-controlled effect in Logic: no track audio, the side chain's audio is filtered (after the 2 s hold)
    {
        Runner r (48000.0, 2, 2, true);
        r.run (3.0, [] (long i, float& l, float& rr, float& sl, float& sr)
        {
            l = rr = 0.0f;
            sl = sr = 0.3f * (float) std::sin (2.0 * kPi * 300.0 * (double) i / 48000.0);
        });
        CHECK (r.proc.getBus (true, 1)->isEnabled() && r.proc.getEngine().sidechainFeeding(), "the side chain bus is on and stands in for the track");
        CHECK (amplitudeAt (r.outL, 120000, 144000, 300.0, 48000.0) > 0.1, "side chain only: it is filtered (%.3f)", amplitudeAt (r.outL, 120000, 144000, 300.0, 48000.0));
    }
}

// ------------------------------------------------------------------------------------------------ 5. the panel

static juce::Component* findById (juce::Component& c, const juce::String& id)
{
    if (c.getComponentID() == id) return &c;
    for (auto* child : c.getChildren())
        if (auto* f = findById (*child, id)) return f;
    return nullptr;
}

// Draws the whole panel once with the text recorder on; checks every text fits the panel and touches no other.
static int checkTexts (Proc& proc, const char* state)
{
    std::vector<HlStyle::DrawnText> rec;
    HlStyle::textRecorder() = &rec;
    {
        std::unique_ptr<juce::AudioProcessorEditor> ed (proc.createEditor());
        auto* e = dynamic_cast<HashigoAudioProcessorEditor*> (ed.get());
        e->getPanel().refresh();
        juce::Image img (juce::Image::ARGB, ed->getWidth(), ed->getHeight(), true);
        juce::Graphics g (img);
        ed->paintEntireComponent (g, true);
    }
    HlStyle::textRecorder() = nullptr;
    int bad = 0;
    for (size_t i = 0; i < rec.size(); ++i)
    {
        const auto& a = rec[i];
        if (a.box.getX() < 2.0f || a.box.getRight() > HlStyle::panelW - 2.0f || a.box.getY() < 2.0f || a.box.getBottom() > HlStyle::panelH - 2.0f)
        {
            if (++bad < 6) std::printf ("  %s: text \"%s\" leaves the panel\n", state, a.text.toRawUTF8());
        }
        for (size_t j = i + 1; j < rec.size(); ++j)
            if (a.box.expanded (0.5f).intersects (rec[j].box) && ! (a.box == rec[j].box && a.text == rec[j].text))
                if (++bad < 12)
                    std::printf ("  %s: \"%s\" (%.1f,%.1f %.1fx%.1f) touches \"%s\" (%.1f,%.1f %.1fx%.1f)\n", state, a.text.toRawUTF8(),
                                 a.box.getX(), a.box.getY(), a.box.getWidth(), a.box.getHeight(), rec[j].text.toRawUTF8(),
                                 rec[j].box.getX(), rec[j].box.getY(), rec[j].box.getWidth(), rec[j].box.getHeight());
    }
    CHECK (bad == 0 && rec.size() > 60, "%s: all %zu texts drawn fit the panel and none touches another (%d problems)", state, rec.size(), bad);
    return (int) rec.size();
}

static void testPanel()
{
    using namespace HlStyle;
    const float tw = titleWidth();
    CHECK (tw > 60.0f && tw <= titleRight - titleLeft, "title width %.1f fits the title area (%.0f)", tw, titleRight - titleLeft);
    std::printf ("title \"HASHIGO LPF\": %.1f of %.0f panel units\n", tw, titleRight - titleLeft);

    for (int z = 0; z < Proc::kNumZooms; ++z)
    {
        Proc proc;
        proc.setZoom (z);
        std::unique_ptr<juce::AudioProcessorEditor> ed (proc.createEditor());
        const float s = Proc::kZooms[z];
        CHECK (ed != nullptr && ed->getWidth() == juce::roundToInt (panelW * s) && ed->getHeight() == juce::roundToInt (panelH * s),
               "zoom %.0f%%: window %d x %d", s * 100.0f, ed->getWidth(), ed->getHeight());
        const auto img = ed->createComponentSnapshot (ed->getLocalBounds(), true, 1.0f);
        CHECK (img.isValid() && img.getWidth() == ed->getWidth(), "zoom %.0f%%: the panel draws", s * 100.0f);
        int spill = 0, inside = 0;
        for (int y = (int) (10 * s); y < (int) (40 * s); ++y)
        {
            for (int x = (int) std::ceil (titleLeft * s); x < (int) (titleRight * s); ++x)
                if (img.getPixelAt (x, y).getBrightness() > 0.6f) ++inside;
            for (int x = (int) std::ceil ((ornamentLeftEnd + 1.5f) * s); x < (int) ((titleLeft - 0.5f) * s); ++x)
                if (img.getPixelAt (x, y).getBrightness() > 0.6f) ++spill;
            for (int x = (int) std::ceil ((titleRight + 0.5f) * s); x < (int) ((ornamentRightStart - 1.5f) * s); ++x)
                if (img.getPixelAt (x, y).getBrightness() > 0.6f) ++spill;
        }
        CHECK (inside > 60 && spill == 0, "zoom %.0f%%: title drawn between its ornaments (%d lit pixels inside, %d outside)", s * 100.0f, inside, spill);
    }

    Proc proc;
    std::unique_ptr<juce::AudioProcessorEditor> edBase (proc.createEditor());
    auto* ed = dynamic_cast<HashigoAudioProcessorEditor*> (edBase.get());
    CHECK (ed != nullptr, "the panel opens");
    if (ed == nullptr) return;
    auto& panel = ed->getPanel();

    // No two controls overlap
    {
        std::vector<juce::Component*> cs;
        for (auto* c : panel.getChildren()) if (c != &panel.getBackdrop()) cs.push_back (c);
        int overlaps = 0;
        for (size_t i = 0; i < cs.size(); ++i)
            for (size_t j = i + 1; j < cs.size(); ++j)
                if (cs[i]->getBounds().intersects (cs[j]->getBounds()))
                    if (++overlaps < 5) std::printf ("  %s overlaps %s\n", cs[i]->getComponentID().toRawUTF8(), cs[j]->getComponentID().toRawUTF8());
        CHECK (overlaps == 0 && cs.size() == HlParams::kNumControls + 2, "no two of the %zu controls overlap (%d overlaps)", cs.size(), overlaps);
        int outside = 0;
        for (auto* c : cs) if (! juce::Rectangle<int> (0, 0, panelW, panelH).contains (c->getBounds())) ++outside;
        CHECK (outside == 0, "every control is inside the panel");
    }

    using namespace HlParams;
    auto live = [&] (const char* id) { auto* c = findById (panel, id); return c != nullptr && c->isEnabled(); };
    auto countLive = [&] (std::initializer_list<const char*> ids) { int n = 0; for (auto* id : ids) n += live (id) ? 1 : 0; return n; };
    // First load (tràigh mode): the tràigh controls are live; those that do nothing now, the àradh row and milestone 2
    // are dimmed
    {
        const int l = countLive ({ mode, in1Source, in1Level, in2Level, in3Level, cutoff, fine, resonance, keys, pitchSnap, pitchScale,
                                   fmSource, level, mix, limit, quality, octSource, "preset", "zoom" });
        CHECK (l == 19, "first load: every tràigh control that does something is live, with the 1V/Oct menu and the Preset menu (%d of 19)", l);
        const int d = countLive ({ pitchKey, in2Source, in3Source, fmAmount, vcaRoute, bias, strikeBy, decay, sweep, velocity, strike,
                                   followFrom, followAttack, followRelease, threshold, toCv, cvSource, cvAmount, cvVca, cvCutoff,
                                   cvRes, cvDecay, lfo1Rate, lfo1Shape, lfo1Sync, lfo2Rate, lfo2Shape, lfo2Sync, envAttack,
                                   envDecay, envSustain, envRelease, octDepth });
        CHECK (d == 0, "first load: Key (Scale Off), the In 2 and In 3 menus (level 0), FM Amount (source Off), the àradh row, the LFOs and Envelope (nothing uses them) and 1V/Oct Depth (Off) are dimmed (%d live)", d);
        setReal (param (proc, in2Level), 0.4f);
        setReal (param (proc, fmSource), (float) hl::FmNoteSine);
        setReal (param (proc, pitchScale), 3.0f);
        panel.refresh();
        CHECK (live (in2Source) && live (fmAmount) && live (pitchKey) && ! live (in3Source), "a level lights its menu; an FM source its Amount; a scale lights Key");
        // the modulation sources light up while something uses them
        setReal (param (proc, octSource), (float) hl::OctLfo1);
        panel.refresh();
        CHECK (live (lfo1Rate) && live (lfo1Shape) && live (lfo1Sync) && live (octDepth) && ! live (lfo2Rate) && ! live (envAttack),
               "1V/Oct from LFO 1 lights LFO 1 and Depth (LFO 2 and the Envelope stay dimmed)");
        setReal (param (proc, fmSource), (float) hl::FmEnv);
        panel.refresh();
        CHECK (live (envAttack) && live (envDecay) && live (envSustain) && live (envRelease) && live (fmAmount), "FM from the Envelope lights the Envelope");
        setReal (param (proc, octSource), (float) hl::OctFollow);
        panel.refresh();
        CHECK (live (followAttack) && live (followRelease) && live (followFrom) && ! live (threshold) && ! live (toCv) && ! live (lfo1Rate),
               "tràigh mode, 1V/Oct from the follower: the follower's own controls light up (Threshold and To CV stay dimmed)");
        setReal (param (proc, octSource), (float) hl::OctOff);
        setReal (param (proc, fmSource), (float) hl::FmNoteSine);
        panel.refresh();
    }
    // àradh mode: the àradh row lights up (each part only while it does something); In 2, In 3 and FM dim
    {
        setReal (param (proc, mode), 1.0f);
        panel.refresh();
        CHECK (live (vcaRoute) && live (bias) && live (strikeBy) && live (decay) && live (sweep) && live (velocity) && live ("strike")
                   && live (cvSource) && live (cvVca) && live (toCv),
               "àradh mode: the VCA, Strike and CV controls are live");
        CHECK (! live (in2Level) && ! live (in2Source) && ! live (fmSource) && ! live (fmAmount) && live (in1Level) && live (in1Source),
               "àradh mode: In 2, In 3 and FM are dimmed, In 1 is live");
        CHECK (! live (cvAmount) && ! live (followAttack) && ! live (threshold), "àradh mode, no CV target: CV Amount and the follower's knobs are dimmed");
        setReal (param (proc, cvVca), 1.0f);
        panel.refresh();
        CHECK (live (cvAmount) && live (followAttack) && live (followRelease) && live (followFrom) && ! live (threshold),
               "a CV target with the follower sent to CV: Amount and the follower's knobs light up (Threshold only with the gate)");
        setReal (param (proc, toCv), (float) hl::ToCvGate);
        panel.refresh();
        CHECK (live (threshold), "the gate sent to CV lights Threshold");
        setReal (param (proc, toCv), (float) hl::ToCvFollow);
        setReal (param (proc, cvVca), 0.0f);
        setReal (param (proc, strikeBy), (float) hl::StrikeGate);
        panel.refresh();
        CHECK (live (threshold) && live (followAttack) && ! live (velocity), "Strike by Gate lights the follower and Threshold, and dims Velocity");
        setReal (param (proc, cvSource), (float) hl::CvSide);
        setReal (param (proc, cvCutoff), 1.0f);
        panel.refresh();
        CHECK (! live (toCv) && live (cvAmount), "the side chain as CV: the Gate/Follow toggle is dimmed");
        setReal (param (proc, strikeBy), (float) hl::StrikeLfo2);
        setReal (param (proc, cvSource), (float) hl::CvEnv);
        panel.refresh();
        CHECK (live (lfo2Rate) && live (lfo2Shape) && live (envAttack) && ! live (lfo1Rate) && live (cvAmount) && ! live (velocity),
               "àradh mode: Strike by LFO 2 lights LFO 2; the Envelope as CV lights the Envelope");
        setReal (param (proc, fmSource), (float) hl::FmLfo1);
        panel.refresh();
        CHECK (! live (lfo1Rate), "àradh mode: an LFO chosen only for FM (tràigh's) stays dimmed");
        // back to the first-load settings
        for (auto* p : allParams (proc)) p->setValueNotifyingHost (p->getDefaultValue());
        panel.refresh();
    }

    // The fixed artwork is stored as a picture
    CHECK (panel.getBackdrop().getCachedComponentImage() != nullptr, "the panel's fixed artwork is stored as a picture");

    // Every knob's value text fits its room over the whole range
    {
        int tooWide = 0;
        float widest = 0.0f;
        for (const auto& k : HashigoPanel::knobInfo())
        {
            auto* p = param (proc, k.id);
            juce::StringArray texts;
            for (int i = 0; i <= 200; ++i) texts.add (p->getText ((float) i / 200.0f, 100));
            const juce::String id (k.id);
            if (id == lfo1Rate || id == lfo2Rate) for (const char* d : hl::kDivisionNames) texts.add (d);
            for (const auto& t : texts)
            {
                const float tw2 = textWidth (t, k.r > 20.0f ? 10.0f : 9.5f, false, k.r > 20.0f ? 0.6f : 0.4f);
                widest = std::max (widest, tw2 / k.room);
                if (tw2 > k.room && ++tooWide < 5) std::printf ("  %s: \"%s\" is %.1f wide, room %.0f\n", k.id, t.toRawUTF8(), tw2, k.room);
            }
        }
        CHECK (tooWide == 0, "every knob's value fits its room over its whole range (%d too wide; fullest %.0f%%)", tooWide, widest * 100.0f);
        // the values are redrawn only when they change, in their own area: that area holds the widest one
        int uncovered = 0;
        for (const auto& k : HashigoPanel::knobInfo())
        {
            const bool big = k.r > 20.0f;
            const auto f = font (big ? 10.0f : 9.5f, false, big ? 0.6f : 0.4f);
            const float y = big ? k.y + k.r + 33.0f : k.y + k.r + 27.0f;
            const juce::Rectangle<float> box (k.x - k.room * 0.5f, y - f.getAscent(), k.room, f.getHeight());
            if (! HashigoPanel::valueArea (k).toFloat().contains (box) && ++uncovered < 5) std::printf ("  %s: its value's area does not hold it\n", k.id);
        }
        CHECK (uncovered == 0, "every knob's value is redrawn (when it changes) over all of its room (%d not)", uncovered);
    }
    // Every menu entry fits its pill
    {
        int tooWide = 0, entries = 0;
        for (auto* m : panel.getMenus())
            for (int i = 0; i < m->numEntries(); ++i)
            {
                ++entries;
                const float tw2 = widthOf (m->shownTextFor (i), m->menuFont());
                if (tw2 > m->textRoom() && ++tooWide < 12)
                    std::printf ("  menu %s: \"%s\" is %.1f wide, room %.1f\n", m->getComponentID().toRawUTF8(), m->shownTextFor (i).toRawUTF8(),
                                 tw2, m->textRoom());
            }
        CHECK (tooWide == 0, "all %d menu entries fit their pills (%d too wide)", entries, tooWide);
    }

    // Every text drawn fits and touches no other: first load, and busy states in both modes
    {
        Proc fresh;
        const int n = checkTexts (fresh, "first load");
        std::printf ("panel texts: %d drawn at first load, none touching\n", n);
    }
    {
        Runner r (48000.0);
        setReal (param (r.proc, in2Level), 1.0f);
        setReal (param (r.proc, in3Level), 1.0f);
        setReal (param (r.proc, fmSource), (float) hl::FmSide);
        setReal (param (r.proc, cutoff), 1.0f);
        setReal (param (r.proc, fine), -600.0f);
        setReal (param (r.proc, pitchScale), 13.0f);
        setReal (param (r.proc, resonance), 1.0f);
        r.run (0.3, noiseIn (2, 0.5f), 512, [] (long s, juce::MidiBuffer& m, int) { if (s == 0) m.addEvent (juce::MidiMessage::noteOn (1, 60, (juce::uint8) 127), 0); });
        checkTexts (r.proc, "tràigh: all inputs, FM from the side chain, top cutoff, self-oscillating, a long scale");
        setReal (param (r.proc, mode), 1.0f);
        setReal (param (r.proc, cvVca), 1.0f);
        setReal (param (r.proc, cvCutoff), 1.0f);
        setReal (param (r.proc, cvAmount), -1.0f);
        setReal (param (r.proc, strikeBy), (float) hl::StrikeNotesOrGate);
        setReal (param (r.proc, toCv), (float) hl::ToCvGate);
        setReal (param (r.proc, cutoff), 0.0f);
        setReal (param (r.proc, decay), 1.0f);
        setReal (param (r.proc, followRelease), 1.0f);
        r.run (0.3, noiseIn (2, 0.5f), 512, [] (long s, juce::MidiBuffer& m, int) { if (s == 0) m.addEvent (juce::MidiMessage::noteOn (1, 64, (juce::uint8) 127), 0); });
        checkTexts (r.proc, "àradh Post: CV on the VCA and cutoff from the gate, struck, lowest cutoff");
        setReal (param (r.proc, vcaRoute), 0.0f);
        setReal (param (r.proc, followFrom), 0.0f);
        setReal (param (r.proc, cvSource), (float) hl::CvSide);
        setReal (param (r.proc, cvRes), 1.0f);
        r.run (0.2, noiseIn (2, 0.5f));
        checkTexts (r.proc, "àradh Pre, following Pre, the side chain as CV");
        // modulation: every source in use, long values
        setReal (param (r.proc, cvSource), (float) hl::CvLfo1);
        setReal (param (r.proc, strikeBy), (float) hl::StrikeLfo2);
        setReal (param (r.proc, octSource), (float) hl::OctEnv);
        setReal (param (r.proc, octDepth), -1.0f);
        setReal (param (r.proc, lfo1Sync), 1.0f);
        setReal (param (r.proc, lfo1Rate), 0.43f);
        setReal (param (r.proc, lfo2Rate), 0.0f);
        setReal (param (r.proc, envAttack), 1.0f);
        setReal (param (r.proc, envDecay), 1.0f);
        setReal (param (r.proc, envRelease), 0.97f);
        r.run (0.2, noiseIn (2, 0.5f), 512, [] (long s, juce::MidiBuffer& m, int) { if (s == 0) m.addEvent (juce::MidiMessage::noteOn (1, 64, (juce::uint8) 127), 0); });
        checkTexts (r.proc, "àradh, modulation: LFO 1 as CV (synced), LFO 2 striking, the Envelope on 1V/Oct");
        setReal (param (r.proc, mode), 0.0f);
        setReal (param (r.proc, keys), 1.0f);
        setReal (param (r.proc, fmSource), (float) hl::FmEnv);
        setReal (param (r.proc, octSource), (float) hl::OctFollow);
        setReal (param (r.proc, in1Source), (float) hl::In1NoteSaw);
        setReal (param (r.proc, in2Source), (float) hl::InNoise);
        setReal (param (r.proc, in3Source), (float) hl::InNoteSaw);
        r.run (0.2, noiseIn (2, 0.5f));
        checkTexts (r.proc, "tràigh, modulation: FM from the Envelope, the follower on 1V/Oct with the notes, Note saw and Noise in");
    }
    // every preset: its two lines fit and touch nothing (in the state it makes)
    {
        int bad = failures;
        for (int i = 0; i < hl::presets::kNumPresets; ++i)
        {
            Proc p;
            p.setCurrentProgram (i);
            const juce::String what = "preset " + juce::String (hl::presets::kInfo[i].name);
            checkTexts (p, what.toRawUTF8());
        }
        CHECK (failures == bad, "every preset's panel draws with every text fitting (%d presets)", hl::presets::kNumPresets);
    }

    // Zoom menu
    auto& zoom = panel.getZoomMenu();
    CHECK (zoom.getNumItems() == 5 && zoom.shownText() == "100%", "Zoom menu: %d entries, shows %s", zoom.getNumItems(), zoom.shownText().toRawUTF8());
    zoom.setSelectedId (4, juce::sendNotificationSync);
    CHECK (proc.getZoom() == 3 && ed->getWidth() == juce::roundToInt (panelW * 1.5f), "choosing Zoom 150%% resizes the window (%d)", ed->getWidth());
}

// ------------------------------------------------------------------------------------------------ presets (milestone 1: Init)

static void testPresets()
{
    using namespace HlParams;
    Proc proc;
    {
        bool names = proc.getNumPrograms() == hl::presets::kNumPresets && proc.getProgramName (0) == "Init";
        for (int i = 0; i < hl::presets::kNumPresets; ++i) names = names && proc.getProgramName (i) == hl::presets::kInfo[i].name;
        CHECK (names, "Logic's preset list: %d presets, Init first", proc.getNumPrograms());
    }
    // each preset sets its controls (as the engine's list says) and keeps Pitch Snap, Scale, Key and Quality
    {
        int ok = 0;
        for (int i = 0; i < hl::presets::kNumPresets; ++i)
        {
            Proc a;
            setReal (param (a, pitchSnap), 1.0f);
            setReal (param (a, pitchScale), 7.0f);
            setReal (param (a, pitchKey), 2.0f);
            setReal (param (a, quality), 2.0f);
            a.setCurrentProgram (i);
            const auto now = a.readParams();
            hl::Params keep;
            keep.snap = 1; keep.scale = 7; keep.key = 2; keep.quality = 2;
            const auto want = hl::presets::presetParams (i, keep);
            const bool same = now.snap == 1 && now.scale == 7 && now.key == 2 && now.quality == 2 && now.mode == want.mode
                           && std::fabs (now.cutoff - want.cutoff) < 1e-5f && std::fabs (now.level - want.level) < 1e-5f
                           && now.in1Source == want.in1Source && now.fmSource == want.fmSource && now.strikeBy == want.strikeBy
                           && now.cvSource == want.cvSource && now.octSource == want.octSource && std::fabs (now.octDepth - want.octDepth) < 1e-5f
                           && now.lfoSync[0] == want.lfoSync[0] && std::fabs (now.lfoRate[1] - want.lfoRate[1]) < 1e-5f
                           && std::fabs (now.envSustain - want.envSustain) < 1e-5f && a.getCurrentProgram() == i;
            if (same) ++ok; else std::printf ("  preset %d (%s) is not set as listed\n", i, hl::presets::kInfo[i].name);
        }
        CHECK (ok == hl::presets::kNumPresets, "every preset sets its controls and keeps Pitch Snap, Scale, Key and Quality (%d of %d)", ok, hl::presets::kNumPresets);
    }
    // the panel's Preset menu: the same list, and choosing from it sets the preset; the choice is saved with the project
    {
        Proc a;
        std::unique_ptr<juce::AudioProcessorEditor> edBase (a.createEditor());
        auto* ed = dynamic_cast<HashigoAudioProcessorEditor*> (edBase.get());
        HlMenu* menu = nullptr;
        if (ed != nullptr) for (auto* m : ed->getPanel().getMenus()) if (m->getComponentID() == "preset") menu = m;
        CHECK (menu != nullptr && menu->getNumItems() == hl::presets::kNumPresets, "the panel's Preset menu has every preset");
        if (menu != nullptr)
        {
            menu->setSelectedId (5, juce::sendNotificationSync);
            CHECK (a.getCurrentProgram() == 4 && a.readParams().strikeBy == hl::StrikeNotes && a.readParams().mode == hl::ModeAradh,
                   "choosing West Coast Synth Voice on the panel sets it (%d)", a.getCurrentProgram());
        }
        juce::MemoryBlock block;
        a.getStateInformation (block);
        Proc b;
        b.setStateInformation (block.getData(), (int) block.getSize());
        CHECK (b.getCurrentProgram() == 4, "the chosen preset is saved with the project (%d)", b.getCurrentProgram());
    }
    setReal (param (proc, pitchSnap), 2.0f);
    setReal (param (proc, pitchScale), 19.0f);
    setReal (param (proc, pitchKey), 4.0f);
    setReal (param (proc, quality), 0.0f);
    setReal (param (proc, cutoff), 0.2f);
    proc.setCurrentProgram (0);
    const auto now = proc.readParams();
    CHECK (now.snap == 2 && now.scale == 19 && now.key == 4 && now.quality == 0, "Init keeps Pitch Snap, Scale, Key and Quality");
    CHECK (std::fabs (now.cutoff - hl::Params().cutoff) < 1e-5f, "Init sets the other controls to the first-load settings");
    Proc a;
    a.setCurrentProgram (0);
    Proc d;
    compareAll (d, a, "Init against the first load");
}

// ------------------------------------------------------------------------------------------------ drawing cost

static void testDrawingCost()
{
    Runner r (48000.0);
    setReal (param (r.proc, HlParams::mode), 1.0f);
    setReal (param (r.proc, HlParams::cvVca), 1.0f);
    r.run (2.0, noiseIn (4, 0.4f));
    for (int z : { 1, 4 })
    {
        r.proc.setZoom (z);
        std::unique_ptr<juce::AudioProcessorEditor> edBase (r.proc.createEditor());
        auto* ed = dynamic_cast<HashigoAudioProcessorEditor*> (edBase.get());
        if (ed == nullptr) { CHECK (false, "the panel opens"); return; }
        const float s = Proc::kZooms[z];
        juce::Image img (juce::Image::ARGB, ed->getWidth(), ed->getHeight(), true);
        juce::RectangleList<int> liveR;
        for (const auto& a : HashigoPanel::liveAreas())
            liveR.add (a.toFloat().transformedBy (juce::AffineTransform::scale (s)).getSmallestIntegerContainer());
        auto timeIt = [&] (bool liveOnly, int n)
        {
            const auto t0 = std::chrono::steady_clock::now();
            for (int i = 0; i < n; ++i)
            {
                juce::Graphics g (img);
                if (liveOnly) g.reduceClipRegion (liveR);
                ed->paintEntireComponent (g, true);
            }
            return std::chrono::duration<double, std::milli> (std::chrono::steady_clock::now() - t0).count() / n;
        };
        auto& backdrop = ed->getPanel().getBackdrop();
        backdrop.setBufferedToImage (false);
        timeIt (false, 3);
        const double whole = timeIt (false, 20);
        backdrop.setBufferedToImage (true);
        timeIt (true, 3);
        const double tick = timeIt (true, 60);
        std::printf ("drawing at zoom %.0f%%: live update %.2f ms, whole panel every time %.2f ms\n", s * 100.0f, tick, whole);
        CHECK (tick < 0.6 * whole, "zoom %.0f%%: the live update (%.2f ms) is much lighter than drawing the whole panel (%.2f ms)", s * 100.0f, tick, whole);
        CHECK (tick < 8.0, "zoom %.0f%%: the live update takes %.2f ms (limit 8 ms; 30 updates a second)", s * 100.0f, tick);
    }
}

// ------------------------------------------------------------------------------------------------ 6. automation, 7. CPU

static void testAutomation()
{
    for (double sr : { 44100.0, 96000.0, 192000.0 })
    {
        Runner r (sr, 2, 2, true);
        std::mt19937 g (77u + (unsigned) sr);
        auto ps = allParams (r.proc);
        r.run (20.0, [sr] (long i, float& l, float& rr, float& sl, float& s2)
        {
            l = 0.5f * (float) std::sin (2.0 * kPi * 110.0 * i / sr); rr = 0.5f * (float) std::sin (2.0 * kPi * 147.0 * i / sr);
            sl = s2 = 0.4f * (float) std::sin (2.0 * kPi * 60.0 * i / sr);
        }, 512, [&] (long start, juce::MidiBuffer& m, int len)
        {
            if (start % 3 == 0) m.addEvent (juce::MidiMessage::noteOn (1, 30 + (int) (start % 60), (juce::uint8) 90), len / 3);
            if (start % 5 == 0) m.addEvent (juce::MidiMessage::noteOff (1, 30 + (int) (start % 60)), len / 2);
        }, false, [&] (long)
        {
            for (auto* p : ps)
                if (std::uniform_int_distribution<int> (0, 7) (g) == 0)
                    p->setValueNotifyingHost (std::uniform_real_distribution<float> (0.0f, 1.0f) (g));
        });
        double mx;
        CHECK (r.finite (16.0, mx), "heavy automation of every control and notes for 20 s at %.0f Hz: finite and bounded (max %.2f)", sr, mx);
        std::printf ("heavy automation, every control, %.0f Hz: max output %.2f\n", sr, mx);
    }
}

static void testCpu()
{
    Runner r (48000.0);
    setReal (param (r.proc, HlParams::in2Level), 0.8f);
    setReal (param (r.proc, HlParams::in3Level), 0.8f);
    const auto t0 = std::chrono::steady_clock::now();
    r.run (10.0, noiseIn (1, 0.5f));
    const double pct = std::chrono::duration<double> (std::chrono::steady_clock::now() - t0).count() / 10.0 * 100.0;
    std::printf ("plugin cpu, 4x, all three inputs, 48 kHz stereo, 512 block: %.2f%% of one core (includes this test's own bookkeeping)\n", pct);
    CHECK (pct < 20.0, "plugin CPU %.2f%%", pct);
}

// ------------------------------------------------------------------------------------------------ 9. Logic's tempo and bar

static void testTransport()
{
    // Struck Eighths: LFO 1 synced to eighth notes strikes; at 120 bpm from the bar's start, 1.9 s holds 7 strikes, on
    // the eighths (the sound starts there, after the latency)
    Runner r (48000.0);
    FakePlayHead head;
    head.info.setBpm (120.0);
    head.info.setIsPlaying (true);
    head.info.setPpqPosition (0.0);
    r.proc.setPlayHead (&head);
    r.proc.setCurrentProgram (13);
    r.run (1.9, tone (48000.0, 200.0, 0.3f), 480, {}, false, [&] (long done) { head.info.setPpqPosition ((double) done / 48000.0 * 2.0); });
    CHECK (r.proc.getEngine().strikeCount() == 7, "Logic's tempo reaches the synced LFO: Struck Eighths at 120 bpm strikes %d times in 1.9 s (7)", r.proc.getEngine().strikeCount());
    // and at 90 bpm, 1.9 s holds 5 (every 0.333 s)
    Runner q (48000.0);
    FakePlayHead h2;
    h2.info.setBpm (90.0);
    h2.info.setIsPlaying (true);
    h2.info.setPpqPosition (0.0);
    q.proc.setPlayHead (&h2);
    q.proc.setCurrentProgram (13);
    q.run (1.9, tone (48000.0, 200.0, 0.3f), 480, {}, false, [&] (long done) { h2.info.setPpqPosition ((double) done / 48000.0 * 1.5); });
    CHECK (q.proc.getEngine().strikeCount() == 5, "at 90 bpm: %d strikes in 1.9 s (5)", q.proc.getEngine().strikeCount());
    std::printf ("transport: Struck Eighths strikes %d times at 120 bpm and %d at 90 bpm in 1.9 s\n", r.proc.getEngine().strikeCount(), q.proc.getEngine().strikeCount());
    r.proc.setPlayHead (nullptr);
    q.proc.setPlayHead (nullptr);
}

// ------------------------------------------------------------------------------------------------ pictures of the panel

static void writeSnapshots (const juce::File& dir)
{
    dir.createDirectory();
    auto shoot = [&] (Proc& proc, const char* name)
    {
        std::unique_ptr<juce::AudioProcessorEditor> editor (proc.createEditor());
        if (auto* e = dynamic_cast<HashigoAudioProcessorEditor*> (editor.get())) e->getPanel().refresh();
        const auto image = editor->createComponentSnapshot (editor->getLocalBounds(), true, 1.0f);
        juce::PNGImageFormat png;
        juce::FileOutputStream out (dir.getChildFile (name));
        out.setPosition (0);
        out.truncate();
        png.writeImageToStream (image, out);
    };
    using namespace HlParams;
    {
        Proc p;
        shoot (p, "panel-first-load-100.png");
    }
    {
        Runner r (48000.0);
        setReal (param (r.proc, in2Level), 0.38f);
        setReal (param (r.proc, fmSource), (float) hl::FmNoteSine);
        setReal (param (r.proc, fmAmount), 0.15f);
        r.run (1.0, noiseIn (8, 0.4f), 512, [] (long s, juce::MidiBuffer& m, int len) { if (s >= 47000 && s < 47000 + len) m.addEvent (juce::MidiMessage::noteOn (1, 62, (juce::uint8) 120), 0); });
        shoot (r.proc, "panel-traigh-sub-and-fm-100.png");
        r.proc.setZoom (0); shoot (r.proc, "panel-zoom-75.png");
        r.proc.setZoom (4); shoot (r.proc, "panel-zoom-200.png");
        r.proc.setZoom (1);
        setReal (param (r.proc, resonance), 1.0f);
        r.run (1.0, {});
        shoot (r.proc, "panel-traigh-self-oscillating-100.png");
    }
    {
        Runner r (48000.0);
        setReal (param (r.proc, mode), 1.0f);
        setReal (param (r.proc, cvVca), 1.0f);
        setReal (param (r.proc, cvCutoff), 1.0f);
        setReal (param (r.proc, cvAmount), 0.56f);
        setReal (param (r.proc, bias), 0.3f);
        r.run (1.0, noiseIn (8, 0.4f), 512, [] (long s, juce::MidiBuffer& m, int len) { if (s >= 46000 && s < 46000 + len) m.addEvent (juce::MidiMessage::noteOn (1, 64, (juce::uint8) 120), 0); });
        shoot (r.proc, "panel-aradh-post-cv-struck-100.png");
        setReal (param (r.proc, vcaRoute), 0.0f);
        setReal (param (r.proc, followFrom), 0.0f);
        setReal (param (r.proc, toCv), (float) hl::ToCvGate);
        setReal (param (r.proc, strikeBy), (float) hl::StrikeGate);
        r.run (0.5, noiseIn (8, 0.4f));
        shoot (r.proc, "panel-aradh-pre-gate-100.png");
    }
    {
        Runner r (48000.0);
        r.proc.setCurrentProgram (9);           // Bar Sweep: LFO 1 on 1V/Oct
        r.run (1.3, noiseIn (8, 0.4f));
        shoot (r.proc, "panel-preset-bar-sweep-100.png");
    }
    {
        Runner r (48000.0);
        r.proc.setCurrentProgram (1);           // East Coast Synth Voice: the Envelope into the CV, a note held
        r.run (0.6, {}, 512, [] (long s, juce::MidiBuffer& m, int) { if (s == 0) m.addEvent (juce::MidiMessage::noteOn (1, 48, (juce::uint8) 110), 0); });
        shoot (r.proc, "panel-preset-east-coast-voice-100.png");
    }
    {
        Runner r (48000.0);
        r.proc.setCurrentProgram (11);          // Auto Wah: the follower on 1V/Oct in tràigh mode
        r.run (0.8, noiseIn (8, 0.4f));
        shoot (r.proc, "panel-preset-auto-wah-100.png");
    }
}

int main (int argc, char** argv)
{
    juce::ScopedJuceInitialiser_GUI gui;

    bool writeGolden = false;
    juce::File goldenDir (HASHIGO_GOLDEN_DIR);
    for (int i = 1; i < argc; ++i)
    {
        if (juce::String (argv[i]) == "--write-golden") writeGolden = true;
        if (juce::String (argv[i]) == "--snapshot" && i + 1 < argc) { writeSnapshots (juce::File (argv[i + 1])); return 0; }
    }

    {
        Proc proc;
        testControlList (proc, goldenDir, writeGolden);
    }
    if (writeGolden) return 0;

    testSavedProjects (goldenDir);
    testDefaults();
    testHosting();
    testPanel();
    testDrawingCost();
    testAutomation();
    testPresets();
    testTransport();
    testCpu();

    std::printf ("plugin checks: %d checks, %d failed\n", checks, failures);
    return failures == 0 ? 0 : 1;
}
