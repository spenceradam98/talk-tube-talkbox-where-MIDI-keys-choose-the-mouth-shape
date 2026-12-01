#pragma once

#include <juce_audio_utils/juce_audio_utils.h>
#include "PluginProcessor.h"
#include "Themes.h"

// The mouth: a drawn pair of lips that open, widen and round with the shape, next to the live
// frequency response of the four formant resonators.
class MouthDisplay : public juce::Component
{
public:
    explicit MouthDisplay (TalkTubeProcessor& p) : proc (p) {}
    void setTheme (const Theme* th) { t = th; repaint(); }
    void paint (juce::Graphics&) override;

private:
    void drawLips (juce::Graphics&, juce::Rectangle<float>, const tt::Mouth&);
    void drawResponse (juce::Graphics&, juce::Rectangle<float>, const tt::Mouth&);
    TalkTubeProcessor& proc;
    const Theme* t = nullptr;
};

// The 16-step vowel lane. Click a step to pick its shape, drag up or down to step through shapes,
// right-click (or Alt-click) to make it a tie that holds the previous shape.
class LaneEditor : public juce::Component
{
public:
    explicit LaneEditor (TalkTubeProcessor& p) : proc (p) {}
    void setTheme (const Theme* th) { t = th; repaint(); }
    void paint (juce::Graphics&) override;
    void mouseDown (const juce::MouseEvent&) override;
    void mouseDrag (const juce::MouseEvent&) override;
    void mouseUp (const juce::MouseEvent&) override;

private:
    int stepAt (juce::Point<float>) const;
    juce::Rectangle<float> cell (int step) const;
    void setStep (int step, int value);
    void showStepMenu (int step);
    TalkTubeProcessor& proc;
    const Theme* t = nullptr;
    int dragStep = -1, dragStartValue = 0;
    float dragStartY = 0;
    bool dragged = false;
};

// One octave of keys labelled with the shape each key plays under the current Shape Map.
class KeyMap : public juce::Component
{
public:
    explicit KeyMap (TalkTubeProcessor& p) : proc (p) {}
    void setTheme (const Theme* th) { t = th; repaint(); }
    void paint (juce::Graphics&) override;

private:
    TalkTubeProcessor& proc;
    const Theme* t = nullptr;
};

// All controls live in a fixed-size content component that is scaled to the window size.
class TalkTubeContent : public juce::Component, private juce::Timer
{
public:
    static constexpr int W = 1000, H = 620;

    explicit TalkTubeContent (TalkTubeProcessor&);
    ~TalkTubeContent() override;

    void paint (juce::Graphics&) override;
    void resized() override;

private:
    struct Knob
    {
        int param = 0;
        juce::String label;
        juce::Slider slider;
        std::unique_ptr<juce::AudioProcessorValueTreeState::SliderAttachment> attach;
    };

    Knob* addKnob (int param, const char* label, const char* tip);
    void setupBox (juce::ComboBox&, int param, std::unique_ptr<juce::AudioProcessorValueTreeState::ComboBoxAttachment>&);
    void applyTheme (int index);
    void showPresetMenu();
    void showPatternMenu();
    void savePresetDialog();
    void timerCallback() override;

    void drawPanel (juce::Graphics&, juce::Rectangle<float>, const juce::String& title);
    void drawMeters (juce::Graphics&, juce::Rectangle<float>);
    void drawKnobLabels (juce::Graphics&);

    TalkTubeProcessor& proc;
    TubeLookAndFeel lnf;
    MouthDisplay mouth;
    LaneEditor laneEditor;
    KeyMap keyMap;
    std::vector<std::unique_ptr<Knob>> knobs;

    juce::ComboBox sourceBox, mapBox, lengthBox, themeBox;
    std::unique_ptr<juce::AudioProcessorValueTreeState::ComboBoxAttachment> sourceAttach, mapAttach, lengthAttach;
    juce::ToggleButton closeRelButton, bypassButton;
    std::unique_ptr<juce::AudioProcessorValueTreeState::ButtonAttachment> closeRelAttach, bypassAttach;
    juce::TextButton presetButton, prevButton { "<" }, nextButton { ">" }, saveButton { "SAVE" };
    juce::TextButton patternButton { "PATTERNS" }, clearButton { "CLEAR" };

    juce::Image background;
    juce::Rectangle<float> mouthPanel, mapPanel, lanePanel, bottomPanel, meterArea;
    juce::String shownPreset;
    std::unique_ptr<juce::AlertWindow> saveWindow;

    JUCE_DECLARE_NON_COPYABLE_WITH_LEAK_DETECTOR (TalkTubeContent)
};

class TalkTubeEditor : public juce::AudioProcessorEditor
{
public:
    explicit TalkTubeEditor (TalkTubeProcessor&);
    void resized() override;
    void paint (juce::Graphics& g) override { g.fillAll (juce::Colours::black); }

private:
    TalkTubeProcessor& proc;
    TalkTubeContent content;

    JUCE_DECLARE_NON_COPYABLE_WITH_LEAK_DETECTOR (TalkTubeEditor)
};
