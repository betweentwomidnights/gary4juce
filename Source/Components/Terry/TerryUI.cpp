// SPDX-FileCopyrightText: 2025-2026 Kevin Griffing
// SPDX-License-Identifier: AGPL-3.0-only

#include "TerryUI.h"
#include "../../Utils/Theme.h"
#include "../../Utils/ScrollingPanel.h"

namespace
{
    constexpr int kOuterMargin = 12;
    constexpr int kLabelWidth = 80;
}

TerryUI::TerryUI()
{
    viewport.setViewedComponent(&content, false);
    viewport.setScrollBarsShown(true, false);
    scrollLookAndFeel.setScrollbarAccentColour(Theme::Colors::Terry);
    viewport.getVerticalScrollBar().setLookAndFeel(&scrollLookAndFeel);
    addAndMakeVisible(viewport);

    terryLabel.setText("terry (melodyflow)", juce::dontSendNotification);
    terryLabel.setFont(juce::FontOptions(16.0f, juce::Font::bold));
    terryLabel.setColour(juce::Label::textColourId, Theme::Colors::TextPrimary);
    terryLabel.setJustificationType(juce::Justification::centred);
    addAndMakeVisible(terryLabel);

    terryVariationLabel.setText("variation", juce::dontSendNotification);
    terryVariationLabel.setFont(juce::FontOptions(12.0f));
    terryVariationLabel.setColour(juce::Label::textColourId, Theme::Colors::TextSecondary);
    terryVariationLabel.setJustificationType(juce::Justification::centredLeft);
    content.addAndMakeVisible(terryVariationLabel);

    terryVariationComboBox.setTextWhenNothingSelected("choose a preset variation...");
    terryVariationComboBox.onChange = [this]()
    {
        const int selectedId = terryVariationComboBox.getSelectedId();
        const int newIndex = selectedId > 0 ? selectedId - 1 : -1;
        if (variationIndex != newIndex)
            variationIndex = newIndex;

        if (variationIndex >= 0)
        {
            const bool hadPrompt = customPrompt.trim().isNotEmpty();
            customPrompt.clear();
            terryCustomPromptEditor.setText("", false);
            if (hadPrompt && onCustomPromptChanged)
                onCustomPromptChanged(customPrompt);
        }

        if (onVariationChanged)
            onVariationChanged(variationIndex);
    };
    content.addAndMakeVisible(terryVariationComboBox);

    terryCustomPromptLabel.setText("custom prompt", juce::dontSendNotification);
    terryCustomPromptLabel.setFont(juce::FontOptions(12.0f));
    terryCustomPromptLabel.setColour(juce::Label::textColourId, Theme::Colors::TextSecondary);
    terryCustomPromptLabel.setJustificationType(juce::Justification::centredLeft);
    content.addAndMakeVisible(terryCustomPromptLabel);

    terryCustomPromptEditor.setTextToShowWhenEmpty("or enter custom prompt...", juce::Colours::darkgrey);
    terryCustomPromptEditor.setMultiLine(false);
    terryCustomPromptEditor.setReturnKeyStartsNewLine(false);
    terryCustomPromptEditor.setScrollbarsShown(false);
    terryCustomPromptEditor.setBorder(juce::BorderSize<int>(2));
    terryCustomPromptEditor.onTextChange = [this]()
    {
        customPrompt = terryCustomPromptEditor.getText();
        const bool hasPrompt = customPrompt.trim().isNotEmpty();
        if (hasPrompt)
        {
            variationIndex = -1;
            terryVariationComboBox.setSelectedId(0, juce::dontSendNotification);
        }
        if (onCustomPromptChanged)
            onCustomPromptChanged(customPrompt);
    };
    content.addAndMakeVisible(terryCustomPromptEditor);

    terryFlowstepLabel.setText("flowstep", juce::dontSendNotification);
    terryFlowstepLabel.setFont(juce::FontOptions(12.0f));
    terryFlowstepLabel.setColour(juce::Label::textColourId, Theme::Colors::TextSecondary);
    terryFlowstepLabel.setJustificationType(juce::Justification::centredLeft);
    content.addAndMakeVisible(terryFlowstepLabel);

    terryFlowstepSlider.setTooltip("higher = closer to your input audio, lower = more transformation");
    terryFlowstepSlider.setRange(0.050, 0.150, 0.001);
    terryFlowstepSlider.setSliderStyle(juce::Slider::LinearHorizontal);
    terryFlowstepSlider.setTextBoxStyle(juce::Slider::TextBoxRight, false, 60, 20);
    terryFlowstepSlider.setNumDecimalPlacesToDisplay(3);
    terryFlowstepSlider.setValue(flowstep);
    terryFlowstepSlider.onValueChange = [this]()
    {
        flowstep = (float)terryFlowstepSlider.getValue();
        if (onFlowstepChanged)
            onFlowstepChanged(flowstep);
    };
    content.addAndMakeVisible(terryFlowstepSlider);

    terrySolverLabel.setText("solver", juce::dontSendNotification);
    terrySolverLabel.setFont(juce::FontOptions(12.0f));
    terrySolverLabel.setColour(juce::Label::textColourId, Theme::Colors::TextSecondary);
    terrySolverLabel.setJustificationType(juce::Justification::centredLeft);
    content.addAndMakeVisible(terrySolverLabel);

    terrySolverToggle.setButtonText("use midpoint solver");
    terrySolverToggle.setToggleState(useMidpoint, juce::dontSendNotification);
    terrySolverToggle.onClick = [this]()
    {
        useMidpoint = terrySolverToggle.getToggleState();
        if (onSolverChanged)
            onSolverChanged(useMidpoint);
    };
    content.addAndMakeVisible(terrySolverToggle);

    terrySeedLabel.setText("seed", juce::dontSendNotification);
    terrySeedLabel.setFont(juce::FontOptions(12.0f));
    terrySeedLabel.setColour(juce::Label::textColourId, Theme::Colors::TextSecondary);
    terrySeedLabel.setJustificationType(juce::Justification::centredLeft);
    content.addAndMakeVisible(terrySeedLabel);

    useSeedToggle.setButtonText("use seed");
    useSeedToggle.setToggleState(false, juce::dontSendNotification);
    useSeedToggle.setTooltip("when enabled, submit the seed value below instead of asking the backend for a random seed");
    useSeedToggle.setColour(juce::ToggleButton::textColourId, juce::Colour(0xffcccccc));
    useSeedToggle.setColour(juce::ToggleButton::tickColourId, Theme::Colors::Terry);
    useSeedToggle.onClick = [this]()
    {
        const bool on = useSeedToggle.getToggleState();
        seedEditor.setEnabled(on);
        seedEditor.setAlpha(on ? 1.0f : 0.45f);
    };
    content.addAndMakeVisible(useSeedToggle);

    seedEditor.setMultiLine(false);
    seedEditor.setTextToShowWhenEmpty("random", juce::Colour(0xff666666));
    seedEditor.setTooltip("fills in with the seed terry just used - tick \"use seed\" to run that one again. "
                          "melodyflow isn't bit-identical run to run (the gpu picks its own convolution "
                          "algorithms), but the same seed gets you very, very close");
    seedEditor.setInputRestrictions(20, "0123456789");
    seedEditor.setEnabled(false);
    seedEditor.setAlpha(0.45f);
    content.addAndMakeVisible(seedEditor);

    terrySourceLabel.setText("transform", juce::dontSendNotification);
    terrySourceLabel.setFont(juce::FontOptions(12.0f));
    terrySourceLabel.setColour(juce::Label::textColourId, Theme::Colors::TextSecondary);
    terrySourceLabel.setJustificationType(juce::Justification::centredLeft);
    content.addAndMakeVisible(terrySourceLabel);

    transformRecordingButton.setButtonText("recording");
    transformRecordingButton.setRadioGroupId(1001);
    transformRecordingButton.onClick = [this]()
    {
        if (!transformRecordingButton.getToggleState())
        {
            transformRecordingButton.setToggleState(true, juce::dontSendNotification);
            transformOutputButton.setToggleState(false, juce::dontSendNotification);
        }
        audioSourceRecording = true;
        if (onAudioSourceChanged)
            onAudioSourceChanged(true);
    };
    content.addAndMakeVisible(transformRecordingButton);

    transformOutputButton.setButtonText("output");
    transformOutputButton.setRadioGroupId(1001);
    transformOutputButton.setToggleState(true, juce::dontSendNotification);
    transformOutputButton.onClick = [this]()
    {
        if (!transformOutputButton.getToggleState())
        {
            transformOutputButton.setToggleState(true, juce::dontSendNotification);
            transformRecordingButton.setToggleState(false, juce::dontSendNotification);
        }
        audioSourceRecording = false;
        if (onAudioSourceChanged)
            onAudioSourceChanged(false);
    };
    content.addAndMakeVisible(transformOutputButton);

    transformWithTerryButton.setButtonText("transform with terry");
    transformWithTerryButton.setButtonStyle(CustomButton::ButtonStyle::Terry);
    transformWithTerryButton.setTooltip("transform selected audio source according to variation or custom prompt. max: ~40 seconds");
    transformWithTerryButton.onClick = [this]()
    {
        if (onTransform)
            onTransform();
    };
    addAndMakeVisible(transformWithTerryButton);

    undoTransformButton.setButtonText("undo transform");
    undoTransformButton.setButtonStyle(CustomButton::ButtonStyle::Standard);
    undoTransformButton.setTooltip("restore audio to state before last transformation");
    undoTransformButton.onClick = [this]()
    {
        if (onUndo)
            onUndo();
    };
    addAndMakeVisible(undoTransformButton);

    applyEnablement(false, false, false);
    setAudioSourceAvailability(false, false);
}

TerryUI::~TerryUI()
{
    viewport.getVerticalScrollBar().setLookAndFeel(nullptr);
}

void TerryUI::paint(juce::Graphics&)
{
}

void TerryUI::resized()
{
    auto area = getLocalBounds().reduced(kOuterMargin);
    area.removeFromTop(5);
    titleBounds = area.removeFromTop(30);
    terryLabel.setBounds(titleBounds);
    area.removeFromTop(5);

    // Transform and undo share one row in a footer that never scrolls away.
    // Everything between it and the title scrolls when the panel is short.
    constexpr int kButtonGap = 10;
    auto footer = area.removeFromBottom(ScrollingPanel::kFooterHeight)
        .withSizeKeepingCentre(area.getWidth(), ScrollingPanel::kFooterButtonHeight);
    auto transformHalf = footer.removeFromLeft((footer.getWidth() - kButtonGap) / 2);
    footer.removeFromLeft(kButtonGap);
    transformWithTerryButton.setBounds(transformHalf.withSizeKeepingCentre(
        juce::jmin(220, transformHalf.getWidth()), transformHalf.getHeight()));
    undoTransformButton.setBounds(footer.withSizeKeepingCentre(
        juce::jmin(170, footer.getWidth()), footer.getHeight()));

    viewport.setBounds(area);
    ScrollingPanel::fitContent(viewport, content, [this](int width) { return layoutContent(width); });
}

int TerryUI::layoutContent(int width)
{
    auto area = juce::Rectangle<int>(0, 0, width, 10000);

    // A row with a label on the left; returns what is right of the label.
    const auto labelledRow = [&area](juce::Label& label, int height, int marginTop, int marginBottom)
    {
        area.removeFromTop(marginTop);
        auto row = area.removeFromTop(height);
        area.removeFromTop(marginBottom);
        label.setBounds(row.removeFromLeft(kLabelWidth));
        row.removeFromLeft(10);
        return row;
    };

    terryVariationComboBox.setBounds(labelledRow(terryVariationLabel, 30, 3, 3));

    area.removeFromTop(2);
    terryCustomPromptLabel.setBounds(area.removeFromTop(18));
    area.removeFromTop(4);
    terryCustomPromptEditor.setBounds(area.removeFromTop(28).reduced(5, 0));
    area.removeFromTop(5);

    terryFlowstepSlider.setBounds(labelledRow(terryFlowstepLabel, 30, 3, 3));
    terrySolverToggle.setBounds(labelledRow(terrySolverLabel, 25, 3, 3));

    auto sourceRow = labelledRow(terrySourceLabel, 25, 3, 3);
    transformRecordingButton.setBounds(sourceRow.removeFromLeft(80));
    sourceRow.removeFromLeft(5);
    transformOutputButton.setBounds(sourceRow.removeFromLeft(80));

    // The seed editor keeps a fixed height centred in its row, so it never
    // sits flush against the row edge and loses its border.
    area.removeFromTop(3);
    auto seedRow = area.removeFromTop(25);
    area.removeFromTop(6);
    terrySeedLabel.setBounds(seedRow.removeFromLeft(kLabelWidth));
    seedRow.removeFromLeft(5);
    useSeedToggle.setBounds(seedRow.removeFromLeft(92));
    seedRow.removeFromLeft(5);
    seedEditor.setBounds(seedRow.removeFromLeft(100).withSizeKeepingCentre(100, 21));

    return area.getY();
}

void TerryUI::setVariations(const juce::StringArray& items, int selectedIndex)
{
    terryVariationComboBox.clear(juce::dontSendNotification);
    for (int i = 0; i < items.size(); ++i)
        terryVariationComboBox.addItem(items[i], i + 1);

    variationIndex = selectedIndex;
    const int selectedId = selectedIndex >= 0 ? selectedIndex + 1 : 0;
    terryVariationComboBox.setSelectedId(selectedId, juce::dontSendNotification);
}

void TerryUI::setCustomPrompt(const juce::String& text)
{
    customPrompt = text;
    terryCustomPromptEditor.setText(text, false);
    if (text.trim().isNotEmpty())
    {
        variationIndex = -1;
        terryVariationComboBox.setSelectedId(0, juce::dontSendNotification);
    }
}

void TerryUI::setFlowstep(float v)
{
    flowstep = v;
    terryFlowstepSlider.setValue(v, juce::dontSendNotification);
}

void TerryUI::setUseMidpointSolver(bool useMidpointSolver)
{
    useMidpoint = useMidpointSolver;
    terrySolverToggle.setToggleState(useMidpoint, juce::dontSendNotification);
}

void TerryUI::setAudioSourceRecording(bool useRecording)
{
    audioSourceRecording = useRecording;
    transformRecordingButton.setToggleState(useRecording, juce::dontSendNotification);
    transformOutputButton.setToggleState(!useRecording, juce::dontSendNotification);
}

void TerryUI::setAudioSourceAvailability(bool recordingAvailable, bool outputAvailable)
{
    recordingSourceAvailable = recordingAvailable;
    outputSourceAvailable = outputAvailable;
    transformRecordingButton.setEnabled(recordingAvailable);
    transformOutputButton.setEnabled(outputAvailable);
}

void TerryUI::setButtonsEnabled(bool canTransform, bool isGenerating, bool undoAvailable)
{
    applyEnablement(canTransform, isGenerating, undoAvailable);
}

void TerryUI::setTransformButtonText(const juce::String& text)
{
    transformWithTerryButton.setButtonText(text);
}

void TerryUI::setUndoButtonText(const juce::String& text)
{
    undoTransformButton.setButtonText(text);
}

juce::int64 TerryUI::getSeed() const
{
    if (!useSeedToggle.getToggleState())
        return -1;

    const auto text = seedEditor.getText().trim();
    if (text.isEmpty())
        return -1;

    return text.getLargeIntValue();
}

void TerryUI::setSeedState(bool enabled, const juce::String& seedText)
{
    useSeedToggle.setToggleState(enabled, juce::dontSendNotification);
    seedEditor.setText(seedText.trim(), false);
    seedEditor.setEnabled(enabled);
    seedEditor.setAlpha(enabled ? 1.0f : 0.45f);
}

void TerryUI::setLastSeed(const juce::String& seed)
{
    const auto trimmed = seed.trim();
    if (trimmed.isEmpty())
        return;

    // The editor is the readout. It keeps showing the seed while greyed out,
    // so ticking "use seed" runs the last one back without retyping it.
    lastSeed = trimmed;
    seedEditor.setText(trimmed, false);
}

void TerryUI::setVisibleForTab(bool visible)
{
    setVisible(visible);
    setInterceptsMouseClicks(visible, visible);
}

int TerryUI::getSelectedVariationIndex() const
{
    return variationIndex;
}

juce::String TerryUI::getCustomPrompt() const
{
    return customPrompt;
}

float TerryUI::getFlowstep() const
{
    return flowstep;
}

bool TerryUI::getUseMidpointSolver() const
{
    return useMidpoint;
}

bool TerryUI::getAudioSourceRecording() const
{
    return audioSourceRecording;
}

juce::Rectangle<int> TerryUI::getTitleBounds() const
{
    return titleBounds;
}

void TerryUI::applyEnablement(bool canTransform, bool isGenerating, bool undoAvailable)
{
    if (lastCanTransform == canTransform &&
        lastIsGenerating == isGenerating &&
        lastUndoAvailable == undoAvailable)
        return;

    lastCanTransform = canTransform;
    lastIsGenerating = isGenerating;
    lastUndoAvailable = undoAvailable;

    transformWithTerryButton.setEnabled(canTransform && !isGenerating);
    undoTransformButton.setEnabled(undoAvailable && !isGenerating);

    // Keep audio source buttons responsive when available
    transformRecordingButton.setEnabled(recordingSourceAvailable);
    transformOutputButton.setEnabled(outputSourceAvailable);
}
