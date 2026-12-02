#pragma once
#include "PluginProcessor.h"

class VocalForgeEditor : public juce::AudioProcessorEditor
{
public:
    explicit VocalForgeEditor (VocalForgeProcessor&);
    ~VocalForgeEditor() override;

    void paint (juce::Graphics&) override;
    void resized() override;

private:
    using SliderAtt = juce::AudioProcessorValueTreeState::SliderAttachment;
    using ButtonAtt = juce::AudioProcessorValueTreeState::ButtonAttachment;
    using ComboAtt  = juce::AudioProcessorValueTreeState::ComboBoxAttachment;

    struct Knob
    {
        std::unique_ptr<juce::Slider> slider;
        std::unique_ptr<juce::Label>  label;
        std::unique_ptr<SliderAtt>    att;
    };

    struct ModuleUI
    {
        juce::String title;
        juce::Rectangle<int> bounds;
        std::unique_ptr<juce::ToggleButton> on;
        std::vector<Knob> knobs;
        std::unique_ptr<juce::ComboBox> key, scale;
        std::unique_ptr<ButtonAtt> onAtt;
        std::unique_ptr<ComboAtt>  keyAtt, scaleAtt;
    };

    void runTalk();
    void showApiDialog();

    VocalForgeProcessor& proc;
    juce::LookAndFeel_V4 lnf;
    std::vector<ModuleUI> uis;

    juce::TextEditor talkBox;
    juce::TextButton talkButton { "TALK" };
    juce::TextButton apiButton  { "API" };
    juce::Label status;

    JUCE_DECLARE_NON_COPYABLE_WITH_LEAK_DETECTOR (VocalForgeEditor)
};
