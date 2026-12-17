#pragma once
#include "PluginProcessor.h"

class NamRackEditor : public juce::AudioProcessorEditor, private juce::Timer
{
public:
    explicit NamRackEditor (NamRackProcessor&);
    ~NamRackEditor() override = default;

    void paint (juce::Graphics&) override;
    void resized() override;

private:
    using APVTS = juce::AudioProcessorValueTreeState;

    struct Knob
    {
        juce::Slider slider { juce::Slider::RotaryHorizontalVerticalDrag, juce::Slider::TextBoxBelow };
        juce::Label label;
        std::unique_ptr<APVTS::SliderAttachment> att;
    };
    struct Toggle
    {
        juce::ToggleButton button;
        std::unique_ptr<APVTS::ButtonAttachment> att;
    };

    Knob* makeKnob (const juce::String& id, const juce::String& text);
    Toggle* makeToggle (const juce::String& id, const juce::String& text);
    void timerCallback() override;

    NamRackProcessor& proc;

    juce::TextButton loadBtn { "Cargar .nam" }, clearBtn { "Quitar modelo" };
    juce::Label statusLabel;
    std::unique_ptr<juce::FileChooser> chooser;

    std::vector<std::unique_ptr<Knob>> knobs;
    std::vector<std::unique_ptr<Toggle>> toggles;
    std::vector<Knob*> kIO, kEq, kDelay, kReverb;
    Toggle *tEq = nullptr, *tDelay = nullptr, *tPingPong = nullptr, *tReverb = nullptr;

    juce::Rectangle<int> eqArea, delayArea, reverbArea;
    std::vector<juce::Rectangle<int>> bandRows;

    JUCE_DECLARE_NON_COPYABLE_WITH_LEAK_DETECTOR (NamRackEditor)
};
