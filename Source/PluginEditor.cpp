#include "PluginEditor.h"
#include "TalkEngine.h"
#include "GeminiClient.h"

namespace
{
const juce::Colour accent  { 0xffff9f43 };
const juce::Colour bgColor { 0xff14161c };
const juce::Colour panel   { 0xff1f232d };
}

VocalForgeEditor::VocalForgeEditor (VocalForgeProcessor& p)
    : AudioProcessorEditor (&p), proc (p)
{
    setLookAndFeel (&lnf);
    lnf.setColour (juce::Slider::rotarySliderFillColourId,    accent);
    lnf.setColour (juce::Slider::rotarySliderOutlineColourId, juce::Colour (0xff39404f));
    lnf.setColour (juce::Slider::thumbColourId,               juce::Colours::white);
    lnf.setColour (juce::Slider::textBoxTextColourId,         juce::Colours::white);
    lnf.setColour (juce::Slider::textBoxOutlineColourId,      juce::Colours::transparentBlack);
    lnf.setColour (juce::ToggleButton::tickColourId,          accent);
    lnf.setColour (juce::ToggleButton::textColourId,          juce::Colours::lightgrey);
    lnf.setColour (juce::TextButton::buttonColourId,          accent);
    lnf.setColour (juce::TextButton::textColourOffId,         juce::Colours::black);

    uis.reserve (VF::modules().size());
    for (auto& m : VF::modules())
    {
        uis.emplace_back();
        auto& u = uis.back();
        u.title = m.title;

        u.on = std::make_unique<juce::ToggleButton> ("On");
        addAndMakeVisible (*u.on);
        u.onAtt = std::make_unique<ButtonAtt> (proc.apvts, m.onId, *u.on);

        for (auto& prm : m.params)
        {
            Knob k;
            k.slider = std::make_unique<juce::Slider> (juce::Slider::RotaryHorizontalVerticalDrag,
                                                       juce::Slider::TextBoxBelow);
            k.slider->setTextBoxStyle (juce::Slider::TextBoxBelow, false, 64, 16);
            k.slider->setTextValueSuffix (prm.unit);
            addAndMakeVisible (*k.slider);

            k.label = std::make_unique<juce::Label> (juce::String(), prm.name);
            k.label->setJustificationType (juce::Justification::centred);
            k.label->setFont (juce::FontOptions (12.f));
            k.label->setColour (juce::Label::textColourId, juce::Colours::grey);
            addAndMakeVisible (*k.label);

            k.att = std::make_unique<SliderAtt> (proc.apvts, prm.id, *k.slider);
            u.knobs.push_back (std::move (k));
        }

        if (juce::String (m.title) == "TUNE")
        {
            u.key   = std::make_unique<juce::ComboBox>();
            u.scale = std::make_unique<juce::ComboBox>();
            u.key->addItemList   (VF::keyNames(),   1);
            u.scale->addItemList (VF::scaleNames(), 1);
            addAndMakeVisible (*u.key);
            addAndMakeVisible (*u.scale);
            u.keyAtt   = std::make_unique<ComboAtt> (proc.apvts, "tune_key",   *u.key);
            u.scaleAtt = std::make_unique<ComboAtt> (proc.apvts, "tune_scale", *u.scale);
        }
    }

    talkBox.setMultiLine (false);
    talkBox.setTextToShowWhenEmpty ("Describe the sound: warm, bright, wide, dreamy, aggressive, autotune...",
                                    juce::Colours::grey);
    talkBox.setColour (juce::TextEditor::backgroundColourId, panel);
    talkBox.setColour (juce::TextEditor::textColourId,       juce::Colours::white);
    talkBox.setColour (juce::TextEditor::outlineColourId,    juce::Colour (0xff39404f));
    talkBox.onReturnKey = [this] { runTalk(); };
    addAndMakeVisible (talkBox);

    talkButton.onClick = [this] { runTalk(); };
    addAndMakeVisible (talkButton);

    apiButton.onClick = [this] { showApiDialog(); };
    apiButton.setColour (juce::TextButton::buttonColourId, panel);
    apiButton.setColour (juce::TextButton::textColourOffId, juce::Colours::lightgrey);
    addAndMakeVisible (apiButton);

    status.setColour (juce::Label::textColourId, accent);
    status.setFont (juce::FontOptions (13.f));
    addAndMakeVisible (status);

    setSize (1020, 760);
}

VocalForgeEditor::~VocalForgeEditor()
{
    setLookAndFeel (nullptr);
}

void VocalForgeEditor::runTalk()
{
    const auto text = talkBox.getText().trim();
    if (text.isEmpty()) return;

    const auto key   = VF::AiSettings::load ("gemini_key", "");
    const auto model = VF::AiSettings::load ("gemini_model", VF::defaultModel);

    if (key.isEmpty())
    {
        status.setText (VF::applyTalk (proc.apvts, text)
                        + "   (offline rules. Add a Gemini key with the API button for real AI)",
                        juce::dontSendNotification);
        return;
    }

    if (proc.gemini.isBusy()) return;

    talkButton.setEnabled (false);
    status.setText ("Asking Gemini...", juce::dontSendNotification);

    juce::WeakReference<VocalForgeProcessor> weakProc (&proc);
    juce::Component::SafePointer<VocalForgeEditor> self (this);

    proc.gemini.ask (key, model, text, [weakProc, self, text] (VF::GeminiClient::Result r)
    {
        if (weakProc == nullptr) return;

        juce::String msg;
        if (r.ok) msg = "AI: " + VF::applyAi (weakProc->apvts, r.json);
        else      msg = r.error + ". Used offline rules: " + VF::applyTalk (weakProc->apvts, text);

        if (self != nullptr)
        {
            self->status.setText (msg, juce::dontSendNotification);
            self->talkButton.setEnabled (true);
        }
    });
}

void VocalForgeEditor::showApiDialog()
{
    auto* w = new juce::AlertWindow ("Gemini API",
        "Paste a free API key from Google AI Studio (aistudio.google.com). "
        "It is stored only on this computer, not inside your FL Studio project.",
        juce::MessageBoxIconType::NoIcon, this);

    w->addTextEditor ("key",   VF::AiSettings::load ("gemini_key", ""), "API key:", true);
    w->addTextEditor ("model", VF::AiSettings::load ("gemini_model", VF::defaultModel), "Model name:");
    w->addButton ("Save",   1, juce::KeyPress (juce::KeyPress::returnKey));
    w->addButton ("Cancel", 0, juce::KeyPress (juce::KeyPress::escapeKey));

    w->enterModalState (true, juce::ModalCallbackFunction::create ([w] (int result)
    {
        if (result == 1)
        {
            VF::AiSettings::save ("gemini_key",   w->getTextEditorContents ("key"));
            VF::AiSettings::save ("gemini_model", w->getTextEditorContents ("model"));
        }
    }), true);
}

void VocalForgeEditor::paint (juce::Graphics& g)
{
    g.fillAll (bgColor);
    for (auto& u : uis)
    {
        g.setColour (panel);
        g.fillRoundedRectangle (u.bounds.toFloat(), 8.f);
        g.setColour (accent);
        g.setFont (juce::FontOptions (15.f, juce::Font::bold));
        g.drawText (u.title, u.bounds.getX() + 14, u.bounds.getY() + 8, 160, 24,
                    juce::Justification::centredLeft);
    }
}

void VocalForgeEditor::resized()
{
    auto area = getLocalBounds();
    auto bottom = area.removeFromBottom (84).reduced (12, 8);

    status.setBounds (bottom.removeFromTop (24));
    talkButton.setBounds (bottom.removeFromRight (90).reduced (0, 2));
    bottom.removeFromRight (8);
    apiButton.setBounds (bottom.removeFromRight (64).reduced (0, 2));
    bottom.removeFromRight (8);
    talkBox.setBounds (bottom.reduced (0, 2));

    const int cols = 3, rows = 4;
    const int cw = area.getWidth() / cols, ch = area.getHeight() / rows;

    for (size_t i = 0; i < uis.size(); ++i)
    {
        auto& u = uis[i];
        const int col = (int) i % cols, row = (int) i / cols;
        u.bounds = juce::Rectangle<int> (area.getX() + col * cw, area.getY() + row * ch, cw, ch).reduced (6);

        auto r = u.bounds.reduced (10, 8);
        auto head = r.removeFromTop (26);
        u.on->setBounds (head.removeFromRight (64));

        const int kw = juce::jmin (72, r.getWidth() / juce::jmax (1, (int) u.knobs.size()));
        for (auto& k : u.knobs)
        {
            auto kr = r.removeFromLeft (kw);
            k.label->setBounds (kr.removeFromBottom (16));
            k.slider->setBounds (kr);
        }

        if (u.key != nullptr)
        {
            auto rest = r.reduced (8, 10);
            u.key->setBounds   (rest.removeFromTop (28));
            rest.removeFromTop (8);
            u.scale->setBounds (rest.removeFromTop (28));
        }
    }
}
