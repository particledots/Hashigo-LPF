#include "PluginEditor.h"
#include <complex>

using namespace HlStyle;
using Kind = HlSegments::Kind;

namespace
{
    juce::String u8 (const char* s) { return juce::String (juce::CharPointer_UTF8 (s)); }

    const juce::Font& capsFont()  { static const juce::Font f = font (11.0f, false, 2.0f); return f; }
    const juce::Font& smallCaps() { static const juce::Font f = font (9.5f, false, 1.3f); return f; }
    const juce::Font& rowFont()   { static const juce::Font f = font (9.5f, true, 1.4f); return f; }
    const juce::Font& pathFont()  { static const juce::Font f = font (9.5f, false, 1.0f); return f; }
    const juce::Font& boxFont()   { static const juce::Font f = font (9.5f, true, 1.3f); return f; }

    // ---- layout (panel units, from the approved draft)
    constexpr float kStripX0 = 34.0f, kStripX1 = 436.0f, kStripY0 = 68.0f, kStripY1 = 146.0f;
    constexpr float kDbTop = 24.0f, kDbBottom = -54.0f;
    constexpr float kPathY = 112.0f;                          // the signal path's main line
    constexpr float kOutX = 880.0f;                           // where it ends (the output lights)
    constexpr float kInLampX[3] = { 90.0f, 173.0f, 256.0f }, kInLampY = 216.0f;

    float stripX (float hz) { return kStripX0 + (kStripX1 - kStripX0) * std::log10 (hz / 20.0f) / 3.0f; }
    float stripY (float db) { return kStripY0 + (kStripY1 - kStripY0) * (kDbTop - juce::jlimit (kDbBottom, kDbTop, db)) / (kDbTop - kDbBottom); }

    void stroke (juce::Graphics& g, const juce::Path& p, float w = 0.9f)
    {
        g.setColour (gold());
        g.strokePath (p, juce::PathStrokeType (w, juce::PathStrokeType::mitered, juce::PathStrokeType::butt));
    }
    void line (juce::Graphics& g, float x0, float y0, float x1, float y1)
    {
        juce::Path p;
        p.startNewSubPath (x0, y0);
        p.lineTo (x1, y1);
        stroke (g, p);
    }
    void dashed (juce::Graphics& g, float x0, float y0, float x1, float y1, juce::Colour c, float on = 1.5f, float off = 2.0f)
    {
        juce::Path p;
        p.startNewSubPath (x0, y0);
        p.lineTo (x1, y1);
        juce::Path d;
        const float dash[2] = { on, off };
        juce::PathStrokeType (0.8f).createDashedStroke (d, p, dash, 2);
        g.setColour (c);
        g.fillPath (d);
    }
    // A straight line that hops over the lines crossing it (each hop a small arch).
    juce::Path hLine (float y, float x0, float x1, std::initializer_list<float> hops)
    {
        std::vector<float> h;
        for (float x : hops) if (x > std::min (x0, x1) + 6.0f && x < std::max (x0, x1) - 6.0f) h.push_back (x);
        const float dir = x1 > x0 ? 1.0f : -1.0f;
        std::sort (h.begin(), h.end(), [dir] (float a, float b) { return dir > 0 ? a < b : a > b; });
        juce::Path p;
        p.startNewSubPath (x0, y);
        for (float x : h)
        {
            p.lineTo (x - 5.0f * dir, y);
            p.quadraticTo (x, y - 9.0f, x + 5.0f * dir, y);
        }
        p.lineTo (x1, y);
        return p;
    }
    // A lamp whose brightness follows a level (the Signature Edition's faders): a thin ring when silent.
    void levelLamp (juce::Graphics& g, float x, float y, float level, float r = 2.6f)
    {
        const float d = 20.0f * std::log10 (std::max (1.0e-6f, level));
        if (d < -54.0f) { drawLamp (g, x, y, false, r); return; }
        const float a = juce::jlimit (0.2f, 1.0f, (d + 54.0f) / 54.0f);
        g.setColour (lamp().withAlpha (0.22f * a));
        g.fillEllipse (x - r * 2.2f, y - r * 2.2f, r * 4.4f, r * 4.4f);
        g.setColour (lamp().withAlpha (0.35f + 0.65f * a));
        g.fillEllipse (x - r, y - r, r * 2.0f, r * 2.0f);
    }
    void box (juce::Graphics& g, float x0, float x1, const juce::String& s)
    {
        const juce::Rectangle<float> r (x0, kPathY - 14.0f, x1 - x0, 28.0f);
        g.setColour (panel());
        g.fillRoundedRectangle (r, 6.0f);
        g.setColour (gold());
        g.drawRoundedRectangle (r, 6.0f, 0.8f);
        textIn (g, s, boxFont(), (x0 + x1) * 0.5f, kPathY + 3.5f, text(), juce::Justification::centred);
    }
    void circleNode (juce::Graphics& g, float x, float y, float r = 8.0f)
    {
        g.setColour (panel());
        g.fillEllipse (x - r, y - r, r * 2.0f, r * 2.0f);
        g.setColour (gold());
        g.drawEllipse (x - r, y - r, r * 2.0f, r * 2.0f, 0.8f);
    }
    // a frame with its title set into the top line
    void frame (juce::Graphics& g, float x, float y, float w, float h, const juce::String& title, bool centred)
    {
        g.setColour (gold());
        g.drawRoundedRectangle (x, y, w, h, 10.0f, 0.9f);
        const float tw = widthOf (title, capsFont());
        const float tx = centred ? x + w * 0.5f - tw * 0.5f : x + 18.0f;
        g.setColour (panel());
        g.fillRect (tx - 6.0f, y - 5.0f, tw + 12.0f, 10.0f);
        textIn (g, title, capsFont(), tx, y + 4.0f, goldText(), juce::Justification::centredLeft);
    }

    bool isAradhOnly (const juce::String& id)
    {
        using namespace HlParams;
        for (const char* a : { vcaRoute, bias, strikeBy, decay, sweep, velocity, strike, followFrom, followAttack, followRelease,
                               threshold, toCv, cvSource, cvAmount, cvVca, cvCutoff, cvRes, cvDecay })
            if (id == a) return true;
        return false;
    }
    bool isTraighOnly (const juce::String& id)
    {
        using namespace HlParams;
        for (const char* a : { in2Level, in3Level, in2Source, in3Source, fmAmount, fmSource }) if (id == a) return true;
        return false;
    }
    // The follower's own controls: in tràigh mode they are live too while the follower drives the 1V/Oct input.
    bool isFollowerKnob (const juce::String& id)
    {
        using namespace HlParams;
        return id == followFrom || id == followAttack || id == followRelease;
    }
    // A lamp for a modulation source: its brightness follows the source (0 .. 1); a thin ring while nothing uses it.
    void modLamp (juce::Graphics& g, float x, float y, float amount, bool used, float r = 2.8f)
    {
        if (! used || amount < 0.02f)
        {
            g.setColour (muted().withMultipliedAlpha (used ? 1.0f : dimAlpha));
            g.drawEllipse (x - r + 0.3f, y - r + 0.3f, 2.0f * r - 0.6f, 2.0f * r - 0.6f, 0.9f);
            return;
        }
        const float a = juce::jlimit (0.0f, 1.0f, amount);
        g.setColour (lamp().withAlpha (0.22f * a));
        g.fillEllipse (x - r * 2.2f, y - r * 2.2f, r * 4.4f, r * 4.4f);
        g.setColour (lamp().withAlpha (0.3f + 0.7f * a));
        g.fillEllipse (x - r, y - r, r * 2.0f, r * 2.0f);
    }
    // What the modulation sources reach now (the dimming rules and the lamps).
    struct ModUse { bool lfo[2], env, follower, followerInTraigh; };
    ModUse modUse (const hl::Params& s)
    {
        const bool aradh = s.mode == hl::ModeAradh;
        const bool anyTarget = s.cvVca || s.cvCutoff || s.cvRes || s.cvDecay;
        const bool strikeGate = s.strikeBy == hl::StrikeGate || s.strikeBy == hl::StrikeNotesOrGate;
        const bool normal = s.cvSource == hl::CvNormal;
        ModUse u {};
        for (int k = 0; k < 2; ++k)
            u.lfo[k] = (! aradh && s.fmSource == hl::FmLfo1 + k) || (aradh && s.strikeBy == hl::StrikeLfo1 + k)
                    || (aradh && anyTarget && s.cvSource == hl::CvLfo1 + k) || s.octSource == hl::OctLfo1 + k;
        u.env = (! aradh && s.fmSource == hl::FmEnv) || (aradh && anyTarget && s.cvSource == hl::CvEnv) || s.octSource == hl::OctEnv;
        u.follower = (aradh && ((normal && s.toCv != hl::ToCvOff && anyTarget) || strikeGate)) || s.octSource == hl::OctFollow;
        u.followerInTraigh = ! aradh && s.octSource == hl::OctFollow;
        return u;
    }
    // The label of the line into the ladder from above: the notes (key tracking) and the 1V/Oct modulation input.
    juce::String notesLabel (const hl::Params& s)
    {
        const bool notes = s.keys > 0.0f, oct = s.octSource != hl::OctOff;
        if (notes && oct) return juce::String (juce::CharPointer_UTF8 ("NOTES \xc2\xb7 1V/OCT"));
        return notes ? "NOTES" : (oct ? "1V/OCT" : "");
    }
}

// ================================================================================================ the controls

const std::vector<HashigoPanel::KnobInfo>& HashigoPanel::knobInfo()
{
    using namespace HlParams;
    static const std::vector<KnobInfo> k = {
        { in1Level,      62.0f, 242.0f, 24.0f, "IN 1", true, 74.0f },
        { in2Level,     145.0f, 242.0f, 24.0f, "IN 2", true, 74.0f },
        { in3Level,     228.0f, 242.0f, 24.0f, "IN 3", true, 74.0f },
        { cutoff,       345.0f, 242.0f, 31.0f, "CUTOFF", false, 90.0f },
        { resonance,    445.0f, 242.0f, 31.0f, "RESONANCE", false, 90.0f },
        { fine,         528.0f, 230.0f, 16.0f, "FINE", true, 54.0f },
        { keys,         586.0f, 230.0f, 16.0f, "KEYS", false, 54.0f },
        { fmAmount,     682.0f, 242.0f, 24.0f, "AMOUNT", false, 90.0f },
        { level,        792.0f, 242.0f, 24.0f, "LEVEL", false, 74.0f },
        { mix,          862.0f, 230.0f, 16.0f, "MIX", false, 54.0f },
        { bias,          62.0f, 428.0f, 24.0f, "BIAS", true, 80.0f },
        { decay,        246.0f, 428.0f, 24.0f, "DECAY", false, 80.0f },
        { sweep,        318.0f, 416.0f, 16.0f, "SWEEP", false, 60.0f },
        { followAttack, 486.0f, 416.0f, 16.0f, "ATTACK", false, 60.0f },
        { followRelease,552.0f, 416.0f, 16.0f, "RELEASE", false, 60.0f },
        { threshold,    624.0f, 416.0f, 16.0f, "THRESHOLD", false, 60.0f },
        { cvAmount,     766.0f, 428.0f, 24.0f, "AMOUNT", true, 80.0f },
        // modulation
        { lfo1Rate,      58.0f, 628.0f, 16.0f, "RATE", false, 58.0f },
        { lfo2Rate,     228.0f, 628.0f, 16.0f, "RATE", false, 58.0f },
        { envAttack,    392.0f, 628.0f, 14.0f, "ATT", false, 44.0f },
        { envDecay,     438.0f, 628.0f, 14.0f, "DEC", false, 44.0f },
        { envSustain,   484.0f, 628.0f, 14.0f, "SUS", false, 44.0f },
        { envRelease,   530.0f, 628.0f, 14.0f, "REL", false, 44.0f },
        { octDepth,     598.0f, 628.0f, 16.0f, "DEPTH", true, 56.0f },
    };
    return k;
}

HashigoPanel::HashigoPanel (HashigoAudioProcessor& p) : proc (p)
{
    setLookAndFeel (&lnf);
    using namespace HlParams;

    backdrop.setBounds (0, 0, panelW, panelH);
    backdrop.setInterceptsMouseClicks (false, false);
    backdrop.setBufferedToImage (true);
    addAndMakeVisible (backdrop);

    // Header: the mode switch and Zoom
    segs (mode, { u8 ("TR\xc3\x80IGH"), u8 ("\xc3\x80RADH") }, { 722, 15, 128, 20 }, Kind::Pill);
    {
        juce::StringArray zooms;
        for (float z : HashigoAudioProcessor::kZooms) zooms.add (juce::String (juce::roundToInt (z * 100.0f)) + "%");
        menus.push_back (std::make_unique<HlMenu> ("", zooms));
        zoomMenu = menus.back().get();
        for (int i = 0; i < zooms.size(); ++i) zoomMenu->addItem ("Zoom " + zooms[i], i + 1);
        zoomMenu->setSelectedId (proc.getZoom() + 1, juce::dontSendNotification);
        zoomMenu->setBounds (856, 15, 56, 20);
        zoomMenu->setComponentID ("zoom");
        zoomMenu->onChange = [this]
        {
            const int z = zoomMenu->getSelectedId() - 1;
            if (z >= 0 && onZoomChosen) onZoomChosen (z);
        };
        addAndMakeVisible (*zoomMenu);
    }

    for (const auto& k : knobInfo()) knob (k);

    // Mixer: the sources
    menuFor (in1Source, "", { "TRACK", "SIDE", "NOISE", "SAW" }, { 29, 312, 66, 20 });
    menuFor (in2Source, "", { "SUB", "SIDE", "NOISE", "SAW" }, { 112, 312, 66, 20 });
    menuFor (in3Source, "", { "SUB", "SIDE", "NOISE", "SAW" }, { 195, 312, 66, 20 });

    // Filter: Pitch Snap, Scale, Key
    menuFor (pitchSnap, "SNAP", { "OFF", "SEMI", "STEP" }, { 502, 288, 104, 18 });
    menuFor (pitchScale, "", { "SCALE OFF", "MAJOR", "DORIAN", "PHRYGIAN", "LYDIAN", "MIXOLYD", "MINOR", "LOCRIAN",
                              "HARM MIN", "MEL MIN", "HARM MAJ", "HUNG MIN", "PHRYG DOM", "DBL HARM", "NEAP MIN", "NEAP MAJ",
                              "ENIGMATIC", "MAJ PENTA", "MIN PENTA", "BLUES", "HIRAJOSHI", "IN SEN", "KUMOI", "IWATO",
                              "WHOLE TONE", "OCT W-H", "OCT H-W", "PROMETH", "CHROMATIC" }, { 502, 310, 104, 18 });
    menuFor (pitchKey, "KEY", { "C", "C#", "D", "D#", "E", "F", "F#", "G", "G#", "A", "A#", "B" }, { 502, 332, 104, 18 });

    // FM
    menuFor (fmSource, "", { "OFF", "NOTE SINE", "SIDE", "LFO 1", "LFO 2", "ENV" }, { 636, 316, 92, 20 });

    // Output
    segs (limit, { "LIMIT" }, { 752, 316, (int) HlSegments::naturalWidth ("LIMIT") + 2, 20 }, Kind::Option);
    segs (quality, { "2x", "4x", "8x" }, { 814, 316, 86, 20 }, Kind::Pill);

    // VCA
    segs (vcaRoute, { "PRE", "POST" }, { 92, 410, 90, 20 }, Kind::Pill);

    // Strike
    {
        auto* prm = dynamic_cast<juce::RangedAudioParameter*> (proc.getValueTreeState().getParameter (strike));
        strikeButton = std::make_unique<HlButton> (*prm);
        strikeButton->setBounds (371, 397, 38, 38);
        strikeButton->setComponentID (strike);
        addAndMakeVisible (*strikeButton);
    }
    menuFor (strikeBy, "BY", { "NOTES", "GATE", "NOTE/GATE", "LFO 1", "LFO 2" }, { 290, 478, 132, 20 });
    segs (velocity, { "VELOCITY" }, { 288, 510, (int) HlSegments::naturalWidth ("VELOCITY") + 2, 20 }, Kind::Option);

    // Follower · Gate
    segs (followFrom, { "PRE", "POST" }, { 462, 485, 94, 20 }, Kind::Pill);
    segs (toCv, { "OFF", "FOL", "GATE" }, { 564, 485, 132, 20 }, Kind::Pill);

    // CV
    {
        const char* ids[4] = { cvVca, cvCutoff, cvRes, cvDecay };
        const char* names[4] = { "VCA", "CUTOFF", "RES", "DECAY" };
        for (int t = 0; t < 4; ++t)
            segs (ids[t], { names[t] }, { 812, 403 + 18 * t, (int) HlSegments::naturalWidth (names[t]) + 2, 17 }, Kind::Option);
    }
    menuFor (cvSource, "SOURCE", { "NORMAL", "SIDE", "LFO 1", "LFO 2", "ENV", "NOTE SINE" }, { 730, 488, 166, 20 });

    // Modulation
    const juce::StringArray shapes { "SINE", "TRI", "SAW UP", "SAW DN", "SQUARE", "RND STEP", "RND SMTH" };
    menuFor (lfo1Shape, "", shapes, { 90, 606, 92, 20 });
    menuFor (lfo2Shape, "", shapes, { 260, 606, 92, 20 });
    segs (lfo1Sync, { "SYNC" }, { 90, 636, (int) HlSegments::naturalWidth ("SYNC") + 2, 20 }, Kind::Option);
    segs (lfo2Sync, { "SYNC" }, { 260, 636, (int) HlSegments::naturalWidth ("SYNC") + 2, 20 }, Kind::Option);
    menuFor (octSource, "", { "OFF", "LFO 1", "LFO 2", "ENV", "FOLLOW", "NOTE SINE", "SIDE" }, { 626, 606, 94, 20 });

    // Presets (Logic's preset menu has the same list)
    {
        juce::StringArray shortNames;
        for (const auto& info : hl::presets::kInfo) shortNames.add (info.shortName);
        menus.push_back (std::make_unique<HlMenu> ("", shortNames));
        presetMenu = menus.back().get();
        for (int i = 0; i < hl::presets::kNumPresets; ++i) presetMenu->addItem (hl::presets::kInfo[i].name, i + 1);
        presetMenu->setSelectedId (proc.getCurrentProgram() + 1, juce::dontSendNotification);
        presetMenu->setBounds (756, 598, 136, 20);
        presetMenu->setComponentID ("preset");
        presetMenu->onChange = [this]
        {
            const int i = presetMenu->getSelectedId() - 1;
            if (i >= 0) proc.setCurrentProgram (i);
        };
        addAndMakeVisible (*presetMenu);
    }

    timerCallback();
    startTimerHz (30);
}

HashigoPanel::~HashigoPanel()
{
    stopTimer();
    setLookAndFeel (nullptr);
}

void HashigoPanel::dim (juce::Component* c, bool dimmed)
{
    if (c == nullptr || c->isEnabled() == ! dimmed) return;
    c->setEnabled (! dimmed);                 // drawn dimmed by the control itself (see Controls.h)
}

HlKnob& HashigoPanel::knob (const KnobInfo& k)
{
    knobs.push_back (std::make_unique<HlKnob> (proc.getValueTreeState(), k.id));
    auto& s = *knobs.back();
    const int d = juce::roundToInt (k.r * 2.0f);
    s.setBounds (juce::roundToInt (k.x - k.r), juce::roundToInt (k.y - k.r), d, d);
    s.setComponentID (k.id);
    addAndMakeVisible (s);
    return s;
}

HlSegments& HashigoPanel::segs (const char* id, juce::StringArray labels, juce::Rectangle<int> r, Kind kind)
{
    auto* prm = dynamic_cast<juce::RangedAudioParameter*> (proc.getValueTreeState().getParameter (id));
    jassert (prm != nullptr);
    segments.push_back (std::make_unique<HlSegments> (*prm, std::move (labels), kind));
    auto& s = *segments.back();
    s.setBounds (r);
    s.setComponentID (id);
    addAndMakeVisible (s);
    return s;
}

HlMenu& HashigoPanel::menuFor (const char* id, const juce::String& prefix, juce::StringArray shortNames, juce::Rectangle<int> r,
                               bool compact)
{
    menus.push_back (std::make_unique<HlMenu> (prefix, std::move (shortNames), compact));
    auto& m = *menus.back();
    m.bind (proc.getValueTreeState(), id);
    m.setBounds (r);
    addAndMakeVisible (m);
    return m;
}

std::vector<HlMenu*> HashigoPanel::getMenus()
{
    std::vector<HlMenu*> v;
    for (auto& m : menus) v.push_back (m.get());
    return v;
}

juce::Array<juce::Rectangle<int>> HashigoPanel::liveAreas()
{
    juce::Array<juce::Rectangle<int>> a;
    a.add ({ 16, 54, 437, 115 });           // the response strip
    a.add ({ 468, 54, 436, 115 });          // the signal path
    a.add ({ 22, 206, 244, 18 });           // the input lamps
    a.add ({ 86, 236, 120, 18 });           // the ÷2 links
    a.add ({ 100, 456, 82, 14 });           // the VCA meter
    a.add ({ 666, 400, 36, 34 });           // the gate lamp
    a.add ({ 456, 516, 222, 16 });          // the follower meter
    a.add ({ 726, 518, 174, 16 });          // the CV meter
    a.add ({ 64, 574, 660, 20 });           // the LFOs' lamps, the Envelope's and the 1V/Oct meters (one strip)
    return a;
}

// Where a knob's value is drawn (redrawn only when it changes, or its knob is dimmed or lit).
juce::Rectangle<int> HashigoPanel::valueArea (const KnobInfo& k)
{
    const float y = k.r > 20.0f ? k.y + k.r + 33.0f : k.y + k.r + 27.0f;
    return juce::Rectangle<float> (k.x - k.room * 0.5f - 3.0f, y - 11.0f, k.room + 6.0f, 15.0f).getSmallestIntegerContainer();
}

juce::Rectangle<int> HashigoPanel::presetArea()
{
    return { 750, 622, 150, 32 };
}

juce::String HashigoPanel::valueText (const char* idc) const
{
    using namespace HlParams;
    const juce::String id (idc);
    const auto& s = shown;
    if (id == in1Level) return mixLevelText (s.in1Level);
    if (id == in2Level) return mixLevelText (s.in2Level);
    if (id == in3Level) return mixLevelText (s.in3Level);
    if (id == cutoff) return cutoffText (s.cutoff);
    if (id == resonance) return resonanceText (s.resonance);
    if (id == fine) return fineText (s.fine);
    if (id == keys) return percentText (s.keys);
    if (id == fmAmount) return percentText (s.fmAmount);
    if (id == level) return levelText (s.level);
    if (id == mix) return percentText (s.mix);
    if (id == bias) return biasText (s.bias);
    if (id == decay) return decayText (s.decay);
    if (id == sweep) return sweepText (s.sweep);
    if (id == followAttack) return msText (hl::followAttackMs (s.followAttack));
    if (id == followRelease) return msText (hl::followReleaseMs (s.followRelease));
    if (id == threshold) return thresholdText (s.threshold);
    if (id == cvAmount) return signedPercentText (s.cvAmount);
    if (id == lfo1Rate) return lfoRateText (s.lfoRate[0], s.lfoSync[0]);
    if (id == lfo2Rate) return lfoRateText (s.lfoRate[1], s.lfoSync[1]);
    if (id == envAttack) return msText (hl::envAttackMs (s.envAttack));
    if (id == envDecay) return msText (hl::envTimeMs (s.envDecay));
    if (id == envSustain) return percentText (s.envSustain);
    if (id == envRelease) return msText (hl::envTimeMs (s.envRelease));
    if (id == octDepth) return octDepthText (s.octDepth);
    return {};
}

void HashigoPanel::timerCallback()
{
    shown = proc.readParams();
    const auto& eng = proc.getEngine();
    for (int k = 0; k < 3; ++k) meterIn[k] = std::max (eng.inPeak (k), meterIn[k] * 0.85f);
    for (int s = 0; s < 2; ++s) meterOut[s] = std::max (eng.outPeak (s), meterOut[s] * 0.85f);
    const int sc = eng.strikeCount();
    if (sc != lastStrikes) { lastStrikes = sc; strikeFrames = 4; }
    else if (strikeFrames > 0) --strikeFrames;

    // the mode dims the other mode's sections, in the fixed artwork too (and the follower's lights up in tràigh mode while
    // it drives the 1V/Oct input)
    const auto use = modUse (shown);
    const int key = shown.mode * 2 + (use.followerInTraigh ? 1 : 0);
    if (key != shownMode)
    {
        shownMode = key;
        backdrop.repaint();
    }

    // Controls that do nothing at the moment are dimmed.
    using namespace HlParams;
    const bool aradh = shown.mode == hl::ModeAradh;
    const bool anyTarget = shown.cvVca || shown.cvCutoff || shown.cvRes || shown.cvDecay;
    const bool strikeGate = shown.strikeBy == hl::StrikeGate || shown.strikeBy == hl::StrikeNotesOrGate;
    const bool strikeNotes = shown.strikeBy == hl::StrikeNotes || shown.strikeBy == hl::StrikeNotesOrGate;
    const bool normal = shown.cvSource == hl::CvNormal;
    const bool gateUsed = (normal && shown.toCv == hl::ToCvGate && anyTarget) || strikeGate;
    const bool fmLive = shown.fmSource != hl::FmOff;
    for (auto* c : getChildren())
    {
        if (c == &backdrop) continue;
        const auto id = c->getComponentID();
        bool off = false;
        if (isAradhOnly (id)) off = ! aradh && ! (use.followerInTraigh && isFollowerKnob (id));
        else if (isTraighOnly (id)) off = aradh;
        if (! off)
        {
            if (id == in2Source) off = shown.in2Level <= 0.0f;
            else if (id == in3Source) off = shown.in3Level <= 0.0f;
            else if (id == fmAmount) off = ! fmLive;
            else if (id == pitchKey) off = shown.scale == 0;
            else if (id == velocity) off = ! strikeNotes;
            else if (isFollowerKnob (id)) off = ! use.follower;
            else if (id == threshold) off = ! gateUsed;
            else if (id == toCv) off = ! normal;
            else if (id == cvAmount) off = ! anyTarget;
            else if (id == lfo1Rate || id == lfo1Shape || id == lfo1Sync) off = ! use.lfo[0];
            else if (id == lfo2Rate || id == lfo2Shape || id == lfo2Sync) off = ! use.lfo[1];
            else if (id == envAttack || id == envDecay || id == envSustain || id == envRelease) off = ! use.env;
            else if (id == octDepth) off = shown.octSource == hl::OctOff;
        }
        dim (c, off);
    }
    if (strikeButton != nullptr) strikeButton->setLit (aradh && (eng.strikeNow() > 0.05f || strikeFrames > 0));

    // the preset chosen (also from Logic's own preset menu)
    if (presetMenu != nullptr && presetMenu->getSelectedId() != proc.getCurrentProgram() + 1)
        presetMenu->setSelectedId (proc.getCurrentProgram() + 1, juce::dontSendNotification);

    // Knob values and the preset's lines change only when a control does: redrawn then, not 30 times a second.
    const auto& info = knobInfo();
    if (shownValues.size() != (int) info.size()) { shownValues.clearQuick(); for (size_t i = 0; i < info.size(); ++i) shownValues.add ({}); }
    for (size_t i = 0; i < info.size(); ++i)
    {
        auto* c = findChildById (info[i].id);
        const juce::String t = valueText (info[i].id) + ((c != nullptr && ! c->isEnabled()) ? "|dim" : "");
        if (t != shownValues[(int) i]) { shownValues.set ((int) i, t); repaint (valueArea (info[i])); }
    }
    if (proc.getCurrentProgram() != shownPreset) { shownPreset = proc.getCurrentProgram(); repaint (presetArea()); }

    for (const auto& r : liveAreas()) repaint (r);
}

juce::Component* HashigoPanel::findChildById (const char* id) const
{
    for (auto* ch : getChildren()) if (ch->getComponentID() == id) return ch;
    return nullptr;
}

// ------------------------------------------------------------------------------------------------ fixed artwork

void HashigoPanel::paintBackdrop (juce::Graphics& g)
{
    const bool aradh = shownMode / 2 == hl::ModeAradh;
    const bool followerLit = aradh || (shownMode % 2) == 1;      // tràigh mode with the follower on the 1V/Oct input
    g.setColour (panel());
    g.fillRoundedRectangle (getLocalBounds().toFloat(), 12.0f);

    // Header
    textIn (g, "HASHIGO LPF", titleFont(), 460.0f, titleBaseline, goldText(), juce::Justification::centred);
    g.setColour (gold());
    g.fillRect (200.0f, 24.6f, ornamentLeftEnd - 200.0f, 0.8f);
    g.fillRect (ornamentRightStart, 24.6f, 716.0f - ornamentRightStart, 0.8f);
    g.fillEllipse (198.2f, 23.2f, 3.6f, 3.6f);
    g.fillEllipse (714.2f, 23.2f, 3.6f, 3.6f);
    textAt (g, "PARTICLEDOTS", 22.0f, 29.0f, muted(), 11.0f, juce::Justification::centredLeft, false, 2.5f);

    // Section frames, each with its title set into the top line. The other mode's sections are dimmed.
    frame (g, 14.5f, 52.5f, 440, 118, u8 ("RESPONSE  \xc2\xb7  LIVE"), true);
    frame (g, 466.5f, 52.5f, 439, 118, u8 ("PATH  \xc2\xb7  LIVE"), true);
    frame (g, 14.5f, 186.5f, 262, 170, "MIXER", false);
    frame (g, 288.5f, 186.5f, 330, 170, "FILTER", false);
    frame (g, 630.5f, 186.5f, 104, 170, "FM", false);
    frame (g, 746.5f, 186.5f, 159, 170, "OUTPUT", false);
    if (! aradh) g.beginTransparencyLayer (dimAlpha);
    frame (g, 14.5f, 372.5f, 170, 170, "VCA", false);
    frame (g, 196.5f, 372.5f, 236, 170, "STRIKE", false);
    frame (g, 718.5f, 372.5f, 187, 170, "CV", false);
    if (! aradh) g.endTransparencyLayer();
    if (! followerLit) g.beginTransparencyLayer (dimAlpha);
    frame (g, 444.5f, 372.5f, 262, 170, u8 ("FOLLOWER  \xc2\xb7  GATE"), false);
    if (! followerLit) g.endTransparencyLayer();
    frame (g, 14.5f, 558.5f, 716, 150, "MODULATION", false);
    frame (g, 742.5f, 558.5f, 163, 150, "PRESETS", false);

    // The response strip: its box, the frequency grid and labels, the 0 dB line
    g.setColour (gold().withAlpha (0.6f));
    g.drawRoundedRectangle (kStripX0 - 3.5f, kStripY0 - 3.5f, kStripX1 - kStripX0 + 7.0f, kStripY1 - kStripY0 + 7.0f, 5.0f, 0.6f);
    struct Mark { float hz; const char* t; };
    for (const Mark m : { Mark { 20, "20" }, Mark { 100, "100" }, Mark { 1000, "1k" }, Mark { 10000, "10k" }, Mark { 20000, "20k" } })
    {
        const float x = stripX (m.hz);
        g.setColour (faint().withAlpha (0.6f));
        g.fillRect (x - 0.25f, kStripY0, 0.5f, kStripY1 - kStripY0);
        textAt (g, m.t, juce::jlimit (kStripX0 + 8.0f, kStripX1 - 10.0f, x), 162.0f, muted(), 10.0f, juce::Justification::centred, false, 1.0f);
    }
    {
        juce::Path zero;
        zero.startNewSubPath (kStripX0, stripY (0.0f));
        zero.lineTo (kStripX1, stripY (0.0f));
        juce::Path d;
        const float dash[2] = { 1.0f, 3.0f };
        juce::PathStrokeType (0.5f).createDashedStroke (d, zero, dash, 2);
        g.setColour (faint());
        g.fillPath (d);
    }

    // Knob arcs (7:30 round to 4:30) with a dot at each end (and the centre for the bipolar ones), and their labels
    for (const auto& k : knobInfo())
    {
        const juce::String id (k.id);
        const bool dimmed = (isAradhOnly (id) && ! aradh && ! (followerLit && isFollowerKnob (id))) || (isTraighOnly (id) && aradh);
        if (dimmed) g.beginTransparencyLayer (dimAlpha);
        juce::Path arc;
        arc.addCentredArc (k.x, k.y, k.r, k.r, 0.0f, juce::degreesToRadians (-135.0f), juce::degreesToRadians (135.0f), true);
        g.setColour (gold());
        g.strokePath (arc, juce::PathStrokeType (0.9f));
        const float d = k.r * 0.70710678f;
        g.fillEllipse (k.x - d - 1.8f, k.y + d - 1.8f, 3.6f, 3.6f);
        g.fillEllipse (k.x + d - 1.8f, k.y + d - 1.8f, 3.6f, 3.6f);
        if (k.bipolar) g.fillEllipse (k.x - 1.5f, k.y - k.r - 1.5f, 3.0f, 3.0f);
        if (k.r > 20.0f) textIn (g, k.label, capsFont(), k.x, k.y + k.r + 19.0f, text(), juce::Justification::centred);
        else             textIn (g, k.label, smallCaps(), k.x, k.y + k.r + 14.0f, text(), juce::Justification::centred);
        if (dimmed) g.endTransparencyLayer();
    }

    // Static texts
    textAt (g, u8 ("CENTRE = UNITY  \xc2\xb7  ABOVE = DRIVE"), 145.0f, 346.0f, muted(), 8.5f, juce::Justification::centred, false, 0.8f);
    if (aradh) g.beginTransparencyLayer (dimAlpha);
    textAt (g, "LINEAR", 682.0f, 346.0f, muted(), 8.5f, juce::Justification::centred, false, 0.8f);
    if (aradh) g.endTransparencyLayer();
    textAt (g, "QUALITY", 857.0f, 346.0f, muted(), 8.5f, juce::Justification::centred, false, 0.8f);
    if (! aradh) g.beginTransparencyLayer (dimAlpha);
    textIn (g, "ROUTE", rowFont(), 137.0f, 402.0f, goldText(), juce::Justification::centred);
    textIn (g, "GAIN", rowFont(), 137.0f, 452.0f, goldText(), juce::Justification::centred);
    textAt (g, u8 ("\xe2\x88\x92" "36"), 104.0f, 482.0f, muted(), 8.5f, juce::Justification::centredLeft, false, 0.0f);
    textAt (g, "+18", 176.0f, 482.0f, muted(), 8.5f, juce::Justification::centredRight, false, 0.0f);
    textIn (g, "TO CV", rowFont(), 630.0f, 478.0f, goldText(), juce::Justification::centred);
    textAt (g, "LEVEL", 690.0f, 527.0f, muted(), 8.5f, juce::Justification::centred, false, 0.6f);
    textAt (g, "GATE", 684.0f, 431.0f, muted(), 9.5f, juce::Justification::centred, false, 1.3f);
    textIn (g, "TARGETS", rowFont(), 850.0f, 397.0f, goldText(), juce::Justification::centred);
    textIn (g, "STRIKE", smallCaps(), 390.0f, 446.0f, text(), juce::Justification::centred);
    if (! aradh) g.endTransparencyLayer();
    if (! followerLit) g.beginTransparencyLayer (dimAlpha);
    textIn (g, "SOURCE", rowFont(), 509.0f, 478.0f, goldText(), juce::Justification::centred);
    if (! followerLit) g.endTransparencyLayer();

    // Modulation: the group titles, dividers and a note
    textIn (g, "LFO 1", rowFont(), 30.0f, 586.0f, goldText(), juce::Justification::centredLeft);
    textIn (g, "LFO 2", rowFont(), 200.0f, 586.0f, goldText(), juce::Justification::centredLeft);
    textIn (g, "ENVELOPE", rowFont(), 372.0f, 586.0f, goldText(), juce::Justification::centredLeft);
    textIn (g, "1V/OCT", rowFont(), 574.0f, 586.0f, goldText(), juce::Justification::centredLeft);
    g.setColour (faint());
    for (float x : { 188.0f, 358.0f, 558.0f }) g.fillRect (x - 0.3f, 576.0f, 0.6f, 114.0f);
    textAt (g, "LFO 1, LFO 2 AND ENVELOPE ALSO IN THE FM, STRIKE BY AND CV MENUS", 372.0f, 700.0f, muted(), 8.5f, juce::Justification::centred, false, 0.8f);
    // the 1V/Oct meter's scale
    textAt (g, u8 ("\xe2\x88\x92" "4"), 622.0f, 597.0f, muted(), 8.0f, juce::Justification::centredLeft, false, 0.0f);
    textAt (g, "+4", 718.0f, 597.0f, muted(), 8.0f, juce::Justification::centredRight, false, 0.0f);
    // Presets: what a preset leaves alone
    textAt (g, u8 ("KEEPS SNAP \xc2\xb7 SCALE"), 824.0f, 666.0f, muted(), 8.5f, juce::Justification::centred, false, 0.8f);
    textAt (g, u8 ("KEY \xc2\xb7 QUALITY"), 824.0f, 680.0f, muted(), 8.5f, juce::Justification::centred, false, 0.8f);
}

// ------------------------------------------------------------------------------------------------ live drawing

void HashigoPanel::paintStrip (juce::Graphics& g)
{
    const auto& eng = proc.getEngine();
    const bool aradh = shown.mode == hl::ModeAradh;
    const double fc = juce::jlimit (5.0, 30000.0, (double) eng.cutoffNow());
    const double kNow = (double) eng.kNow();
    const double k = std::min (3.97, kNow);
    const double cg = aradh ? (double) hl::gainComp ((float) kNow) : 1.0;
    juce::Path p;
    const int n = 220;
    for (int i = 0; i < n; ++i)
    {
        const double f = 20.0 * std::pow (1000.0, (double) i / (n - 1));
        const std::complex<double> s (1.0, f / fc);                // 1 + j f / fc
        const auto h = cg / (s * s * s * s + k);
        const float y = stripY ((float) (20.0 * std::log10 (std::max (1.0e-9, std::abs (h)))));
        const float x = stripX ((float) f);
        if (i == 0) p.startNewSubPath (x, y); else p.lineTo (x, y);
    }
    g.saveState();
    g.reduceClipRegion (juce::Rectangle<int> ((int) kStripX0, (int) kStripY0 - 2, (int) (kStripX1 - kStripX0), (int) (kStripY1 - kStripY0) + 4));
    g.setColour (text().withAlpha (0.9f));
    g.strokePath (p, juce::PathStrokeType (1.3f));
    g.restoreState();

    // the cutoff's marker and value, the self-oscillation lamp, the peak's height
    const float x = stripX ((float) juce::jlimit (20.0, 20000.0, fc));
    {
        juce::Path m;
        m.startNewSubPath (x, kStripY0);
        m.lineTo (x, kStripY1);
        juce::Path d;
        const float dash[2] = { 2.0f, 2.0f };
        juce::PathStrokeType (0.7f).createDashedStroke (d, m, dash, 2);
        g.setColour (text().withAlpha (0.7f));
        g.fillPath (d);
    }
    char buf[32];
    hl::formatHz ((float) fc, buf, (int) sizeof (buf));
    const juce::String hzText (buf);
    const float tw = widthOf (hzText, font (9.5f, false, 0.6f));
    const bool left = x + 5.0f + tw > kStripX1 - 4.0f;
    textAt (g, hzText, left ? x - 5.0f : x + 5.0f, kStripY1 - 6.0f, muted(), 9.5f, left ? juce::Justification::centredRight : juce::Justification::centredLeft, false, 0.6f);
    const bool osc = kNow >= (double) hl::kKOsc;
    drawLamp (g, kStripX0 + 10.0f, kStripY0 + 9.0f, osc, 2.6f);
    textAt (g, "SELF-OSC", kStripX0 + 18.0f, kStripY0 + 12.0f, osc ? text() : muted(), 9.0f, juce::Justification::centredLeft, false, 0.8f);
    juce::String pk = osc ? juce::String ("PEAK MAX") : "PEAK +" + juce::String (hl::peakDb ((float) kNow), 1) + " dB";
    if (aradh) pk << "   GAIN COMP";
    textAt (g, pk, kStripX1 - 6.0f, kStripY0 + 12.0f, muted(), 9.0f, juce::Justification::centredRight, false, 0.8f);
}

// The signal path, true connections only (redrawn live: it follows the mode, the routing and the CV targets).
void HashigoPanel::paintPath (juce::Graphics& g)
{
    const auto& eng = proc.getEngine();
    const bool aradh = shown.mode == hl::ModeAradh;
    const float y = kPathY;
    // the output lights (3 dB each from -12 dB, the top one at -3 dB)
    {
        const float lv = std::max (meterOut[0], meterOut[1]);
        const float d = 20.0f * std::log10 (std::max (1.0e-6f, lv));
        const float th[5] = { -3.0f, -6.0f, -9.0f, -12.0f, -24.0f };
        for (int i = 0; i < 5; ++i) drawLamp (g, kOutX + 12.0f, y - 16.0f + 8.0f * (float) i, d > th[i], 2.2f);
        textAt (g, "OUT", kOutX + 12.0f, 80.0f, muted(), 9.0f, juce::Justification::centred, false, 1.0f);
    }

    if (! aradh)
    {
        // inputs 1, 2, 3 (lamps following their levels), the ÷2 links, the mixer, the ladder, Level, out
        const float ys[3] = { 82.0f, 112.0f, 142.0f };
        for (int i = 0; i < 3; ++i)
        {
            textAt (g, juce::String (i + 1), 484.0f, ys[i] + 3.5f, muted(), 9.5f, juce::Justification::centredRight, false, 0.6f);
            levelLamp (g, 494.0f, ys[i], meterIn[i]);
        }
        if (shown.in2Source == hl::InSub) { dashed (g, 494.0f, 86.0f, 494.0f, 108.0f, gold()); textIn (g, u8 ("\xc3\xb7" "2"), pathFont(), 506.0f, 99.0f, goldText(), juce::Justification::centredLeft); }
        if (shown.in3Source == hl::InSub) { dashed (g, 494.0f, 116.0f, 494.0f, 138.0f, gold()); textIn (g, u8 ("\xc3\xb7" "2"), pathFont(), 506.0f, 129.0f, goldText(), juce::Justification::centredLeft); }
        {
            juce::Path p;
            p.startNewSubPath (498.0f, 82.0f); p.lineTo (528.0f, 82.0f); p.lineTo (542.0f, 106.0f);
            p.startNewSubPath (498.0f, 112.0f); p.lineTo (539.5f, 112.0f);
            p.startNewSubPath (498.0f, 142.0f); p.lineTo (528.0f, 142.0f); p.lineTo (542.0f, 118.0f);
            stroke (g, p);
        }
        circleNode (g, 548.0f, y, 8.5f);
        textAt (g, "+", 548.0f, y + 4.0f, text(), 12.0f, juce::Justification::centred, false, 0.0f);
        textIn (g, "MIXER", pathFont(), 560.0f, 140.0f, muted(), juce::Justification::centredLeft);
        line (g, 556.5f, y, 610.0f, y);
        box (g, 610.0f, 712.0f, u8 ("LADDER \xc2\xb7 24 dB"));
        char buf[32];
        hl::formatHz (eng.cutoffNow(), buf, (int) sizeof (buf));
        textIn (g, buf, pathFont(), 661.0f, 141.0f, muted(), juce::Justification::centred);
        const bool fm = shown.fmSource != hl::FmOff;
        if (fm) { textIn (g, "FM", pathFont(), 630.0f, 72.0f, muted(), juce::Justification::centred); line (g, 630.0f, 76.0f, 630.0f, y - 14.0f); }
        const auto nl = notesLabel (shown);
        if (nl.isNotEmpty()) { textIn (g, nl, pathFont(), 688.0f, 72.0f, muted(), juce::Justification::centred); line (g, 688.0f, 76.0f, 688.0f, y - 14.0f); }
        line (g, 712.0f, y, 776.0f, y);
        circleNode (g, 784.0f, y);
        textIn (g, "LEVEL", pathFont(), 784.0f, 136.0f, muted(), juce::Justification::centred);
        line (g, 792.0f, y, kOutX, y);
        return;
    }

    // àradh: In -> [VCA Pre] -> ladder -> [VCA Post] -> Level -> out; Strike into the ladder and the VCA; the follower,
    // its gate and the CV
    const bool pre = shown.vcaRoute == hl::RoutePre;
    const float vca0 = pre ? 520.0f : 728.0f, vca1 = vca0 + 80.0f;
    const float lad0 = pre ? 640.0f : 600.0f, lad1 = lad0 + 90.0f;
    const float vcaX = (vca0 + vca1) * 0.5f, ladX = (lad0 + lad1) * 0.5f;
    textAt (g, "IN", 484.0f, y + 3.5f, muted(), 9.5f, juce::Justification::centredRight, false, 0.6f);
    levelLamp (g, 494.0f, y, meterIn[0]);
    const float firstStart = 498.0f, firstEnd = pre ? vca0 : lad0;
    line (g, firstStart, y, firstEnd, y);
    if (pre) line (g, vca1, y, lad0, y); else line (g, lad1, y, vca0, y);
    const float lastEnd = pre ? lad1 : vca1;
    line (g, lastEnd, y, 822.0f, y);
    circleNode (g, 830.0f, y);
    textIn (g, "LEVEL", pathFont(), 830.0f, 94.0f, muted(), juce::Justification::centred);
    line (g, 838.0f, y, kOutX, y);

    // Strike: one source, the cutoff and the VCA together
    const float strikeX = (ladX + vcaX) * 0.5f;
    textIn (g, "STRIKE", pathFont(), strikeX, 70.0f, muted(), juce::Justification::centred);
    line (g, strikeX, 74.0f, strikeX, 82.0f);
    {
        juce::Path p;
        const float a = std::min (ladX + 15.0f, vcaX), b = std::max (ladX + 15.0f, vcaX);
        p.startNewSubPath (a, y - 14.0f); p.lineTo (a, 82.0f); p.lineTo (b, 82.0f); p.lineTo (b, y - 14.0f);
        stroke (g, p);
    }
    drawLamp (g, strikeX, 82.0f, eng.strikeNow() > 0.05f, 2.2f);
    if (const auto nl = notesLabel (shown); nl.isNotEmpty())
    {
        const float nx = pre ? lad1 - 14.0f : lad0 + 16.0f;
        textIn (g, nl, pathFont(), nx, 70.0f, muted(), juce::Justification::centred);
        line (g, nx, 76.0f, nx, y - 14.0f);
    }

    // the follower: tapped after the ladder (Post) or before the VCA and ladder (Pre)
    const bool anyTarget = shown.cvVca || shown.cvCutoff || shown.cvRes || shown.cvDecay;
    const bool strikeGate = shown.strikeBy == hl::StrikeGate || shown.strikeBy == hl::StrikeNotesOrGate;
    const bool normal = shown.cvSource == hl::CvNormal;
    const bool followShown = (normal && shown.toCv != hl::ToCvOff && anyTarget) || strikeGate;
    const float tapX = shown.followFrom == hl::FollowPost ? (pre ? lad1 + 14.0f : lad1 + 19.0f) : 512.0f;
    const bool cvShown = anyTarget && (! normal || shown.toCv != hl::ToCvOff);
    const float cvLane = 138.0f;
    if (followShown)
    {
        juce::Path p;
        p.startNewSubPath (tapX, y);
        p.lineTo (tapX, 150.0f);
        p.lineTo (732.0f, 150.0f);
        stroke (g, p);
        drawLamp (g, 738.0f, 150.0f, eng.followDb() > shown.threshold - 12.0f, 2.6f);
        textIn (g, "FOLLOW", font (8.5f, false, 0.6f), 738.0f, 164.0f, muted(), juce::Justification::centred);
        line (g, 744.0f, 150.0f, 790.0f, 150.0f);
        drawLamp (g, 796.0f, 150.0f, eng.gateOn(), 2.6f);
        textIn (g, "GATE", font (8.5f, false, 0.6f), 796.0f, 164.0f, muted(), juce::Justification::centred);
        if (cvShown && normal) line (g, 802.0f, 150.0f, 836.0f, 150.0f);
        if (strikeGate && ! cvShown)
            textIn (g, u8 ("\xe2\x86\x92 STRIKE"), font (8.5f, false, 0.6f), 806.0f, 152.0f, muted(), juce::Justification::centredLeft);
    }
    if (cvShown)
    {
        textIn (g, "CV", pathFont(), 850.0f, 153.0f, muted(), juce::Justification::centred);
        // CV to the VCA and to the ladder (Cutoff or Resonance); the lane hops over the follower's tap
        const bool toVca = shown.cvVca, toLad = shown.cvCutoff || shown.cvRes;
        const float vcaIn = vcaX + 18.0f, ladIn = ladX - 15.0f;
        float far = 866.0f;
        if (toVca) far = std::min (far, vcaIn);
        if (toLad) far = std::min (far, ladIn);
        if (toVca || toLad)
        {
            juce::Path up;
            up.startNewSubPath (860.0f, 150.0f); up.lineTo (866.0f, 150.0f); up.lineTo (866.0f, cvLane);
            stroke (g, up);
            stroke (g, hLine (cvLane, 866.0f, far, { followShown ? tapX : -100.0f }));
            if (toVca) line (g, vcaIn, cvLane, vcaIn, y + 14.0f);
            if (toLad) line (g, ladIn, cvLane, ladIn, y + 14.0f);
        }
    }

    box (g, lad0, lad1, u8 ("LADDER \xc2\xb7 24 dB"));
    box (g, vca0, vca1, pre ? u8 ("VCA \xc2\xb7 PRE") : u8 ("VCA \xc2\xb7 POST"));
    char buf[32];
    hl::formatHz (eng.cutoffNow(), buf, (int) sizeof (buf));
    textIn (g, buf, pathFont(), lad0, 161.0f, muted(), juce::Justification::centredLeft);
}

void HashigoPanel::paintOverChildren (juce::Graphics& g)
{
    paintStrip (g);
    paintPath (g);
    const auto& eng = proc.getEngine();
    using namespace HlParams;
    const bool aradh = shown.mode == hl::ModeAradh;

    // Values under the knobs (dimmed with their knob)
    for (const auto& k : knobInfo())
    {
        juce::Component* c = nullptr;
        for (auto* ch : getChildren()) if (ch->getComponentID() == k.id) { c = ch; break; }
        const bool dimmed = c != nullptr && ! c->isEnabled();
        const juce::String t = valueText (k.id);
        if (k.r > 20.0f) textAt (g, t, k.x, k.y + k.r + 33.0f, muted().withMultipliedAlpha (dimmed ? dimAlpha : 1.0f), 10.0f, juce::Justification::centred, false, 0.6f);
        else             textAt (g, t, k.x, k.y + k.r + 27.0f, muted().withMultipliedAlpha (dimmed ? dimAlpha : 1.0f), 9.5f, juce::Justification::centred, false, 0.4f);
    }

    // Mixer: the inputs' lamps (brightness follows the level, as on the Signature Edition's faders) and the ÷2 links
    // (dimmed parts are drawn in see-through colours: a transparency layer here would cover every live area at once)
    for (int i = 0; i < 3; ++i)
    {
        const bool heard = i == 0 || ! aradh;
        if (heard) levelLamp (g, kInLampX[i], kInLampY, meterIn[i]);
        else
        {
            g.setColour (muted().withMultipliedAlpha (dimAlpha));
            g.drawEllipse (kInLampX[i] - 2.3f, kInLampY - 2.3f, 4.6f, 4.6f, 0.9f);
        }
    }
    auto link = [&] (float x0, float x1, bool on)
    {
        if (! on) return;
        const float a = aradh ? dimAlpha : 1.0f;
        dashed (g, x0, 250.0f, x1, 250.0f, gold().withMultipliedAlpha (a));
        textIn (g, u8 ("\xc3\xb7" "2"), font (10.5f, false, 0.3f), (x0 + x1) * 0.5f, 245.0f, goldText().withMultipliedAlpha (a), juce::Justification::centred);
    };
    link (90.0f, 117.0f, shown.in2Source == hl::InSub);
    link (173.0f, 200.0f, shown.in3Source == hl::InSub);

    // àradh: the VCA meter, the gate lamp, the follower meter with its threshold, the CV meter
    float da = aradh ? 1.0f : dimAlpha;              // (changed for a moment for the meters that follow other rules)
    auto bar = [&] (float x0, float x1, float yb, float frac, bool centre)
    {
        g.setColour (faint().withMultipliedAlpha (da));
        g.fillRoundedRectangle (x0, yb - 1.5f, x1 - x0, 3.0f, 1.5f);
        g.setColour (text().withAlpha (0.85f * da));
        if (centre)
        {
            const float m = (x0 + x1) * 0.5f, e = m + (x1 - x0) * 0.5f * juce::jlimit (-1.0f, 1.0f, frac);
            g.fillRect (std::min (m, e), yb - 1.5f, std::fabs (e - m), 3.0f);
            g.setColour (gold().withMultipliedAlpha (da));
            g.fillRect (m - 0.4f, yb - 4.0f, 0.8f, 8.0f);
        }
        else g.fillRoundedRectangle (x0, yb - 1.5f, (x1 - x0) * juce::jlimit (0.0f, 1.0f, frac), 3.0f, 1.5f);
    };
    {
        const float vdb = 20.0f * std::log10 (std::max (1.0e-6f, aradh ? eng.vcaNow() : 1.0f));
        bar (104.0f, 174.0f, 464.0f, (vdb + 36.0f) / 54.0f, false);          // -36 .. +18 dB
        if (aradh) drawLamp (g, 684.0f, 410.0f, eng.gateOn(), 3.2f);
        else { g.setColour (muted().withMultipliedAlpha (dimAlpha)); g.drawEllipse (684.0f - 2.9f, 410.0f - 2.9f, 5.8f, 5.8f, 0.9f); }
        const auto use = modUse (shown);
        const bool folLit = aradh || use.followerInTraigh;
        const float fdb = folLit ? eng.followDb() : -120.0f;
        {
            const float keep = da;
            da = folLit ? 1.0f : dimAlpha;
            bar (462.0f, 670.0f, 524.0f, (fdb + 60.0f) / 60.0f, false);      // -60 .. 0 dB
            da = keep;
        }
        const float tx = 462.0f + (670.0f - 462.0f) * (shown.threshold + 60.0f) / 60.0f;
        g.setColour (gold().withMultipliedAlpha (da));
        g.fillRect (tx - 0.55f, 519.0f, 1.1f, 10.0f);
        bar (732.0f, 894.0f, 526.0f, aradh ? eng.cvVolts() / 8.0f : 0.0f, true);   // -8 .. +8 V

        // Modulation: the LFOs' lamps, the Envelope's meter, the 1V/Oct meter (-4 .. +4 octaves)
        modLamp (g, 74.0f, 583.0f, 0.5f + 0.5f * eng.lfoNow (0), use.lfo[0]);
        modLamp (g, 244.0f, 583.0f, 0.5f + 0.5f * eng.lfoNow (1), use.lfo[1]);
        {
            const float keep = da;
            da = use.env ? 1.0f : dimAlpha;
            bar (436.0f, 546.0f, 584.0f, eng.envNow(), false);
            da = shown.octSource != hl::OctOff ? 1.0f : dimAlpha;
            bar (622.0f, 716.0f, 584.0f, shown.octSource != hl::OctOff ? eng.octNow() / hl::kOctModMax : 0.0f, true);
            da = keep;
        }
    }

    // Presets: two lines about the one chosen
    {
        const auto& info = hl::presets::kInfo[juce::jlimit (0, hl::presets::kNumPresets - 1, proc.getCurrentProgram())];
        textAt (g, u8 (info.line1), 824.0f, 634.0f, muted(), 9.5f, juce::Justification::centred, false, 0.4f);
        if (info.line2[0] != 0) textAt (g, u8 (info.line2), 824.0f, 648.0f, muted(), 9.5f, juce::Justification::centred, false, 0.4f);
    }
}

// ================================================================================================ editor

HashigoAudioProcessorEditor::HashigoAudioProcessorEditor (HashigoAudioProcessor& p)
    : juce::AudioProcessorEditor (p), proc (p), panel (p)
{
    addAndMakeVisible (panel);
    panel.setBounds (0, 0, panelW, panelH);
    panel.onZoomChosen = [this] (int z) { applyZoom (z); };
    setResizable (false, false);
    applyZoom (proc.getZoom());
}

void HashigoAudioProcessorEditor::applyZoom (int z)
{
    proc.setZoom (z);
    const float s = HashigoAudioProcessor::kZooms[proc.getZoom()];
    setSize (juce::roundToInt ((float) panelW * s), juce::roundToInt ((float) panelH * s));
}

void HashigoAudioProcessorEditor::paint (juce::Graphics& g)
{
    g.fillAll (window());
}

void HashigoAudioProcessorEditor::resized()
{
    const float s = (float) getWidth() / (float) panelW;
    panel.setTransform (juce::AffineTransform::scale (s));
}
