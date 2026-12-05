// The Hashigo LPF panel. Laid out at 920 x 724 units like the approved draft (2026-12-04, the gold "sections" look of
// Anamnesis 0.3.1) and scaled to the window by the Zoom menu (75% to 200%, proportions locked, saved with the project).
//
// Drawing is split in two so the panel stays light to draw (as in Anamnesis 0.3.1 and MODUQUAD):
//   - the fixed artwork (frames, titles, labels, knob arcs, the static texts) is a child component drawn once into a
//     stored picture (drawn again only when the window opens, the zoom changes or the mode is switched, since each mode
//     dims the other's sections, or when the follower starts or stops driving the 1V/Oct input in tràigh mode);
//   - 30 times a second only the live areas are redrawn: the response strip, the signal path, the input lamps, the ÷2
//     links, the VCA, follower and CV meters, the gate lamp, the LFOs' lamps, the Envelope's and the 1V/Oct meters;
//   - a knob's value text, and the preset's two lines, only when they change (0.2.0). Nothing is drawn while the window
//     is closed.

#pragma once

#include "PluginProcessor.h"
#include "Controls.h"

class HashigoPanel : public juce::Component, private juce::Timer
{
public:
    explicit HashigoPanel (HashigoAudioProcessor&);
    ~HashigoPanel() override;

    void paintOverChildren (juce::Graphics&) override;

    std::function<void (int)> onZoomChosen;
    HlMenu& getZoomMenu() { return *zoomMenu; }
    HlButton& getStrikeButton() { return *strikeButton; }
    // For the check program: the fixed artwork layer, the areas redrawn 30 times a second (panel units), the menus,
    // the knobs and their value texts' room.
    juce::Component& getBackdrop() { return backdrop; }
    static juce::Array<juce::Rectangle<int>> liveAreas();
    static juce::Rectangle<int> presetArea();
    std::vector<HlMenu*> getMenus();
    struct KnobInfo { const char* id; float x, y, r; const char* label; bool bipolar; float room; };
    static const std::vector<KnobInfo>& knobInfo();
    static juce::Rectangle<int> valueArea (const KnobInfo&);   // where its value is drawn
    void refresh() { timerCallback(); }

private:
    struct Backdrop : public juce::Component
    {
        explicit Backdrop (HashigoPanel& p) : owner (p) {}
        void paint (juce::Graphics& g) override { owner.paintBackdrop (g); }
        HashigoPanel& owner;
    };

    void timerCallback() override;
    HlKnob& knob (const KnobInfo&);
    HlSegments& segs (const char* id, juce::StringArray labels, juce::Rectangle<int> r, HlSegments::Kind kind);
    HlMenu& menuFor (const char* id, const juce::String& prefix, juce::StringArray shortNames, juce::Rectangle<int> r, bool compact = false);
    void paintBackdrop (juce::Graphics&);
    void paintStrip (juce::Graphics&);
    void paintPath (juce::Graphics&);
    void dim (juce::Component*, bool dimmed);
    juce::Component* findChildById (const char* id) const;
    juce::String valueText (const char* id) const;

    HashigoAudioProcessor& proc;
    HlLookAndFeel lnf;
    Backdrop backdrop { *this };
    std::vector<std::unique_ptr<HlKnob>> knobs;
    std::vector<std::unique_ptr<HlSegments>> segments;
    std::vector<std::unique_ptr<HlMenu>> menus;
    std::unique_ptr<HlButton> strikeButton;
    HlMenu* zoomMenu = nullptr;
    HlMenu* presetMenu = nullptr;

    // the live state shown (updated 30 times a second)
    hl::Params shown;
    int shownMode = -1;                     // the mode x 2, + 1 while the follower drives 1V/Oct in tràigh mode
    float meterIn[3] = {}, meterOut[2] = {};
    int lastStrikes = 0, strikeFrames = 0;
    juce::StringArray shownValues;          // each knob's value text as last drawn (+ whether dimmed)
    int shownPreset = -1;
};

class HashigoAudioProcessorEditor : public juce::AudioProcessorEditor
{
public:
    explicit HashigoAudioProcessorEditor (HashigoAudioProcessor&);
    void paint (juce::Graphics&) override;
    void resized() override;
    HashigoPanel& getPanel() { return panel; }
    void applyZoom (int zoomIndex);

private:
    HashigoAudioProcessor& proc;
    HashigoPanel panel;
    JUCE_DECLARE_NON_COPYABLE_WITH_LEAK_DETECTOR (HashigoAudioProcessorEditor)
};
