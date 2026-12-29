// SPDX-FileCopyrightText: 2025-2026 Kevin Griffing
// SPDX-License-Identifier: AGPL-3.0-only

#include "YueyUI.h"

#include "../Base/LyricsLanguages.h"
#include "../../Yuey/YueyScoreMeter.h"

#include <cmath>

namespace
{
// Every key surface in the plugin names pitches with sharps. Saved sessions and
// hand-edited scores can still carry a flat spelling, so resolve a root to its
// pitch class rather than matching the combo text letter for letter.
int yueyRootPitchClass(const juce::String& root)
{
    static const char* const sharps[] = { "C", "C#", "D", "D#", "E", "F",
                                          "F#", "G", "G#", "A", "A#", "B" };
    static const char* const flats[] = { "C", "Db", "D", "Eb", "E", "F",
                                         "Gb", "G", "Ab", "A", "Bb", "B" };
    const auto clean = root.trim();
    for (int i = 0; i < 12; ++i)
        if (clean.equalsIgnoreCase(sharps[i]) || clean.equalsIgnoreCase(flats[i]))
            return i;
    return -1;
}

void styleLabel(juce::Label& label, const juce::String& text, float size = 11.0f)
{
    label.setText(text, juce::dontSendNotification);
    label.setFont(juce::FontOptions(size));
    label.setColour(juce::Label::textColourId, Theme::Colors::TextSecondary);
    label.setJustificationType(juce::Justification::centredLeft);
}

class TextPopoutContent final : public juce::Component
{
public:
    TextPopoutContent(const juce::String& heading,
                      const juce::String& initialText,
                      const juce::String& placeholder,
                      std::function<void(const juce::String&)> changed)
        : onChanged(std::move(changed))
    {
        styleLabel(title, heading, 13.0f);
        title.setFont(juce::FontOptions(13.0f, juce::Font::bold));
        title.setColour(juce::Label::textColourId, Theme::Colors::TextPrimary);
        addAndMakeVisible(title);

        editor.setMultiLine(true);
        editor.setReturnKeyStartsNewLine(true);
        editor.setScrollbarsShown(true);
        editor.setPlaceholderText(placeholder);
        editor.setText(initialText, juce::dontSendNotification);
        editor.onTextChange = [this]()
        {
            if (onChanged)
                onChanged(editor.getText());
        };
        addAndMakeVisible(editor);

        closeButton.setButtonText("done");
        closeButton.setButtonStyle(CustomButton::ButtonStyle::Terry);
        closeButton.onClick = [this]()
        {
            if (auto* dialog = findParentComponentOfClass<juce::DialogWindow>())
                dialog->exitModalState(0);
        };
        addAndMakeVisible(closeButton);
    }

    void resized() override
    {
        auto area = getLocalBounds().reduced(10);
        title.setBounds(area.removeFromTop(24));
        area.removeFromTop(6);
        auto buttons = area.removeFromBottom(34);
        closeButton.setBounds(buttons.removeFromRight(100));
        area.removeFromBottom(8);
        editor.setBounds(area);
    }

private:
    std::function<void(const juce::String&)> onChanged;
    juce::Label title;
    CustomTextEditor editor;
    CustomButton closeButton;
};

class LyricsPopoutContent final : public juce::Component
{
public:
    // An empty language leaves the language menu out.
    LyricsPopoutContent(const juce::String& initialText,
                        const juce::String& hintText,
                        const juce::String& language,
                        std::function<void(const juce::String&, const juce::String&)> saved)
        : onSaved(std::move(saved))
    {
        styleLabel(title, "shared lyrics", 13.0f);
        title.setFont(juce::FontOptions(13.0f, juce::Font::bold));
        title.setColour(juce::Label::textColourId, Theme::Colors::TextPrimary);
        addAndMakeVisible(title);

        styleLabel(hint, hintText);
        addAndMakeVisible(hint);

        editor.setMultiLine(true);
        editor.setReturnKeyStartsNewLine(true);
        editor.setScrollbarsShown(true);
        editor.setPlaceholderText("write lyrics here, one line per phrase...");
        editor.setText(initialText, juce::dontSendNotification);
        addAndMakeVisible(editor);

        styleLabel(languageLabel, "language");
        addChildComponent(languageLabel);
        addChildComponent(languageComboBox);
        if (language.isNotEmpty())
        {
            lyrics_languages::fill(languageComboBox, language);
            languageLabel.setVisible(true);
            languageComboBox.setVisible(true);
        }

        cancelButton.setButtonText("cancel");
        cancelButton.onClick = [this]() { close(); };
        addAndMakeVisible(cancelButton);

        saveButton.setButtonText("save");
        saveButton.setButtonStyle(CustomButton::ButtonStyle::Terry);
        saveButton.onClick = [this]()
        {
            if (onSaved)
                onSaved(editor.getText(), languageComboBox.isVisible()
                    ? lyrics_languages::selectedCode(languageComboBox) : juce::String());
            close();
        };
        addAndMakeVisible(saveButton);
    }

    void resized() override
    {
        auto area = getLocalBounds().reduced(10);
        title.setBounds(area.removeFromTop(22));
        hint.setBounds(area.removeFromTop(20));
        area.removeFromTop(6);
        auto buttons = area.removeFromBottom(34);
        saveButton.setBounds(buttons.removeFromRight(96));
        buttons.removeFromRight(8);
        cancelButton.setBounds(buttons.removeFromRight(96));
        area.removeFromBottom(8);
        if (languageComboBox.isVisible())
        {
            auto languageRow = area.removeFromBottom(26);
            languageLabel.setBounds(languageRow.removeFromLeft(60));
            languageComboBox.setBounds(languageRow.removeFromLeft(160));
            area.removeFromBottom(6);
        }
        editor.setBounds(area);
    }

private:
    void close()
    {
        if (auto* dialog = findParentComponentOfClass<juce::DialogWindow>())
            dialog->exitModalState(0);
    }

    std::function<void(const juce::String&, const juce::String&)> onSaved;
    juce::Label title;
    juce::Label hint;
    CustomTextEditor editor;
    juce::Label languageLabel;
    CustomComboBox languageComboBox;
    CustomButton cancelButton;
    CustomButton saveButton;
};
}

YueyUI::YueyUI(Model modelIn)
    : model(modelIn)
{
    const auto name = modelName();
    setLookAndFeel(&customLookAndFeel);

    contentComponent = std::make_unique<juce::Component>();
    contentViewport = std::make_unique<juce::Viewport>();
    contentViewport->setViewedComponent(contentComponent.get(), false);
    contentViewport->setScrollBarsShown(true, false);
    customLookAndFeel.setScrollbarAccentColour(Theme::Colors::Terry);
    contentViewport->getVerticalScrollBar().setLookAndFeel(&customLookAndFeel);
    addAndMakeVisible(*contentViewport);

    titleLabel.setText("yuey (YuE2)", juce::dontSendNotification);
    titleLabel.setFont(Theme::Fonts::HeaderLarge);
    titleLabel.setColour(juce::Label::textColourId, Theme::Colors::TextPrimary);
    titleLabel.setJustificationType(juce::Justification::centred);
    addChildComponent(titleLabel);
    titleLabel.setVisible(!isAceMusic());

    createSubTabButton.setButtonText("create");
    createSubTabButton.onClick = [this]() { setCurrentSubTab(SubTab::Create); };
    addAndMakeVisible(createSubTabButton);
    remixSubTabButton.setButtonText("remix");
    remixSubTabButton.onClick = [this]() { setCurrentSubTab(SubTab::Remix); };
    addAndMakeVisible(remixSubTabButton);
    continueSubTabButton.setButtonText("continue");
    continueSubTabButton.onClick = [this]() { setCurrentSubTab(SubTab::Continue); };
    addAndMakeVisible(continueSubTabButton);

    styleLabel(promptLabel, "prompt");
    addToContent(promptLabel);
    for (auto* editor : { &createPromptEditor, &remixPromptEditor, &continuePromptEditor })
    {
        editor->setMultiLine(false);
        editor->setReturnKeyStartsNewLine(false);
        editor->setScrollbarsShown(false);
        addToContent(*editor);
    }
    createPromptEditor.setPlaceholderText("describe the song to generate...");
    remixPromptEditor.setPlaceholderText("describe the remix style...");
    continuePromptEditor.setPlaceholderText("describe where the song should go next...");
    createPromptEditor.onTextChange = [this]()
    {
        if (onPromptChanged) onPromptChanged(SubTab::Create, createPromptEditor.getText());
    };
    remixPromptEditor.onTextChange = [this]()
    {
        if (onPromptChanged) onPromptChanged(SubTab::Remix, remixPromptEditor.getText());
    };
    continuePromptEditor.onTextChange = [this]()
    {
        if (onPromptChanged) onPromptChanged(SubTab::Continue, continuePromptEditor.getText());
    };

    for (auto* button : { &createPromptPopoutButton, &remixPromptPopoutButton,
                          &continuePromptPopoutButton })
    {
        button->setButtonText("");
        button->setButtonStyle(CustomButton::ButtonStyle::Terry);
        button->setTooltip("open a larger prompt editor");
        addToContent(*button);
    }
    createPromptPopoutButton.onClick = [this]() { openPromptPopout(PromptTarget::Create); };
    remixPromptPopoutButton.onClick = [this]() { openPromptPopout(PromptTarget::Remix); };
    continuePromptPopoutButton.onClick = [this]() { openPromptPopout(PromptTarget::Continue); };
    createPromptPopoutButton.onPaint = [this](juce::Graphics& g, juce::Rectangle<int> bounds)
    {
        drawPopoutIcon(g, bounds.toFloat().reduced(2.0f),
                       createPromptPopoutButton.isMouseOver(), createPromptPopoutButton.isDown());
    };
    remixPromptPopoutButton.onPaint = [this](juce::Graphics& g, juce::Rectangle<int> bounds)
    {
        drawPopoutIcon(g, bounds.toFloat().reduced(2.0f),
                       remixPromptPopoutButton.isMouseOver(), remixPromptPopoutButton.isDown());
    };
    continuePromptPopoutButton.onPaint = [this](juce::Graphics& g, juce::Rectangle<int> bounds)
    {
        drawPopoutIcon(g, bounds.toFloat().reduced(2.0f),
                       continuePromptPopoutButton.isMouseOver(), continuePromptPopoutButton.isDown());
    };

    for (auto* button : { &createDiceButton, &remixDiceButton, &continueDiceButton })
    {
        button->setButtonText("");
        button->setButtonStyle(CustomButton::ButtonStyle::Terry);
        button->setTooltip("roll a style prompt");
        addToContent(*button);
    }
    createDiceButton.onClick = [this]() { if (onDice) onDice(SubTab::Create); };
    remixDiceButton.onClick = [this]() { if (onDice) onDice(SubTab::Remix); };
    continueDiceButton.onClick = [this]() { if (onDice) onDice(SubTab::Continue); };
    createDiceButton.onPaint = [this](juce::Graphics& g, juce::Rectangle<int> bounds)
    {
        drawDiceIcon(g, bounds.toFloat().reduced(2.0f),
                     createDiceButton.isMouseOver(), createDiceButton.isDown());
    };
    remixDiceButton.onPaint = [this](juce::Graphics& g, juce::Rectangle<int> bounds)
    {
        drawDiceIcon(g, bounds.toFloat().reduced(2.0f),
                     remixDiceButton.isMouseOver(), remixDiceButton.isDown());
    };
    continueDiceButton.onPaint = [this](juce::Graphics& g, juce::Rectangle<int> bounds)
    {
        drawDiceIcon(g, bounds.toFloat().reduced(2.0f),
                     continueDiceButton.isMouseOver(), continueDiceButton.isDown());
    };

    lyricsButton.setButtonText("lyrics");
    lyricsButton.setButtonStyle(CustomButton::ButtonStyle::Terry);
    lyricsButton.setTooltip(isAceMusic() ? "edit lyrics shared with ACE-Step and yuey" : "edit lyrics shared with carey");
    lyricsButton.onClick = [this]() { openLyricsPopout(); };
    addToContent(lyricsButton);

    instrumentalToggle.setButtonText("instrumental");
    instrumentalToggle.setTooltip("best-effort no-vocal conditioning");
    instrumentalToggle.onClick = [this]()
    {
        if (currentSubTab == SubTab::Create)
            createInstrumental = instrumentalToggle.getToggleState();
        else
            remixInstrumental = instrumentalToggle.getToggleState();
        updateInstrumentalState();
        if (onPlanningChanged) onPlanningChanged();
    };
    addToContent(instrumentalToggle);

    letYueyPlanToggle.setButtonText("let " + name + " plan");
    letYueyPlanToggle.setTooltip(isAceMusic()
        ? "ACE Music composes the score first. Musically freer, but slower. "
          "Off, we write a score from the tempo and key above and it renders straight away."
        : "yuey composes the score first. Musically freer, but it can take "
          "anywhere from 40 seconds to over four minutes. Off, we write a score "
          "from the tempo and key above and it renders straight away.");
    letYueyPlanToggle.onClick = [this]()
    {
        createLetYueyPlan = letYueyPlanToggle.getToggleState();
        // It decides whether length is a choice at all, so the row has to be
        // rebuilt rather than merely restyled.
        updateLengthState();
        updateAdvancedState();
        resized();
        if (onPlanningChanged) onPlanningChanged();
    };
    addToContent(letYueyPlanToggle);

    styleLabel(planningLabel, "plan");
    addAndMakeVisible(planningLabel);
    // "none" sends no score and no plan, so the model writes freely, as the
    // sa3 and carey tabs leave the key out of the prompt with "none".
    keyRootComboBox.addItem("none", 1);
    const juce::StringArray roots { "C", "C#", "D", "D#", "E", "F", "F#", "G", "G#", "A", "A#", "B" };
    for (int i = 0; i < roots.size(); ++i) keyRootComboBox.addItem(roots[i], i + 2);
    keyRootComboBox.setSelectedId(2, juce::dontSendNotification);
    keyModeComboBox.addItem("major", 1);
    keyModeComboBox.addItem("minor", 2);
    keyModeComboBox.setSelectedId(1, juce::dontSendNotification);
    const juce::StringArray meters { "4/4", "3/4", "6/8", "12/8", "5/4", "7/8" };
    for (int i = 0; i < meters.size(); ++i) meterComboBox.addItem(meters[i], i + 1);
    meterComboBox.setSelectedId(1, juce::dontSendNotification);
    for (auto* combo : { &keyModeComboBox, &meterComboBox })
    {
        combo->onChange = [this]() { if (onPlanningChanged) onPlanningChanged(); };
        addAndMakeVisible(*combo);
    }
    keyRootComboBox.onChange = [this]()
    {
        // With no key there is no major or minor to choose, so "none" hides
        // the mode menu. It also lets ACE Music choose the length.
        updateLengthState();
        resized();
        if (onPlanningChanged) onPlanningChanged();
    };
    addAndMakeVisible(keyRootComboBox);
    bpmControl.setRange(40.0, 300.0, 1.0);
    bpmControl.setValue(120.0, false);
    bpmControl.onValueChange = [this](double) { if (onPlanningChanged) onPlanningChanged(); };
    bpmControl.setComponentID("yuey-bpm-control");
    addAndMakeVisible(bpmControl);
    styleLabel(hostBpmLabel, "120 bpm");
    hostBpmLabel.setComponentID("yuey-host-bpm");
    hostBpmLabel.setFont(juce::FontOptions(11.0f, juce::Font::bold));
    hostBpmLabel.setColour(juce::Label::textColourId, Theme::Colors::TextPrimary);
    hostBpmLabel.setJustificationType(juce::Justification::centred);
    hostBpmLabel.setTooltip("project tempo; change it in your DAW");
    addAndMakeVisible(hostBpmLabel);
    styleLabel(tempoLabel, "tempo");
    addAndMakeVisible(tempoLabel);

    styleLabel(lengthLabel, "song length");
    addToContent(lengthLabel);
    naturalLengthButton.setButtonText("let " + name + " choose");
    naturalLengthButton.onClick = [this]() { selectCreateLength(false, true); };
    addToContent(naturalLengthButton);
    fixedLengthButton.setButtonText("choose bars");
    fixedLengthButton.onClick = [this]() { selectCreateLength(true, true); };
    addToContent(fixedLengthButton);

    const int barValues[] = { 4, 8, 16, 24, 32, 64 };
    for (int i = 0; i < 6; ++i)
    {
        // "add bars" beside it already says these are added.
        createBarsComboBox.addItem(juce::String(barValues[i]) + " bars", barValues[i]);
        continueBarsComboBox.addItem(juce::String(barValues[i]) + " bars", barValues[i]);
    }
    createBarsComboBox.setSelectedId(16, juce::dontSendNotification);
    continueBarsComboBox.setSelectedId(8, juce::dontSendNotification);
    createBarsComboBox.onChange = [this]() { if (onPlanningChanged) onPlanningChanged(); };
    continueBarsComboBox.onChange = [this]() { if (onPlanningChanged) onPlanningChanged(); };
    addToContent(createBarsComboBox);
    addToContent(continueBarsComboBox);

    styleLabel(sourceLabel, "source");
    addToContent(sourceLabel);
    recordingSourceButton.setButtonText("recording");
    recordingSourceButton.setRadioGroupId(4101);
    recordingSourceButton.setColour(juce::ToggleButton::tickColourId, Theme::Colors::Terry);
    recordingSourceButton.onClick = [this]()
    {
        if (!recordingSourceButton.getToggleState())
        {
            recordingSourceButton.setToggleState(true, juce::dontSendNotification);
            outputSourceButton.setToggleState(false, juce::dontSendNotification);
        }
        const bool wasMidi = midiSourceSelected;
        midiSourceSelected = false;
        audioSourceRecording = true;
        if (onAudioSourceChanged)
            onAudioSourceChanged(true);
        if (wasMidi)
        {
            updateSubTabState();
            if (onMidiSourceChanged)
                onMidiSourceChanged(false);
        }
    };
    addToContent(recordingSourceButton);
    outputSourceButton.setButtonText("output");
    outputSourceButton.setRadioGroupId(4101);
    outputSourceButton.setColour(juce::ToggleButton::tickColourId, Theme::Colors::Terry);
    outputSourceButton.setToggleState(true, juce::dontSendNotification);
    outputSourceButton.onClick = [this]()
    {
        if (!outputSourceButton.getToggleState())
        {
            outputSourceButton.setToggleState(true, juce::dontSendNotification);
            recordingSourceButton.setToggleState(false, juce::dontSendNotification);
        }
        const bool wasMidi = midiSourceSelected;
        midiSourceSelected = false;
        audioSourceRecording = false;
        if (onAudioSourceChanged)
            onAudioSourceChanged(false);
        if (wasMidi)
        {
            updateSubTabState();
            if (onMidiSourceChanged)
                onMidiSourceChanged(false);
        }
    };
    addToContent(outputSourceButton);

    midiSourceButton.setButtonText("midi");
    midiSourceButton.setRadioGroupId(4101);
    midiSourceButton.setColour(juce::ToggleButton::tickColourId, Theme::Colors::Terry);
    midiSourceButton.setTooltip("start from a melody and/or chords exported from your DAW, instead of audio");
    midiSourceButton.onClick = [this]() { selectMidiSource(true); };
    addToContent(midiSourceButton);

    melodySlot.onFile = [this](const juce::File& file) { if (onMidiFile) onMidiFile(MidiLane::Melody, file); };
    melodySlot.onClear = [this]() { if (onMidiCleared) onMidiCleared(MidiLane::Melody); };
    chordsSlot.onFile = [this](const juce::File& file) { if (onMidiFile) onMidiFile(MidiLane::Chords, file); };
    chordsSlot.onClear = [this]() { if (onMidiCleared) onMidiCleared(MidiLane::Chords); };
    addToContent(melodySlot);
    addToContent(chordsSlot);

    styleLabel(midiNoteLabel, "", 10.0f);
    midiNoteLabel.setColour(juce::Label::textColourId, juce::Colour(0xffe6a23c));
    midiNoteLabel.setJustificationType(juce::Justification::topLeft);
    midiNoteLabel.setMinimumHorizontalScale(1.0f);  // wrap instead of squeezing
    addToContent(midiNoteLabel);

    styleLabel(continuationMethodLabel, "continuation method");
    addToContent(continuationMethodLabel);
    scoreContinuationButton.setButtonText("score continuation");
    scoreContinuationButton.setTooltip(isAceMusic()
        ? "transcribe the score, extend it, then render all of it as a new performance"
        : "transcribe the score, then render a fresh continuation without a real-audio codec round trip");
    scoreContinuationButton.onClick = [this]() { setContinuationMethod(ContinuationMethod::Score); };
    addToContent(scoreContinuationButton);
    audioContinuationButton.setButtonText("audio continuation");
    audioContinuationButton.setTooltip(isAceMusic()
        ? "keep the source audio and append new audio to it; the source can be up to "
            + juce::String(juce::roundToInt(kAceMusicMaximumAudioSourceSeconds)) + " seconds"
        : juce::String("carry semantic audio forward for stronger continuity; the complete result is reconstructed and may lose fidelity"));
    audioContinuationButton.onClick = [this]() { setContinuationMethod(ContinuationMethod::Audio); };
    addToContent(audioContinuationButton);

    styleLabel(transcriptionLabel, "transcription");
    addToContent(transcriptionLabel);
    transcriptionModeComboBox.addItem("melody + chords", 1);
    transcriptionModeComboBox.addItem("full score + chords", 2);
    transcriptionModeComboBox.setSelectedId(1, juce::dontSendNotification);
    transcriptionModeComboBox.onChange = [this]()
    {
        // Only a real choice lands here: every programmatic change to this box
        // is made with dontSendNotification.
        chosenTranscriptionModeId = transcriptionModeComboBox.getSelectedId();
        if (onPlanningChanged) onPlanningChanged();
    };
    addToContent(transcriptionModeComboBox);

    styleLabel(continueLengthLabel, "continuation length");
    addToContent(continueLengthLabel);
    continueNaturalButton.setButtonText("let " + name + " choose");
    continueNaturalButton.onClick = [this]() { selectContinueLength(false, true); };
    addToContent(continueNaturalButton);
    continueFixedButton.setButtonText("add bars");
    continueFixedButton.onClick = [this]() { selectContinueLength(true, true); };
    addToContent(continueFixedButton);

    actionButton.setButtonStyle(CustomButton::ButtonStyle::Terry);
    actionButton.onClick = [this]()
    {
        if (currentSubTab == SubTab::Create)
        {
            if (onCreate) onCreate();
        }
        else if (currentSubTab == SubTab::Remix)
        {
            if (onRemix) onRemix();
        }
        else
        {
            if (onContinue) onContinue();
        }
    };
    addAndMakeVisible(actionButton);

    // A trained style rides on every score render: create, remix and score
    // continuation. Its prompts become the dice pool while it is on.
    useLoraToggle.setButtonText("use lora");
    useLoraToggle.setToggleState(false, juce::dontSendNotification);
    useLoraToggle.setColour(juce::ToggleButton::textColourId, juce::Colour(0xffcccccc));
    useLoraToggle.setColour(juce::ToggleButton::tickColourId, Theme::Colors::Terry);
    useLoraToggle.setEnabled(false);
    useLoraToggle.onClick = [this]()
    {
        useLoraToggle.setToggleState(useLoraToggle.getToggleState() && !loraOptionValues.isEmpty(),
                                     juce::dontSendNotification);
        updateLoraState();
        updateInstrumentalState();
        if (onLoraChanged) onLoraChanged();
    };
    addToContent(useLoraToggle);
    useLoraToggle.setVisible(!isAceMusic());

    styleLabel(loraLabel, "lora");
    addToContent(loraLabel);

    loraComboBox.setComponentID("yuey-lora-combo");
    loraComboBox.setTextWhenNothingSelected("no loras available");
    loraComboBox.setTooltip("a style trained in gary4local; its training prompts feed the dice");
    loraComboBox.setEnabled(false);
    loraComboBox.onChange = [this]()
    {
        // Styles differ in whether they need an instrumental request.
        updateInstrumentalState();
        if (onLoraChanged) onLoraChanged();
    };
    addToContent(loraComboBox);

    styleLabel(loraStrengthLabel, "lora strength");
    loraStrengthLabel.setTooltip("0 = the base model, 1 = the style as trained");
    addToContent(loraStrengthLabel);

    loraStrengthSlider.setRange(0.0, 1.0, 0.01);
    loraStrengthSlider.setValue(1.0, juce::dontSendNotification);
    loraStrengthSlider.setNumDecimalPlacesToDisplay(2);
    loraStrengthSlider.setTextBoxStyle(juce::Slider::TextBoxRight, false, 50, 20);
    loraStrengthSlider.setTooltip("0 = the base model, 1 = the style as trained");
    loraStrengthSlider.onValueChange = [this]() { if (onLoraChanged) onLoraChanged(); };
    addToContent(loraStrengthSlider);

    // Holding a seed is how to hear one change at a time: the same take with
    // instrumental on and off, or with a new prompt. Each render fills the box
    // with the seed it used, so ticking "use seed" repeats that take.
    useSeedToggle.setButtonText("use seed");
    useSeedToggle.setToggleState(false, juce::dontSendNotification);
    useSeedToggle.setTooltip("when on, send the seed in the box instead of asking for a random one");
    useSeedToggle.setColour(juce::ToggleButton::textColourId, juce::Colour(0xffcccccc));
    useSeedToggle.setColour(juce::ToggleButton::tickColourId, Theme::Colors::Terry);
    useSeedToggle.onClick = [this]()
    {
        const bool on = useSeedToggle.getToggleState();
        seedEditor.setEnabled(on);
        seedEditor.setAlpha(on ? 1.0f : 0.45f);
    };
    addToContent(useSeedToggle);

    seedEditor.setMultiLine(false);
    seedEditor.setTextToShowWhenEmpty("random", juce::Colour(0xff666666));
    seedEditor.setTooltip("seed for repeating a take");
    seedEditor.setInputRestrictions(20, "0123456789");
    seedEditor.setEnabled(false);
    seedEditor.setAlpha(0.45f);
    addToContent(seedEditor);

    styleLabel(lastSeedLabel, "last seed: -", 10.0f);
    lastSeedLabel.setJustificationType(juce::Justification::centredRight);
    addToContent(lastSeedLabel);

    // Advanced sampling, as carey folds its own away. A profile sets every
    // slider; moving one makes the profile "custom".
    advancedToggle.setButtonText(juce::String::fromUTF8("advanced \xe2\x96\xb6"));
    advancedToggle.setButtonStyle(CustomButton::ButtonStyle::Inactive);
    advancedToggle.setTooltip("show/hide how yuey samples each render");
    advancedToggle.onClick = [this]()
    {
        setAdvancedOpen(!advancedOpen);
        if (onSamplingChanged) onSamplingChanged();
    };
    addToContent(advancedToggle);
    advancedToggle.setVisible(!isAceMusic());

    styleLabel(samplingProfileLabel, "profile");
    addToContent(samplingProfileLabel);
    samplingProfileComboBox.addItem("yuey default", 1);
    samplingProfileComboBox.addItem("balanced", 2);
    samplingProfileComboBox.addItem("focused", 3);
    samplingProfileComboBox.addItem("exploratory", 4);
    samplingProfileComboBox.addItem("custom", 5);
    samplingProfileComboBox.setItemEnabled(5, false);
    samplingProfileComboBox.setTooltip("yuey default is the server's own sampling. balanced, focused and exploratory "
                                       "are profiles a YuE2 LoRA author tested, with 100 decoder steps");
    samplingProfileComboBox.onChange = [this]()
    {
        static const char* const profiles[] = { "default", "balanced", "focused", "exploratory" };
        const int id = samplingProfileComboBox.getSelectedId();
        if (id >= 1 && id <= 4)
            setSampling(samplingPreset(profiles[id - 1]), profiles[id - 1]);
        if (onSamplingChanged) onSamplingChanged();
    };
    addToContent(samplingProfileComboBox);

    const auto setupRow = [this](SamplingRow& row, const juce::String& name, const juce::String& tip,
                                 double minimum, double maximum, double step, int decimals)
    {
        styleLabel(row.label, name);
        row.label.setTooltip(tip);
        addToContent(row.label);
        row.slider.setRange(minimum, maximum, step);
        row.slider.setNumDecimalPlacesToDisplay(decimals);
        row.slider.setTextBoxStyle(juce::Slider::TextBoxRight, false, 50, 20);
        row.slider.setTooltip(tip);
        row.slider.onValueChange = [this]() { samplingEdited(); };
        addToContent(row.slider);
    };
    setupRow(temperatureRow, "temperature",
             "how adventurous each sound token is: lower is safer and steadier, higher is wilder",
             0.5, 1.3, 0.01, 2);
    setupRow(topPRow, "top-p",
             "samples only from the likeliest tokens that cover this share of the probability", 0.8, 1.0, 0.005, 3);
    setupRow(topKRow, "top-k", "the most candidate tokens considered at each step", 20.0, 250.0, 5.0, 0);
    setupRow(repetitionRow, "repetition",
             "repetition penalty: discourages repeating recent tokens; too high and the groove can fall apart",
             1.0, 1.4, 0.01, 2);
    setupRow(odeStepsRow, "decoder steps",
             "audio decoder steps: more is cleaner but slower; decoding time grows with the steps", 16.0, 128.0, 4.0, 0);
    setupRow(guidanceRow, "cfg",
             "classifier-free guidance: 1 is off. higher follows the prompt more strongly, but samples twice, "
             "roughly doubling the time before decoding", 1.0, 2.5, 0.05, 2);

    styleLabel(scorePlanningLabel, "score planning");
    scorePlanningLabel.setTooltip("how freely yuey composes the score when it writes one: lower is tidier and more "
                                  "conventional, higher brings more surprising harmony and form");
    addToContent(scorePlanningLabel);
    setupRow(scoreTemperatureRow, "temperature",
             "the score planner's temperature: lower is tidier and more conventional, higher more surprising",
             0.5, 1.1, 0.01, 2);
    setupRow(scoreTopPRow, "top-p", "the score planner's top-p", 0.8, 1.0, 0.005, 3);
    setupRow(scoreTopKRow, "top-k", "the score planner's top-k", 10.0, 80.0, 1.0, 0);
    samplingProfileComboBox.setComponentID("yuey-sampling-profile");
    temperatureRow.slider.setComponentID("yuey-temperature");
    odeStepsRow.slider.setComponentID("yuey-ode-steps");
    scorePlanningLabel.setComponentID("yuey-score-planning");
    scoreTopKRow.slider.setComponentID("yuey-score-top-k");
    setSampling(Sampling{}, "default");

    styleLabel(infoLabel, "create plans a score; remix and continue begin with SheetSage2 transcription", 10.0f);
    infoLabel.setJustificationType(juce::Justification::centred);
    addToContent(infoLabel);

    updateSubTabState();
    updateSourceState();
    setGenerateButtonEnabled(false, false, false, false);
    // Generic wording until a backend tells us its ceiling.
    setNaturalLengthCeiling(-1.0);
}

YueyUI::~YueyUI()
{
    closeAuxiliaryWindows();
    if (contentViewport)
        contentViewport->getVerticalScrollBar().setLookAndFeel(nullptr);
    setLookAndFeel(nullptr);
}

void YueyUI::paint(juce::Graphics&)
{
    // The editor paints the same panel background behind every model.
}

int YueyUI::getPreferredHeight(int width)
{
    return chromeHeight() + layoutContent(juce::jmax(280, width - 16));
}

void YueyUI::resized()
{
    auto chrome = getLocalBounds().reduced(8, 4);
    if (!isAceMusic())
    {
        auto titleRow = chrome.removeFromTop(kTitleHeight);
        titleBounds = titleRow.removeFromTop(24);
        titleLabel.setBounds(titleBounds);
    }

    auto tabs = chrome.removeFromTop(28);
    const int tabWidth = tabs.getWidth() / 3;
    createSubTabButton.setBounds(tabs.removeFromLeft(tabWidth).reduced(2));
    remixSubTabButton.setBounds(tabs.removeFromLeft(tabWidth).reduced(2));
    continueSubTabButton.setBounds(tabs.reduced(2));
    chrome.removeFromTop(5);

    const bool showPlanning = currentSubTab == SubTab::Create;
    // The tempo and key controls drive both paths: they seed yuey's planning
    // header when it plans, and our own score when it does not.
    letYueyPlanToggle.setVisible(showPlanning);
    letYueyPlanToggle.setToggleState(createLetYueyPlan, juce::dontSendNotification);
    planningLabel.setVisible(showPlanning);
    keyRootComboBox.setVisible(showPlanning);
    keyModeComboBox.setVisible(showPlanning && !isKeyNone());
    // New bars on the end of ACE Music's audio are seconds to the server, so
    // their tempo and meter are ours to say. yuey counts them itself.
    const bool sourceTempo = continuesAudio();
    const bool countsBars = isAceMusic() && sourceTempo && continueFixedBars;
    meterComboBox.setVisible(showPlanning || countsBars);
    bpmControl.setVisible(isStandalone);
    hostBpmLabel.setVisible(!isStandalone);
    tempoLabel.setVisible(!showPlanning);
    bpmControl.setEnabled(!sourceTempo || countsBars);
    bpmControl.setTooltip(countsBars
        ? "the source's tempo; it sets how long the added bars last"
        : sourceTempo
        ? "audio continuation follows the source audio's tempo"
        : "render tempo; drag up/down or use the wheel; double-click to type bpm");
    auto& tempoDisplay = isStandalone ? static_cast<juce::Component&>(bpmControl)
                                     : static_cast<juce::Component&>(hostBpmLabel);
    if (showPlanning)
    {
        planningLabel.setBounds(chrome.removeFromTop(16));
        auto planRow = chrome.removeFromTop(30);
        const int quarter = planRow.getWidth() / 4;
        keyRootComboBox.setBounds(planRow.removeFromLeft(quarter).reduced(2));
        keyModeComboBox.setBounds(planRow.removeFromLeft(quarter).reduced(2));
        meterComboBox.setBounds(planRow.removeFromLeft(quarter).reduced(2));
        tempoDisplay.setBounds(planRow.reduced(2));
        chrome.removeFromTop(5);
    }
    else
    {
        auto tempoRow = chrome.removeFromTop(30);
        tempoLabel.setBounds(tempoRow.removeFromLeft(48));
        tempoDisplay.setBounds(tempoRow.removeFromLeft(90).reduced(2));
        if (countsBars)
            meterComboBox.setBounds(tempoRow.removeFromLeft(90).reduced(2));
        chrome.removeFromTop(5);
    }

    // The action button stays in a footer at the bottom, and the controls
    // between it and the tempo row scroll when the panel is short.
    auto footer = chrome.removeFromBottom(ScrollingPanel::kFooterHeight);
    actionButton.setBounds(footer.withSizeKeepingCentre(footer.getWidth(), ScrollingPanel::kFooterButtonHeight)
                               .reduced(2, 0));

    contentViewport->setBounds(chrome);
    int width = juce::jmax(280, contentViewport->getWidth());
    const int naturalHeight = chromeHeight() + layoutContent(width);
    // Only reserve scrollbar space when the editor cannot fit the visible rows.
    // Measure without resizing the viewed component to a temporary tall size:
    // that made switching to MIDI scroll the prompt out of view.
    if (naturalHeight > getHeight())
        width = juce::jmax(280, width - contentViewport->getScrollBarThickness());
    const int contentHeight = layoutContent(width);
    contentComponent->setSize(width, contentHeight);
    if (contentHeight <= contentViewport->getHeight())
        contentViewport->setViewPosition(0, 0);
    if (preferredHeight != naturalHeight)
    {
        preferredHeight = naturalHeight;
        if (onLayoutHeightChanged) onLayoutHeightChanged();
    }
}

int YueyUI::layoutContent(int width)
{
    const bool continueTab = currentSubTab == SubTab::Continue;
    const bool scoreContinuation = continueTab && continuationMethod == ContinuationMethod::Score;
    const bool midi = midiActive();
    // Sized to their words, so the bar count beside them has room for its own in
    // the compact editor, where a scrollbar takes some of the row.
    const int naturalButtonWidth = isAceMusic() ? 132 : 128;
    const int fixedButtonWidth = 84;
    // Rows claim their own height; the unused bottom is never part of the viewport.
    auto area = juce::Rectangle<int>(0, 0, width, 1200).reduced(8, 4);
    promptLabel.setBounds(area.removeFromTop(16));
    auto promptRow = area.removeFromTop(32);
    auto dice = promptRow.removeFromRight(22).withHeight(22).withY(promptRow.getY() + 2);
    promptRow.removeFromRight(3);
    auto pop = promptRow.removeFromLeft(22).withHeight(22).withY(promptRow.getY() + 2);
    promptRow.removeFromLeft(3);
    createPromptEditor.setBounds(promptRow.reduced(2));
    remixPromptEditor.setBounds(promptRow.reduced(2));
    continuePromptEditor.setBounds(promptRow.reduced(2));
    createPromptPopoutButton.setBounds(pop);
    remixPromptPopoutButton.setBounds(pop);
    continuePromptPopoutButton.setBounds(pop);
    createDiceButton.setBounds(dice);
    remixDiceButton.setBounds(dice);
    continueDiceButton.setBounds(dice);

    area.removeFromTop(4);
    auto vocalRow = area.removeFromTop(28);
    // Packed so "let ACE Music plan" keeps its full width beside a scrollbar in the compact editor.
    lyricsButton.setBounds(vocalRow.removeFromLeft(56).withHeight(24).withY(vocalRow.getY() + 2));
    vocalRow.removeFromLeft(4);
    instrumentalToggle.setBounds(vocalRow.removeFromLeft(109));
    vocalRow.removeFromLeft(4);
    if (currentSubTab == SubTab::Create)
        letYueyPlanToggle.setBounds(vocalRow.removeFromLeft(isAceMusic() ? 160 : 132));
    area.removeFromTop(4);

    if (currentSubTab == SubTab::Create)
    {
        lengthLabel.setBounds(area.removeFromTop(16));
        auto lengthRow = area.removeFromTop(30);
        // With yuey not planning, we write the score, and a written score is
        // always a bar count. There is no choice to lay out, so the pair of
        // buttons goes and the combo takes their place rather than sitting
        // out to the right of a gap.
        if (createLengthIsAChoice())
        {
            naturalLengthButton.setBounds(lengthRow.removeFromLeft(naturalButtonWidth).reduced(2));
            fixedLengthButton.setBounds(lengthRow.removeFromLeft(fixedButtonWidth).reduced(2));
            createBarsComboBox.setBounds(lengthRow.reduced(2));
        }
        else
        {
            createBarsComboBox.setBounds(lengthRow.removeFromLeft(140).reduced(2));
        }
    }
    else
    {
        sourceLabel.setBounds(area.removeFromTop(16));
        auto sourceRow = area.removeFromTop(30);
        recordingSourceButton.setBounds(sourceRow.removeFromLeft(104));
        outputSourceButton.setBounds(sourceRow.removeFromLeft(88));
        midiSourceButton.setBounds(sourceRow.removeFromLeft(72));
        if (midi)
        {
            area.removeFromTop(4);
            const int gap = 8;
            const int slotWidth = (area.getWidth() - gap) / 2;
            const int slotHeight = juce::jmax(melodySlot.heightForWidth(slotWidth),
                                              chordsSlot.heightForWidth(slotWidth));
            auto slotRow = area.removeFromTop(slotHeight);
            melodySlot.setBounds(slotRow.removeFromLeft(slotWidth));
            slotRow.removeFromLeft(gap);
            chordsSlot.setBounds(slotRow);
            if (midiNote.isNotEmpty())
            {
                area.removeFromTop(2);
                midiNoteLabel.setBounds(area.removeFromTop(28));
            }
        }
        if (continueTab && !midi)
        {
            area.removeFromTop(3);
            continuationMethodLabel.setBounds(area.removeFromTop(16));
            auto methodRow = area.removeFromTop(30);
            scoreContinuationButton.setBounds(methodRow.removeFromLeft(methodRow.getWidth() / 2).reduced(2));
            audioContinuationButton.setBounds(methodRow.reduced(2));
        }
        // The instrumental adapter forces a full chord-annotated transcription,
        // so with it on there is nothing to choose and the row is only taking
        // up space.
        if (!isAceMusic() && !midi && (currentSubTab == SubTab::Remix || scoreContinuation) && !remixInstrumental)
        // same rule as updateInstrumentalState; keep the two in step
        {
            area.removeFromTop(3);
            transcriptionLabel.setBounds(area.removeFromTop(16));
            transcriptionModeComboBox.setBounds(area.removeFromTop(30).reduced(2));
        }
        if (continueTab)
        {
            area.removeFromTop(3);
            continueLengthLabel.setBounds(area.removeFromTop(16));
            auto lengthRow = area.removeFromTop(30);
            continueNaturalButton.setBounds(lengthRow.removeFromLeft(naturalButtonWidth).reduced(2));
            continueFixedButton.setBounds(lengthRow.removeFromLeft(fixedButtonWidth).reduced(2));
            continueBarsComboBox.setBounds(lengthRow.reduced(2));
        }
    }

    if (!isAceMusic())
    {
        area.removeFromTop(6);
        useLoraToggle.setBounds(area.removeFromTop(28).removeFromLeft(92));
    }
    if (loraApplies())
    {
        // The same rows carey shows under its toggle: a label column, then the control.
        area.removeFromTop(2);
        auto choiceRow = area.removeFromTop(28);
        loraLabel.setBounds(choiceRow.removeFromLeft(92));
        loraComboBox.setBounds(choiceRow.reduced(2));
        area.removeFromTop(2);
        auto strengthRow = area.removeFromTop(26);
        loraStrengthLabel.setBounds(strengthRow.removeFromLeft(92));
        loraStrengthSlider.setBounds(strengthRow.reduced(0, 2));
    }

    area.removeFromTop(4);
    auto seedRow = area.removeFromTop(28);
    useSeedToggle.setBounds(seedRow.removeFromLeft(92));
    seedRow.removeFromLeft(4);
    seedEditor.setBounds(seedRow.removeFromLeft(120).reduced(0, 2));
    lastSeedLabel.setBounds(seedRow.reduced(4, 0));

    if (!isAceMusic())
    {
        area.removeFromTop(4);
        advancedToggle.setBounds(area.removeFromTop(26).removeFromLeft(120).reduced(0, 1));
    }
    if (advancedOpen)
    {
        area.removeFromTop(2);
        auto profileRow = area.removeFromTop(28);
        samplingProfileLabel.setBounds(profileRow.removeFromLeft(92));
        samplingProfileComboBox.setBounds(profileRow.reduced(2));
        const auto layoutRow = [&area](SamplingRow& row)
        {
            area.removeFromTop(2);
            auto bounds = area.removeFromTop(26);
            row.label.setBounds(bounds.removeFromLeft(92));
            row.slider.setBounds(bounds.reduced(0, 2));
        };
        for (auto* row : { &temperatureRow, &topPRow, &topKRow, &repetitionRow, &odeStepsRow, &guidanceRow })
            layoutRow(*row);
        if (scorePlanningApplies())
        {
            area.removeFromTop(6);
            scorePlanningLabel.setBounds(area.removeFromTop(16));
            for (auto* row : { &scoreTemperatureRow, &scoreTopPRow, &scoreTopKRow })
                layoutRow(*row);
        }
    }

    area.removeFromTop(8);
    infoLabel.setBounds(area.removeFromTop(28));
    return infoLabel.getBottom() + 4;
}

juce::int64 YueyUI::getSeed() const
{
    if (!useSeedToggle.getToggleState())
        return -1;
    const auto text = seedEditor.getText().trim();
    return text.isEmpty() ? -1 : text.getLargeIntValue();
}

void YueyUI::setSeedState(bool enabled, const juce::String& seedText)
{
    useSeedToggle.setToggleState(enabled, juce::dontSendNotification);
    seedEditor.setText(seedText.trim(), false);
    seedEditor.setEnabled(enabled);
    seedEditor.setAlpha(enabled ? 1.0f : 0.45f);
}

void YueyUI::setLastSeed(const juce::String& seed)
{
    const auto trimmed = seed.trim();
    if (trimmed.isEmpty())
        return;
    lastSeed = trimmed;
    lastSeedLabel.setText("last seed: " + trimmed, juce::dontSendNotification);
    // Ready to repeat: ticking "use seed" now reruns this take. A seed the user
    // is holding is left alone.
    if (!useSeedToggle.getToggleState())
        seedEditor.setText(trimmed, false);
}

void YueyUI::addToContent(juce::Component& component)
{
    contentComponent->addAndMakeVisible(component);
}

void YueyUI::setCurrentSubTab(SubTab tab)
{
    if (currentSubTab == tab)
        return;
    currentSubTab = tab;
    updateSubTabState();
    if (onSubTabChanged) onSubTabChanged(tab);
}

void YueyUI::setContinuationMethod(ContinuationMethod method)
{
    if (continuationMethod == method)
        return;
    continuationMethod = method;
    updateSubTabState();
    if (onContinuationMethodChanged) onContinuationMethodChanged(method);
}

void YueyUI::updateSubTabState()
{
    const bool create = currentSubTab == SubTab::Create;
    const bool remix = currentSubTab == SubTab::Remix;
    const bool continuing = currentSubTab == SubTab::Continue;
    // MIDI skips transcription: the score is the file.
    const bool showTranscription = !isAceMusic() && !midiActive()
        && (remix || (continuing && continuationMethod == ContinuationMethod::Score));
    createSubTabButton.setButtonStyle(create ? CustomButton::ButtonStyle::Terry : CustomButton::ButtonStyle::Inactive);
    remixSubTabButton.setButtonStyle(remix ? CustomButton::ButtonStyle::Terry : CustomButton::ButtonStyle::Inactive);
    continueSubTabButton.setButtonStyle(continuing ? CustomButton::ButtonStyle::Terry : CustomButton::ButtonStyle::Inactive);
    createPromptEditor.setVisible(create);
    createPromptPopoutButton.setVisible(create);
    createDiceButton.setVisible(create);
    remixPromptEditor.setVisible(remix);
    remixPromptPopoutButton.setVisible(remix);
    remixDiceButton.setVisible(remix);
    continuePromptEditor.setVisible(continuing);
    continuePromptPopoutButton.setVisible(continuing);
    continueDiceButton.setVisible(continuing);

    juce::Component* createComponents[] = {
        &planningLabel, &keyRootComboBox, &keyModeComboBox, &meterComboBox,
        &lengthLabel, &naturalLengthButton, &fixedLengthButton,
        &createBarsComboBox, &letYueyPlanToggle
    };
    for (auto* component : createComponents)
        component->setVisible(create);
    juce::Component* remixComponents[] = {
        &sourceLabel, &recordingSourceButton, &outputSourceButton, &midiSourceButton,
        &transcriptionLabel, &transcriptionModeComboBox, &continuationMethodLabel,
        &scoreContinuationButton, &audioContinuationButton, &continueLengthLabel,
        &continueNaturalButton, &continueFixedButton, &continueBarsComboBox
    };
    for (auto* component : remixComponents)
        component->setVisible(!create);

    const bool midi = midiActive();
    melodySlot.setVisible(midi);
    chordsSlot.setVisible(midi);
    midiNoteLabel.setVisible(midi && midiNote.isNotEmpty());

    transcriptionLabel.setVisible(showTranscription);
    transcriptionModeComboBox.setVisible(showTranscription);
    scoreContinuationButton.setButtonStyle(continuationMethod == ContinuationMethod::Score
        ? CustomButton::ButtonStyle::Terry : CustomButton::ButtonStyle::Inactive);
    audioContinuationButton.setButtonStyle(continuationMethod == ContinuationMethod::Audio
        ? CustomButton::ButtonStyle::Terry : CustomButton::ButtonStyle::Inactive);
    instrumentalToggle.setToggleState(create ? createInstrumental : remixInstrumental,
                                       juce::dontSendNotification);
    actionButton.setButtonText(generating ? juce::String("working...")
        : create ? "create with " + modelName()
        : midi ? (continuing ? "continue from midi" : "remix from midi")
        : continuing
            ? (continuationMethod == ContinuationMethod::Audio
                ? "continue from audio" : "continue from score")
            : "transcribe + remix");
    actionButton.setEnabled(!generating
        && (create ? canCreate : remix ? canRemix : canContinue));
    updateLengthState();
    updateLoraState();
    updateInstrumentalState();
    updateSourceState();
    updateAdvancedState();
    resized();
    repaint();
}

bool YueyUI::loraApplies() const
{
    const bool audioContinuation = currentSubTab == SubTab::Continue
        && continuationMethod == ContinuationMethod::Audio && !midiActive();
    return getUseLora() && !audioContinuation;
}

// Audio continuation decodes real-audio tokens with its own adapter and
// cannot take a style, so the toggle stays but says why it does nothing
// there. The choice and its strength show only while a style applies.
void YueyUI::updateLoraState()
{
    const bool hasLoras = !loraOptionValues.isEmpty();
    const bool audioContinuation = currentSubTab == SubTab::Continue
        && continuationMethod == ContinuationMethod::Audio && !midiActive();
    useLoraToggle.setEnabled(hasLoras && !audioContinuation);
    useLoraToggle.setTooltip(!hasLoras
        ? "no trained yuey styles on this backend; train one in gary4local"
        : audioContinuation
            ? "audio continuation can't use a trained style; continue from the score instead"
            : "render with a style trained in gary4local; its training prompts feed the dice");
    loraComboBox.setEnabled(hasLoras && !audioContinuation);
    const bool applies = loraApplies();
    loraLabel.setVisible(applies);
    loraComboBox.setVisible(applies);
    loraStrengthLabel.setVisible(applies);
    loraStrengthSlider.setVisible(applies);
}

bool YueyUI::loraForcesInstrumental() const
{
    if (!loraApplies())
        return false;
    const int index = loraComboBox.getSelectedId() - 1;
    return index < 0 || index >= loraOptionForcesInstrumental.size() || loraOptionForcesInstrumental[index];
}

void YueyUI::setAvailableLoras(const juce::StringArray& names, const juce::StringArray& labels,
                               const juce::Array<bool>& forcesInstrumental)
{
    const auto previous = getSelectedLora();
    const bool wasOn = useLoraToggle.getToggleState();
    loraOptionValues.clear();
    loraOptionForcesInstrumental.clear();
    loraComboBox.clear(juce::dontSendNotification);
    for (int i = 0; i < names.size(); ++i)
    {
        loraOptionValues.add(names[i]);
        loraOptionForcesInstrumental.add(i < forcesInstrumental.size() ? forcesInstrumental[i] : true);
        const auto label = labels[i].trim();
        loraComboBox.addItem(label.isNotEmpty() ? label : names[i], i + 1);
    }
    const bool hasLoras = !loraOptionValues.isEmpty();
    loraComboBox.setTextWhenNothingSelected(hasLoras ? "select lora..." : "no loras available");
    if (hasLoras)
    {
        const int index = loraOptionValues.indexOf(previous, true);
        loraComboBox.setSelectedId(index >= 0 ? index + 1 : 1, juce::dontSendNotification);
    }
    // Not ticked over an empty list; the editor keeps the intent and sets it
    // again when a backend lists styles.
    useLoraToggle.setToggleState(wasOn && hasLoras, juce::dontSendNotification);
    updateLoraState();
    updateInstrumentalState();
}

void YueyUI::setUseLora(bool enabled)
{
    useLoraToggle.setToggleState(enabled && !loraOptionValues.isEmpty(), juce::dontSendNotification);
    updateLoraState();
    updateInstrumentalState();
}

juce::String YueyUI::getSelectedLora() const
{
    const int index = loraComboBox.getSelectedId() - 1;
    return index >= 0 && index < loraOptionValues.size() ? loraOptionValues[index] : juce::String();
}

void YueyUI::setSelectedLora(const juce::String& name)
{
    const int index = loraOptionValues.indexOf(name.trim(), true);
    if (index >= 0)
        loraComboBox.setSelectedId(index + 1, juce::dontSendNotification);
}

void YueyUI::setLoraStrength(double strength)
{
    loraStrengthSlider.setValue(juce::jlimit(0.0, 1.0, strength), juce::dontSendNotification);
}

void YueyUI::updateInfoLabel()
{
    const bool create = currentSubTab == SubTab::Create;
    const bool remix = currentSubTab == SubTab::Remix;
    const bool continuing = currentSubTab == SubTab::Continue;
    const bool midi = midiActive();
    infoLabel.setText(create
        ? isAceMusic() && !createLetYueyPlan && isKeyNone()
            ? juce::String("with no key and no plan, ACE Music writes freely from the prompt")
            : juce::String("create plans a score before rendering audio")
        : midi
            ? (continuing
                ? "your midi becomes the score; " + modelName() + " extends it, then renders all of it fresh"
                : "your midi becomes the score and is rendered as it is, with no transcription")
        : remix
            ? "remix transcribes the source score, then renders a new performance"
            : continuationMethod == ContinuationMethod::Audio
                ? isAceMusic() ? "keeps the source audio and appends to it; no score comes back with it"
                               : "stronger continuity; reconstructs the source and may reduce fidelity"
                : "default: transcribes and extends the score without codec loss",
        juce::dontSendNotification);
}

void YueyUI::updateLengthState()
{
    updateInfoLabel();
    naturalLengthButton.setButtonStyle(!createFixedBars ? CustomButton::ButtonStyle::Terry : CustomButton::ButtonStyle::Inactive);
    fixedLengthButton.setButtonStyle(createFixedBars ? CustomButton::ButtonStyle::Terry : CustomButton::ButtonStyle::Inactive);

    // "let yuey choose" is only an option when yuey is writing the score. With
    // the toggle off we write it, and what we write is always the bar count in
    // the combo, so offering a natural length would offer something that does
    // not happen. Their pick is left alone underneath, so turning planning back
    // on restores it.
    const bool creating = currentSubTab == SubTab::Create;
    const bool lengthIsAChoice = creating && createLengthIsAChoice();
    naturalLengthButton.setVisible(lengthIsAChoice);
    fixedLengthButton.setVisible(lengthIsAChoice);
    createBarsComboBox.setVisible(creating && !createsNaturalLength());

    continueNaturalButton.setButtonStyle(!continueFixedBars ? CustomButton::ButtonStyle::Terry : CustomButton::ButtonStyle::Inactive);
    continueFixedButton.setButtonStyle(continueFixedBars ? CustomButton::ButtonStyle::Terry : CustomButton::ButtonStyle::Inactive);
    const bool continuing = currentSubTab == SubTab::Continue;
    // A midi continuation is always a score continuation, so there is no method to pick.
    const bool choosesMethod = continuing && !midiActive();
    continuationMethodLabel.setVisible(choosesMethod);
    scoreContinuationButton.setVisible(choosesMethod);
    audioContinuationButton.setVisible(choosesMethod);
    continueLengthLabel.setVisible(continuing);
    continueNaturalButton.setVisible(continuing);
    continueFixedButton.setVisible(continuing);
    continueBarsComboBox.setVisible(continuing && continueFixedBars);
}

void YueyUI::updateInstrumentalState()
{
    // A style trained on the instrumental companion is instrumental: the
    // backend refuses lyrics with one and forces the instrumental path. Show
    // that rather than let the toggle say something that will not happen.
    // Their own pick stays underneath. A style trained without the companion
    // takes ordinary requests, so the toggle stays theirs.
    const bool styleForcesInstrumental = loraForcesInstrumental();
    const bool instrumental = styleForcesInstrumental
        || (currentSubTab == SubTab::Create ? createInstrumental : remixInstrumental);
    lyricsButton.setVisible(!instrumental);
    instrumentalToggle.setToggleState(instrumental, juce::dontSendNotification);
    instrumentalToggle.setEnabled(!styleForcesInstrumental);
    instrumentalToggle.setTooltip(styleForcesInstrumental
        ? "this style was trained on the instrumental companion; turn off use lora to sing"
        : "best-effort no-vocal conditioning");

    // The backend forces a full chord-annotated transcription whenever the
    // instrumental adapter is loaded, because that is what the adapter was
    // trained on. Picking "melody + chords" here did nothing in that case, so
    // the control says so instead of quietly disagreeing with the result.
    // With the instrumental adapter loaded the backend forces a full
    // chord-annotated transcription, because that is what the adapter was
    // trained on. A disabled control still asks to be read and still says
    // something about a decision that is not being made, so it goes instead.
    // Their pick is remembered and comes back with the control.
    // Matching the layout exactly: remix always transcribes, continue only when
    // it is continuing from a score. Anywhere else the row has no bounds, and a
    // visible component with stale bounds draws in the wrong place.
    // ACE Music always transcribes the whole score, so it has no such row.
    const bool transcribes = !isAceMusic() && !midiActive()
        && (currentSubTab == SubTab::Remix
            || (currentSubTab == SubTab::Continue
                && continuationMethod == ContinuationMethod::Score));
    const bool transcriptionApplies = transcribes && !instrumental;
    transcriptionLabel.setVisible(transcriptionApplies);
    transcriptionModeComboBox.setVisible(transcriptionApplies);
    transcriptionModeComboBox.setTooltip(
        "how much of the source yuey transcribes before remixing");
    transcriptionModeComboBox.setSelectedId(chosenTranscriptionModeId,
                                            juce::dontSendNotification);
    resized();
}

void YueyUI::updateSourceState()
{
    recordingSourceButton.setEnabled(recordingSourceAvailable);
    outputSourceButton.setEnabled(outputSourceAvailable);
    // With midi chosen neither audio source is: the shared audio state is left as it was.
    recordingSourceButton.setToggleState(!midiSourceSelected && audioSourceRecording, juce::dontSendNotification);
    outputSourceButton.setToggleState(!midiSourceSelected && !audioSourceRecording, juce::dontSendNotification);
    midiSourceButton.setToggleState(midiSourceSelected, juce::dontSendNotification);
}

void YueyUI::drawDiceIcon(juce::Graphics& g, juce::Rectangle<float> bounds,
                          bool isHovered, bool isPressed)
{
    juce::Colour background = Theme::Colors::Terry.withAlpha(0.9f);
    if (isPressed)
        background = Theme::Colors::Terry.brighter(0.2f);
    else if (isHovered)
        background = Theme::Colors::Terry.brighter(0.3f);

    g.setColour(background);
    g.fillRoundedRectangle(bounds, 2.0f);

    const float pipRadius = bounds.getWidth() * 0.1f;
    const float offset = bounds.getWidth() * 0.25f;
    const float cx = bounds.getCentreX();
    const float cy = bounds.getCentreY();
    g.setColour(juce::Colours::white);
    const auto drawPip = [&g, pipRadius](float x, float y)
    {
        g.fillEllipse(x - pipRadius, y - pipRadius, pipRadius * 2.0f, pipRadius * 2.0f);
    };
    drawPip(cx, cy);
    drawPip(cx - offset, cy - offset);
    drawPip(cx + offset, cy - offset);
    drawPip(cx - offset, cy + offset);
    drawPip(cx + offset, cy + offset);
}

void YueyUI::drawPopoutIcon(juce::Graphics& g, juce::Rectangle<float> bounds,
                            bool isHovered, bool isPressed)
{
    juce::Colour background = Theme::Colors::Terry.withAlpha(0.9f);
    if (isPressed)
        background = Theme::Colors::Terry.brighter(0.2f);
    else if (isHovered)
        background = Theme::Colors::Terry.brighter(0.3f);

    g.setColour(background);
    g.fillRoundedRectangle(bounds, 2.0f);
    g.setColour(juce::Colours::white);

    const auto inner = bounds.reduced(5.0f);
    const auto box = inner.withTrimmedTop(inner.getHeight() * 0.28f)
                          .withTrimmedRight(inner.getWidth() * 0.28f);
    g.drawRect(box, 1.4f);

    juce::Path arrow;
    const auto start = inner.getBottomLeft()
        + juce::Point<float>(inner.getWidth() * 0.38f, -inner.getHeight() * 0.38f);
    const auto end = inner.getTopRight();
    arrow.startNewSubPath(start);
    arrow.lineTo(end);
    arrow.lineTo(end.translated(-inner.getWidth() * 0.34f, 0.0f));
    arrow.startNewSubPath(end);
    arrow.lineTo(end.translated(0.0f, inner.getHeight() * 0.34f));
    g.strokePath(arrow, juce::PathStrokeType(1.5f, juce::PathStrokeType::curved,
                                             juce::PathStrokeType::rounded));
}

// The three boxes show one prompt, so a change in one is written to the other two. Writing
// into the box someone is typing in would move their caret, hence the guard.
void YueyUI::setCreatePrompt(const juce::String& text)
{
    if (createPromptEditor.getText() != text)
        createPromptEditor.setText(text, juce::dontSendNotification);
}

void YueyUI::setRemixPrompt(const juce::String& text)
{
    if (remixPromptEditor.getText() != text)
        remixPromptEditor.setText(text, juce::dontSendNotification);
}

void YueyUI::setContinuePrompt(const juce::String& text)
{
    if (continuePromptEditor.getText() != text)
        continuePromptEditor.setText(text, juce::dontSendNotification);
}

void YueyUI::setLyricsText(const juce::String& text)
{
    lyricsText = text;
    updateLyricsButton();
}

void YueyUI::setCreateInstrumental(bool enabled)
{
    createInstrumental = enabled;
    updateInstrumentalState();
}

void YueyUI::setCreateLetYueyPlan(bool enabled)
{
    createLetYueyPlan = enabled;
    letYueyPlanToggle.setToggleState(enabled, juce::dontSendNotification);
    updateLengthState();
    updateAdvancedState();
}

YueyUI::Sampling YueyUI::samplingPreset(const juce::String& profile)
{
    Sampling sampling;
    const auto tested = [&sampling](double temperature, double topP, int topK, double repetition)
    {
        sampling.temperature = temperature;
        sampling.topP = topP;
        sampling.topK = topK;
        sampling.repetitionPenalty = repetition;
        sampling.odeSteps = 100;
        sampling.scoreTemperature = 0.8;
        sampling.scoreTopP = 0.925;
        sampling.scoreTopK = 40;
    };
    if (profile == "balanced")
        tested(0.88, 0.96, 115, 1.20);
    else if (profile == "focused")
        tested(0.82, 0.94, 100, 1.24);
    else if (profile == "exploratory")
        tested(0.94, 0.975, 130, 1.18);
    return sampling;
}

bool YueyUI::sameSampling(const Sampling& a, const Sampling& b)
{
    const auto near = [](double x, double y) { return std::abs(x - y) < 1.0e-6; };
    return near(a.temperature, b.temperature) && near(a.topP, b.topP) && a.topK == b.topK
        && near(a.repetitionPenalty, b.repetitionPenalty) && a.odeSteps == b.odeSteps
        && near(a.guidance, b.guidance) && near(a.scoreTemperature, b.scoreTemperature)
        && near(a.scoreTopP, b.scoreTopP) && a.scoreTopK == b.scoreTopK;
}

YueyUI::Sampling YueyUI::getSampling() const
{
    Sampling sampling;
    sampling.temperature = temperatureRow.slider.getValue();
    sampling.topP = topPRow.slider.getValue();
    sampling.topK = juce::roundToInt(topKRow.slider.getValue());
    sampling.repetitionPenalty = repetitionRow.slider.getValue();
    sampling.odeSteps = juce::roundToInt(odeStepsRow.slider.getValue());
    sampling.guidance = guidanceRow.slider.getValue();
    sampling.scoreTemperature = scoreTemperatureRow.slider.getValue();
    sampling.scoreTopP = scoreTopPRow.slider.getValue();
    sampling.scoreTopK = juce::roundToInt(scoreTopKRow.slider.getValue());
    return sampling;
}

juce::String YueyUI::getSamplingProfile() const
{
    switch (samplingProfileComboBox.getSelectedId())
    {
        case 2: return "balanced";
        case 3: return "focused";
        case 4: return "exploratory";
        case 5: return "custom";
        default: return "default";
    }
}

void YueyUI::setSampling(const Sampling& sampling, const juce::String& profile)
{
    applyingSampling = true;
    temperatureRow.slider.setValue(sampling.temperature, juce::dontSendNotification);
    topPRow.slider.setValue(sampling.topP, juce::dontSendNotification);
    topKRow.slider.setValue(sampling.topK, juce::dontSendNotification);
    repetitionRow.slider.setValue(sampling.repetitionPenalty, juce::dontSendNotification);
    odeStepsRow.slider.setValue(sampling.odeSteps, juce::dontSendNotification);
    guidanceRow.slider.setValue(sampling.guidance, juce::dontSendNotification);
    scoreTemperatureRow.slider.setValue(sampling.scoreTemperature, juce::dontSendNotification);
    scoreTopPRow.slider.setValue(sampling.scoreTopP, juce::dontSendNotification);
    scoreTopKRow.slider.setValue(sampling.scoreTopK, juce::dontSendNotification);
    const int id = profile == "balanced" ? 2 : profile == "focused" ? 3 : profile == "exploratory" ? 4
        : profile == "custom" ? 5 : 1;
    samplingProfileComboBox.setSelectedId(id, juce::dontSendNotification);
    applyingSampling = false;
}

void YueyUI::samplingEdited()
{
    if (applyingSampling)
        return;
    // Back on a profile's values reads as that profile again.
    const auto current = getSampling();
    int id = 5;
    static const char* const profiles[] = { "default", "balanced", "focused", "exploratory" };
    for (int index = 0; index < 4; ++index)
        if (sameSampling(current, samplingPreset(profiles[index])))
            id = index + 1;
    samplingProfileComboBox.setSelectedId(id, juce::dontSendNotification);
    if (onSamplingChanged) onSamplingChanged();
}

void YueyUI::setAdvancedOpen(bool open)
{
    advancedOpen = open;
    advancedToggle.setButtonText(open ? juce::String::fromUTF8("advanced \xe2\x96\xbc")
                                      : juce::String::fromUTF8("advanced \xe2\x96\xb6"));
    updateAdvancedState();
    resized();
}

bool YueyUI::scorePlanningApplies() const
{
    return (currentSubTab == SubTab::Create && createLetYueyPlan)
        || (currentSubTab == SubTab::Continue && continuationMethod == ContinuationMethod::Score);
}

void YueyUI::updateAdvancedState()
{
    samplingProfileLabel.setVisible(advancedOpen);
    samplingProfileComboBox.setVisible(advancedOpen);
    for (auto* row : { &temperatureRow, &topPRow, &topKRow, &repetitionRow, &odeStepsRow, &guidanceRow })
    {
        row->label.setVisible(advancedOpen);
        row->slider.setVisible(advancedOpen);
    }
    const bool score = advancedOpen && scorePlanningApplies();
    scorePlanningLabel.setVisible(score);
    for (auto* row : { &scoreTemperatureRow, &scoreTopPRow, &scoreTopKRow })
    {
        row->label.setVisible(score);
        row->slider.setVisible(score);
    }
}

void YueyUI::setRemixInstrumental(bool enabled)
{
    remixInstrumental = enabled;
    updateInstrumentalState();
}

void YueyUI::setBpm(double bpm)
{
    if (!std::isfinite(bpm) || bpm <= 0.0)
        return;
    hostBpm = bpm;
    bpmControl.setValue(juce::jlimit(40.0, 300.0, bpm), false);
    const int decimals = juce::approximatelyEqual(bpm, std::round(bpm)) ? 0 : 2;
    hostBpmLabel.setText(juce::String(bpm, decimals) + " bpm", juce::dontSendNotification);
}

void YueyUI::setIsStandalone(bool standalone)
{
    isStandalone = standalone;
    resized();
}

juce::String YueyUI::getKey() const
{
    if (isKeyNone())
        return "none";
    return keyRootComboBox.getText().trim() + " " + keyModeComboBox.getText().trim().toLowerCase();
}

bool YueyUI::isKeyNone() const
{
    return keyRootComboBox.getSelectedId() == 1;
}

void YueyUI::setKey(const juce::String& key)
{
    const auto clean = key.trim();
    const bool minor = clean.endsWithIgnoreCase("minor") || clean.endsWith("m");
    if (clean.equalsIgnoreCase("none"))
    {
        keyRootComboBox.setSelectedId(1, juce::dontSendNotification);
        updateLengthState();
        return;
    }
    auto root = clean.upToFirstOccurrenceOf(" ", false, false).trim();
    if (root.length() > 1 && root.endsWith("m")) root = root.dropLastCharacters(1);
    const int wanted = yueyRootPitchClass(root);
    for (int i = 0; i < keyRootComboBox.getNumItems(); ++i)
        if (yueyRootPitchClass(keyRootComboBox.getItemText(i)) == wanted && wanted >= 0)
            keyRootComboBox.setSelectedItemIndex(i, juce::dontSendNotification);
    keyModeComboBox.setSelectedId(minor ? 2 : 1, juce::dontSendNotification);
    updateLengthState();
}

juce::String YueyUI::getMeter() const
{
    return meterComboBox.getText().trim();
}

void YueyUI::setMeter(const juce::String& meter)
{
    for (int i = 0; i < meterComboBox.getNumItems(); ++i)
        if (meterComboBox.getItemText(i) == meter.trim())
            meterComboBox.setSelectedItemIndex(i, juce::dontSendNotification);
}

int YueyUI::selectedNumber(const CustomComboBox& combo, int fallback)
{
    const int value = combo.getSelectedId();
    return value > 0 ? value : fallback;
}

int YueyUI::getCreateBars() const { return selectedNumber(createBarsComboBox, 16); }
int YueyUI::getContinueBars() const { return selectedNumber(continueBarsComboBox, 8); }

void YueyUI::setCreateLength(bool fixedBars, int bars)
{
    createFixedBars = fixedBars;
    createBarsComboBox.setSelectedId(bars, juce::dontSendNotification);
    updateLengthState();
}

void YueyUI::setContinueLength(bool fixedBars, int bars)
{
    continueFixedBars = fixedBars;
    continueBarsComboBox.setSelectedId(bars, juce::dontSendNotification);
    updateLengthState();
}

juce::String YueyUI::getTranscriptionMode() const
{
    return transcriptionModeComboBox.getSelectedId() == 2 ? "full" : "melody";
}

void YueyUI::setTranscriptionMode(const juce::String& mode)
{
    // Restoring a saved session is their choice arriving late, so it seeds the
    // remembered pick as well as the box.
    chosenTranscriptionModeId = mode.equalsIgnoreCase("full") ? 2 : 1;
    transcriptionModeComboBox.setSelectedId(chosenTranscriptionModeId,
                                             juce::dontSendNotification);
    updateInstrumentalState();
}

void YueyUI::setAudioSourceRecording(bool recording)
{
    // Programmatic synchronization is deliberately notification-free. The
    // editor fans the shared source state out to Terry, SA3, darius, and Yuey;
    // calling back from here would recursively re-enter that fan-out.
    audioSourceRecording = recording;
    updateSourceState();
}

void YueyUI::setAudioSourceAvailability(bool recordingAvailable, bool outputAvailable)
{
    recordingSourceAvailable = recordingAvailable;
    outputSourceAvailable = outputAvailable;
    updateSourceState();
}

void YueyUI::selectMidiSource(bool notify)
{
    midiSourceSelected = true;
    updateSubTabState();
    if (notify && onMidiSourceChanged)
        onMidiSourceChanged(true);
}

void YueyUI::setMidiSourceSelected(bool selected)
{
    midiSourceSelected = selected;
    updateSubTabState();
}

void YueyUI::showMidiEmpty(MidiLane lane)
{
    slotFor(lane).showEmpty();
    resized();
}

void YueyUI::showMidiLoaded(MidiLane lane, const juce::File& file, const juce::String& summary)
{
    slotFor(lane).showLoaded(file, summary);
    resized();
}

void YueyUI::showMidiInvalid(MidiLane lane, const juce::File& file, const juce::String& error)
{
    slotFor(lane).showInvalid(file, error);
    resized();
}

void YueyUI::setMidiNote(const juce::String& text)
{
    midiNote = text;
    midiNoteLabel.setText(text, juce::dontSendNotification);
    midiNoteLabel.setVisible(midiActive() && text.isNotEmpty());
    resized();
}

void YueyUI::setGenerateButtonEnabled(bool createEnabled, bool remixEnabled,
                                      bool continueEnabled, bool isGenerating)
{
    canCreate = createEnabled;
    canRemix = remixEnabled;
    canContinue = continueEnabled;
    generating = isGenerating;
    updateSubTabState();
}

void YueyUI::selectCreateLength(bool fixedBars, bool notify)
{
    createFixedBars = fixedBars;
    updateLengthState();
    resized();
    if (notify && onPlanningChanged) onPlanningChanged();
}

void YueyUI::selectContinueLength(bool fixedBars, bool notify)
{
    continueFixedBars = fixedBars;
    updateLengthState();
    resized();
    if (notify && onPlanningChanged) onPlanningChanged();
}

void YueyUI::openPromptPopout(PromptTarget target)
{
    juce::Component::SafePointer<YueyUI> safeThis(this);
    auto* source = target == PromptTarget::Create ? &createPromptEditor
        : target == PromptTarget::Remix ? &remixPromptEditor : &continuePromptEditor;
    const auto heading = target == PromptTarget::Create ? juce::String("create prompt")
        : target == PromptTarget::Remix ? juce::String("remix prompt")
        : juce::String("continuation prompt");
    auto* content = new TextPopoutContent(
        heading,
        source->getText(), source->getTextToShowWhenEmpty(),
        [safeThis, target](const juce::String& text)
        {
            if (safeThis == nullptr) return;
            auto& editor = target == PromptTarget::Create ? safeThis->createPromptEditor
                : target == PromptTarget::Remix ? safeThis->remixPromptEditor
                : safeThis->continuePromptEditor;
            if (editor.getText() != text)
                editor.setText(text, juce::sendNotification);
        });

    juce::DialogWindow::LaunchOptions options;
    options.content.setOwned(content);
    options.content->setSize(560, 300);
    options.dialogTitle = modelName() + " prompt";
    options.dialogBackgroundColour = juce::Colour(0xff1e1e1e);
    options.escapeKeyTriggersCloseButton = true;
    options.useNativeTitleBar = true;
    options.resizable = true;
    options.useBottomRightCornerResizer = true;
    options.componentToCentreAround = this;
    if (auto* window = options.launchAsync())
    {
        auxiliaryWindows.emplace_back(window);
        window->setResizeLimits(380, 220, 1000, 800);
    }
}

void YueyUI::openLyricsPopout()
{
    juce::Component::SafePointer<YueyUI> safeThis(this);
    auto* content = new LyricsPopoutContent(lyricsText,
        isAceMusic() ? "shared with ACE-Step and yuey" : "shared with carey; SheetSage2 hears melody, not words",
        isAceMusic() ? lyricsLanguage : juce::String(),
        [safeThis](const juce::String& text, const juce::String& language)
    {
        if (safeThis == nullptr) return;
        safeThis->lyricsText = text;
        safeThis->updateLyricsButton();
        if (safeThis->onLyricsChanged) safeThis->onLyricsChanged(text);
        if (language.isEmpty()) return;
        safeThis->lyricsLanguage = language;
        if (safeThis->onLyricsLanguageChanged) safeThis->onLyricsLanguageChanged(language);
    });

    juce::DialogWindow::LaunchOptions options;
    options.content.setOwned(content);
    options.content->setSize(560, 360);
    options.dialogTitle = "shared lyrics";
    options.dialogBackgroundColour = juce::Colour(0xff1e1e1e);
    options.escapeKeyTriggersCloseButton = true;
    options.useNativeTitleBar = true;
    options.resizable = true;
    options.useBottomRightCornerResizer = true;
    options.componentToCentreAround = this;
    if (auto* window = options.launchAsync())
    {
        auxiliaryWindows.emplace_back(window);
        window->setResizeLimits(420, 260, 1000, 900);
    }
}

void YueyUI::updateLyricsButton()
{
    lyricsButton.setButtonText(lyricsText.trim().isEmpty() ? "lyrics" : "lyrics*");
}

void YueyUI::closeAuxiliaryWindows()
{
    for (auto& window : auxiliaryWindows)
        if (window != nullptr) window->exitModalState(0);
    auxiliaryWindows.clear();
}

void YueyUI::setNaturalLengthCeiling(double seconds)
{
    naturalLengthCeiling = seconds;

    const auto clock = [](double value)
    {
        const int whole = juce::roundToInt(value);
        return juce::String(whole / 60) + ":" + juce::String(whole % 60).paddedLeft('0', 2);
    };

    juce::String createTip = modelName() + " picks the form and the length";
    juce::String continueTip = modelName() + " picks how far to carry the source";

    if (seconds > 0.0)
    {
        // The ceiling holds the score, not the audio, so a capped song still
        // ends on its own terms rather than stopping partway.
        createTip += ", up to " + clock(seconds) + " on this backend";
        // A continuation's length comes from the audio it extends, so the
        // create ceiling deliberately does not apply to it.
        // ACE Music's holds the source and what it adds together.
        continueTip += isAceMusic() ? ", up to " + clock(seconds) + " in all"
                                    : "; a continuation isn't held to the " + clock(seconds) + " limit";
    }
    else if (seconds == 0.0)
    {
        createTip += ", with no limit on this backend";
    }

    naturalLengthButton.setTooltip(createTip);
    continueNaturalButton.setTooltip(continueTip);
}

void YueyUI::applyPlanMetadata(const juce::String& abc, bool adoptTempo)
{
    const auto shape = yuey::readScoreShape(abc);
    juce::StringArray lines;
    lines.addLines(abc);
    for (const auto& raw : lines)
    {
        const auto line = raw.trim();
        if (line.startsWith("Q:"))
        {
            const auto rhs = line.fromFirstOccurrenceOf("=", false, false).trim();
            if (adoptTempo && rhs.containsOnly("0123456789."))
                setBpm(shape.pairedSevens ? shape.musicalBpm() : rhs.getDoubleValue());
        }
        else if (line.startsWith("M:"))
        {
            setMeter(shape.pairedSevens ? juce::String("7/8") : line.substring(2).trim());
        }
        else if (line.startsWith("K:") && !isKeyNone())
        {
            // "none" is a choice to send no score; a remix's key does not
            // overrule it.
            auto key = line.substring(2).trim();
            const bool minor = key.endsWith("m");
            if (minor) key = key.dropLastCharacters(1) + " minor";
            else key += " major";
            setKey(key);
        }
    }
}
