#include "PluginEditor.h"

NamRackEditor::Knob* NamRackEditor::makeKnob (const juce::String& id, const juce::String& text)
{
    auto k = std::make_unique<Knob>();
    k->slider.setTextBoxStyle (juce::Slider::TextBoxBelow, false, 70, 16);
    k->label.setText (text, juce::dontSendNotification);
    k->label.setJustificationType (juce::Justification::centred);
    k->label.setFont (juce::FontOptions (12.f));
    addAndMakeVisible (k->slider);
    addAndMakeVisible (k->label);
    k->att = std::make_unique<APVTS::SliderAttachment> (proc.apvts, id, k->slider);
    knobs.push_back (std::move (k));
    return knobs.back().get();
}

NamRackEditor::Toggle* NamRackEditor::makeToggle (const juce::String& id, const juce::String& text)
{
    auto t = std::make_unique<Toggle>();
    t->button.setButtonText (text);
    addAndMakeVisible (t->button);
    t->att = std::make_unique<APVTS::ButtonAttachment> (proc.apvts, id, t->button);
    toggles.push_back (std::move (t));
    return toggles.back().get();
}

NamRackEditor::NamRackEditor (NamRackProcessor& p)
    : AudioProcessorEditor (&p), proc (p)
{
    addAndMakeVisible (loadBtn);
    addAndMakeVisible (clearBtn);
    addAndMakeVisible (statusLabel);
    statusLabel.setJustificationType (juce::Justification::centredLeft);

    loadBtn.onClick = [this]
    {
        chooser = std::make_unique<juce::FileChooser> ("Selecciona un modelo NAM",
                                                       juce::File::getSpecialLocation (juce::File::userDocumentsDirectory),
                                                       "*.nam");
        chooser->launchAsync (juce::FileBrowserComponent::openMode | juce::FileBrowserComponent::canSelectFiles,
                              [this] (const juce::FileChooser& fc)
                              {
                                  auto f = fc.getResult();
                                  if (f.existsAsFile())
                                      proc.loadModel (f);
                              });
    };
    clearBtn.onClick = [this] { proc.clearModel(); };

    kIO = { makeKnob ("in_gain", "Input"), makeKnob ("out_gain", "Output") };

    tEq = makeToggle ("eq_on", "On");
    for (auto b : { "lo", "p1", "p2", "hi" })
    {
        juce::String id = juce::String ("eq_") + b;
        kEq.push_back (makeKnob (id + "_f", "Freq"));
        kEq.push_back (makeKnob (id + "_g", "Gain"));
        kEq.push_back (makeKnob (id + "_q", "Q"));
    }

    tDelay = makeToggle ("dly_on", "On");
    tPingPong = makeToggle ("dly_pp", "Ping-pong");
    kDelay = { makeKnob ("dly_time", "Time"), makeKnob ("dly_fb", "Feedback"),
               makeKnob ("dly_tone", "Tone"), makeKnob ("dly_mix", "Mix") };

    tReverb = makeToggle ("rev_on", "On");
    kReverb = { makeKnob ("rev_room", "Room"), makeKnob ("rev_damp", "Damping"),
                makeKnob ("rev_width", "Width"), makeKnob ("rev_mix", "Mix") };

    setSize (900, 560);
    startTimerHz (4);
    timerCallback();
}

void NamRackEditor::timerCallback()
{
    statusLabel.setText (proc.getModelStatus(), juce::dontSendNotification);
}

void NamRackEditor::paint (juce::Graphics& g)
{
    g.fillAll (juce::Colour (0xff1b1d22));
    g.setColour (juce::Colour (0xff2a2d35));
    for (auto r : { eqArea, delayArea, reverbArea })
        g.fillRoundedRectangle (r.toFloat(), 8.f);

    g.setColour (juce::Colours::white);
    g.setFont (juce::FontOptions (15.f, juce::Font::bold));
    g.drawText ("EQ PARAMÉTRICO", eqArea.withHeight (30).withTrimmedLeft (12), juce::Justification::centredLeft);
    g.drawText ("DELAY (paralelo)", delayArea.withHeight (30).withTrimmedLeft (12), juce::Justification::centredLeft);
    g.drawText ("REVERB (paralelo)", reverbArea.withHeight (30).withTrimmedLeft (12), juce::Justification::centredLeft);

    g.setFont (juce::FontOptions (13.f));
    g.setColour (juce::Colours::lightgrey);
    const char* names[4] = { "Low shelf", "Peak 1", "Peak 2", "High shelf" };
    for (size_t i = 0; i < bandRows.size() && i < 4; ++i)
        g.drawText (names[i], bandRows[i].withWidth (64), juce::Justification::centredLeft);
}

void NamRackEditor::resized()
{
    auto place = [] (juce::Rectangle<int> area, const std::vector<Knob*>& ks, int cols)
    {
        if (ks.empty()) return;
        const int rows = ((int) ks.size() + cols - 1) / cols;
        const int cw = area.getWidth() / cols, ch = area.getHeight() / rows;
        for (size_t i = 0; i < ks.size(); ++i)
        {
            juce::Rectangle<int> cell (area.getX() + ((int) i % cols) * cw,
                                       area.getY() + ((int) i / cols) * ch, cw, ch);
            cell = cell.reduced (4);
            ks[i]->label.setBounds (cell.removeFromTop (16));
            ks[i]->slider.setBounds (cell);
        }
    };

    auto area = getLocalBounds().reduced (10);

    // Barra superior
    auto top = area.removeFromTop (100);
    auto ioArea = top.removeFromRight (190);
    place (ioArea, kIO, 2);
    auto bar = top.removeFromTop (30);
    loadBtn.setBounds (bar.removeFromLeft (120));
    bar.removeFromLeft (8);
    clearBtn.setBounds (bar.removeFromLeft (120));
    top.removeFromTop (10);
    statusLabel.setBounds (top.removeFromTop (24));

    area.removeFromTop (8);

    // EQ (izquierda)
    eqArea = area.removeFromLeft (470);
    area.removeFromLeft (10);
    tEq->button.setBounds (eqArea.getRight() - 70, eqArea.getY() + 4, 60, 24);
    auto eqGrid = eqArea.withTrimmedTop (32).reduced (4);
    eqGrid.removeFromLeft (64);
    place (eqGrid, kEq, 3);
    bandRows.clear();
    const int rowH = eqGrid.getHeight() / 4;
    for (int b = 0; b < 4; ++b)
        bandRows.push_back ({ eqArea.getX() + 10, eqGrid.getY() + b * rowH, 64, rowH });

    // Delay / Reverb (derecha)
    const int half = (area.getHeight() - 10) / 2;
    delayArea = area.removeFromTop (half);
    area.removeFromTop (10);
    reverbArea = area;

    tDelay->button.setBounds (delayArea.getRight() - 70, delayArea.getY() + 4, 60, 24);
    tPingPong->button.setBounds (delayArea.getRight() - 170, delayArea.getY() + 4, 95, 24);
    place (delayArea.withTrimmedTop (32).reduced (4), kDelay, 4);

    tReverb->button.setBounds (reverbArea.getRight() - 70, reverbArea.getY() + 4, 60, 24);
    place (reverbArea.withTrimmedTop (32).reduced (4), kReverb, 4);
}
