#include "PluginEditor.h"

ThreeSistersEditor::ThreeSistersEditor(ThreeSistersProcessor& p)
    : AudioProcessorEditor(&p),
      processorRef(p),
      frequencyResponse(p.apvts, static_cast<float>(p.getSampleRate()))
{
    setLookAndFeel(&lookAndFeel);
    setSize(400, 350);

    // --- Knobs ---
    auto configureKnob = [this](juce::Slider& slider) {
        slider.setSliderStyle(juce::Slider::RotaryHorizontalVerticalDrag);
        slider.setTextBoxStyle(juce::Slider::NoTextBox, true, 0, 0);
        addAndMakeVisible(slider);
    };

    configureKnob(freqSlider);
    configureKnob(spanSlider);
    configureKnob(qualitySlider);

    // Slider attachments (must be created after sliders are configured)
    freqAttachment    = std::make_unique<juce::AudioProcessorValueTreeState::SliderAttachment>(
        processorRef.apvts, "FREQ", freqSlider);
    spanAttachment    = std::make_unique<juce::AudioProcessorValueTreeState::SliderAttachment>(
        processorRef.apvts, "SPAN", spanSlider);
    qualityAttachment = std::make_unique<juce::AudioProcessorValueTreeState::SliderAttachment>(
        processorRef.apvts, "QUALITY", qualitySlider);

    // --- Labels ---
    auto configureLabel = [this](juce::Label& label, const juce::String& text) {
        label.setText(text, juce::dontSendNotification);
        label.setJustificationType(juce::Justification::centred);
        label.setColour(juce::Label::textColourId, juce::Colour(ThreeSistersLookAndFeel::kTextLight));
        label.setFont(juce::FontOptions(11.0f));
        addAndMakeVisible(label);
    };

    configureLabel(freqLabel, "FREQ");
    configureLabel(spanLabel, "SPAN");
    configureLabel(qualityLabel, "QUALITY");

    // --- Mode buttons ---
    const char* modeNames[] = { "XOVER", "FORMANT" };
    for (int i = 0; i < 2; ++i)
    {
        modeButtons[i].setButtonText(modeNames[i]);
        modeButtons[i].setRadioGroupId(1001);
        modeButtons[i].setClickingTogglesState(true);
        modeButtons[i].onClick = [this, i]()
        {
            auto* param = processorRef.apvts.getParameter("MODE");
            param->setValueNotifyingHost(param->convertTo0to1(static_cast<float>(i)));
        };
        addAndMakeVisible(modeButtons[i]);
    }

    // --- Output buttons ---
    const char* outputNames[] = { "LOW", "CENTRE", "HIGH", "ALL" };
    for (int i = 0; i < 4; ++i)
    {
        outputButtons[i].setButtonText(outputNames[i]);
        outputButtons[i].setRadioGroupId(1002);
        outputButtons[i].setClickingTogglesState(true);
        outputButtons[i].onClick = [this, i]()
        {
            auto* param = processorRef.apvts.getParameter("OUTPUT");
            param->setValueNotifyingHost(param->convertTo0to1(static_cast<float>(i)));
        };
        addAndMakeVisible(outputButtons[i]);
    }

    // --- Oversample buttons ---
    const char* osNames[] = { "OFF", "2x", "4x" };
    for (int i = 0; i < 3; ++i)
    {
        oversampleButtons[i].setButtonText(osNames[i]);
        oversampleButtons[i].setRadioGroupId(1003);
        oversampleButtons[i].setClickingTogglesState(true);
        oversampleButtons[i].onClick = [this, i]()
        {
            auto* param = processorRef.apvts.getParameter("OVERSAMPLE");
            param->setValueNotifyingHost(param->convertTo0to1(static_cast<float>(i)));
        };
        addAndMakeVisible(oversampleButtons[i]);
    }

    // --- Register APVTS listeners for discrete params ---
    processorRef.apvts.addParameterListener("MODE", this);
    processorRef.apvts.addParameterListener("OUTPUT", this);
    processorRef.apvts.addParameterListener("OVERSAMPLE", this);

    // --- Set initial button states ---
    updateButtonStates();

    // --- Frequency response display ---
    addAndMakeVisible(frequencyResponse);
}

ThreeSistersEditor::~ThreeSistersEditor()
{
    processorRef.apvts.removeParameterListener("MODE", this);
    processorRef.apvts.removeParameterListener("OUTPUT", this);
    processorRef.apvts.removeParameterListener("OVERSAMPLE", this);
    setLookAndFeel(nullptr);
}

void ThreeSistersEditor::parameterChanged(const juce::String& parameterID, float newValue)
{
    int index = static_cast<int>(std::round(newValue));

    juce::MessageManager::callAsync(
        [safeThis = juce::Component::SafePointer<ThreeSistersEditor>(this),
         parameterID, index]()
        {
            if (safeThis == nullptr)
                return;

            if (parameterID == "MODE")
            {
                for (int i = 0; i < 2; ++i)
                    safeThis->modeButtons[i].setToggleState(i == index, juce::dontSendNotification);
            }
            else if (parameterID == "OUTPUT")
            {
                for (int i = 0; i < 4; ++i)
                    safeThis->outputButtons[i].setToggleState(i == index, juce::dontSendNotification);
            }
            else if (parameterID == "OVERSAMPLE")
            {
                for (int i = 0; i < 3; ++i)
                    safeThis->oversampleButtons[i].setToggleState(i == index, juce::dontSendNotification);
            }
        });
}

void ThreeSistersEditor::updateButtonStates()
{
    int modeIndex = static_cast<int>(std::round(
        processorRef.apvts.getRawParameterValue("MODE")->load()));
    for (int i = 0; i < 2; ++i)
        modeButtons[i].setToggleState(i == modeIndex, juce::dontSendNotification);

    int outputIndex = static_cast<int>(std::round(
        processorRef.apvts.getRawParameterValue("OUTPUT")->load()));
    for (int i = 0; i < 4; ++i)
        outputButtons[i].setToggleState(i == outputIndex, juce::dontSendNotification);

    int osIndex = static_cast<int>(std::round(
        processorRef.apvts.getRawParameterValue("OVERSAMPLE")->load()));
    for (int i = 0; i < 3; ++i)
        oversampleButtons[i].setToggleState(i == osIndex, juce::dontSendNotification);
}

void ThreeSistersEditor::paint(juce::Graphics& g)
{
    g.fillAll(juce::Colour(ThreeSistersLookAndFeel::kBackground));

    // Title
    g.setColour(juce::Colour(ThreeSistersLookAndFeel::kTextLight).withAlpha(0.7f));
    g.setFont(juce::FontOptions(14.0f));
    g.drawFittedText("Three Sisters", 0, 0, getWidth(), 25,
                     juce::Justification::centred, 1);
}

void ThreeSistersEditor::resized()
{
    // Layout regions
    // Title:            y=0..25    (25px)
    // Freq Response:    y=25..145  (120px, 8px horizontal padding)
    // Knob Row:         y=145..255 (110px: 85px knob + 25px label)
    // Button Row:       y=265..325 (60px -- 10px gap above)
    // Bottom Margin:    y=325..350 (25px)

    // Frequency response display
    frequencyResponse.setBounds(8, 25, getWidth() - 16, 120);

    // Knob row: divide into 3 equal columns
    int knobRowY = 145;
    int knobSize = 85;
    int labelHeight = 18;
    int colWidth = getWidth() / 3;

    auto placeKnobAndLabel = [&](juce::Slider& knob, juce::Label& label, int col) {
        int x = col * colWidth;
        int knobX = x + (colWidth - knobSize) / 2;
        knob.setBounds(knobX, knobRowY, knobSize, knobSize);
        label.setBounds(x, knobRowY + knobSize + 2, colWidth, labelHeight);
    };

    placeKnobAndLabel(freqSlider, freqLabel, 0);
    placeKnobAndLabel(spanSlider, spanLabel, 1);
    placeKnobAndLabel(qualitySlider, qualityLabel, 2);

    // Button row
    int buttonRowY = 265;
    int buttonHeight = 24;
    int buttonGap = 2;
    int groupGap = 10;

    // Group labels above buttons
    int groupLabelY = buttonRowY - 2;
    int groupLabelHeight = 14;
    juce::ignoreUnused(groupLabelY, groupLabelHeight);

    // Mode group: 2 buttons
    int modeButtonW = 45;
    int modeGroupW = 2 * modeButtonW + buttonGap;

    // Output group: 4 buttons
    int outputButtonW = 42;
    int outputGroupW = 4 * outputButtonW + 3 * buttonGap;

    // Oversample group: 3 buttons
    int osButtonW = 34;
    int osGroupW = 3 * osButtonW + 2 * buttonGap;

    // Total width and centering
    int totalW = modeGroupW + groupGap + outputGroupW + groupGap + osGroupW;
    int startX = (getWidth() - totalW) / 2;

    // Place mode buttons
    int x = startX;
    for (int i = 0; i < 2; ++i)
    {
        modeButtons[i].setBounds(x, buttonRowY, modeButtonW, buttonHeight);
        x += modeButtonW + buttonGap;
    }

    x += groupGap - buttonGap;

    // Place output buttons
    for (int i = 0; i < 4; ++i)
    {
        outputButtons[i].setBounds(x, buttonRowY, outputButtonW, buttonHeight);
        x += outputButtonW + buttonGap;
    }

    x += groupGap - buttonGap;

    // Place oversample buttons
    for (int i = 0; i < 3; ++i)
    {
        oversampleButtons[i].setBounds(x, buttonRowY, osButtonW, buttonHeight);
        x += osButtonW + buttonGap;
    }
}
