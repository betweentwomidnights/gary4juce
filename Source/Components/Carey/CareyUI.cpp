// SPDX-FileCopyrightText: 2025-2026 Kevin Griffing
// SPDX-License-Identifier: AGPL-3.0-only

#include "CareyUI.h"
#include "../Yuey/YueyUI.h"
#include "../../Utils/ScrollingPanel.h"
#include "../../Yuey/YueyMidiImport.h"

#include <optional>

namespace
{
void drawDiceIcon(juce::Graphics&, juce::Rectangle<float>, bool isHovered, bool isPressed);
void drawPopoutIcon(juce::Graphics&, juce::Rectangle<float>, bool isHovered, bool isPressed);

constexpr const char* aceMusicPrompts[] = {
    "Late-night jazz trio with brushed snare, walking upright bass and warm piano voicings. Start the swing groove on the first downbeat.",
    "Motorik indie rock with clean interlocking guitars, melodic bass and dry live drums. Add a brighter guitar harmony in the second section.",
    "Dusty boom bap with a syncopated kick, crisp snare and chopped electric piano. Keep the bass in the pocket and leave space in the verse.",
    "French house groove with filtered funk guitar, rubbery bass and a steady four-on-the-floor kick. Open up the filter for the chorus.",
    "Dub reggae with a deep melodic bass line, offbeat organ and rimshot. Leave room around the beat for short tape echoes.",
    "Dream pop with chorus guitar, soft drum machine and hazy analog pads. Bring in a countermelody as the arrangement opens up.",
    "Broken-beat soul with Rhodes, syncopated live drums and warm electric bass. Let the chords turn over on clear bar lines.",
    "Minimal synthwave with an arpeggiated bass, gated snare and a clear lead motif. Build a second layer over the same pulse.",
    "Chamber folk with fingerpicked acoustic guitar, pizzicato cello and hand percussion. Introduce the rhythm immediately and keep a steady pace.",
    "Cinematic downtempo with felt piano, low strings and a sparse kick. Build from a simple repeated motif to wider chord voicings.",
    "Afrobeat with interlocking clean guitar, live percussion, melodic bass and short horn answers. Let the groove lead the arrangement.",
    "Liquid drum and bass with soft electric piano, rounded sub bass and a rolling breakbeat. Keep the drums tight under the changing chords."
};
}

AceMusicUI::AceMusicUI()
{
    YueyUI::populateKeyMenus(keyRoot, keyMode);
    for (const auto* item : { "4/4", "3/4", "6/8", "12/8", "5/4", "7/8" })
        meter.addItem(item, meter.getNumItems() + 1);
    meter.setSelectedId(1, juce::dontSendNotification);
    for (const int count : { 2, 4, 8, 16, 32, 64 })
        bars.addItem(juce::String(count), count);
    bars.setSelectedId(8, juce::dontSendNotification);
    keyRoot.onChange = [this] { updateControls(); };
    planning.setTooltip("Have Flash write an ABC score using your tempo and key. When off, a selected key uses the same chord progressions as YuE.");
    planning.onClick = [this] { updateControls(); };
    instrumental.setToggleState(true, juce::dontSendNotification);
    instrumental.onClick = [this] { updateControls(); };
    bpm.setRange(40.0, 300.0, 0.01);
    bpm.setValue(120.0, false);
    hostTempo.setTooltip("Project tempo. Change it in the DAW.");
    hostTempo.setJustificationType(juce::Justification::centred);
    hostBpm = 0.0;
    setHostBpm(120.0);
    keyLabel.setText("key / scale", juce::dontSendNotification);
    meterLabel.setText("meter", juce::dontSendNotification);
    barsLabel.setText("bars", juce::dontSendNotification);
    tempoLabel.setText("bpm", juce::dontSendNotification);
    promptLabel.setText("prompt", juce::dontSendNotification);
    promptLabel.setFont(juce::FontOptions(12.0f));
    prompt.setMultiLine(false);
    prompt.setReturnKeyStartsNewLine(false);
    prompt.setScrollbarsShown(false);
    prompt.setTextToShowWhenEmpty("describe the music...", Theme::Colors::TextSecondary);
    prompt.onTextChange = [this] { setPromptText(prompt.getText()); };
    promptPopoutButton.setButtonStyle(CustomButton::ButtonStyle::Terry);
    promptPopoutButton.setTitle("Open full prompt editor");
    promptPopoutButton.setTooltip("open full prompt editor");
    promptPopoutButton.onClick = [this] { openPromptPopout(); };
    promptPopoutButton.onPaint = [this](juce::Graphics& g, juce::Rectangle<int> bounds)
    {
        drawPopoutIcon(g, bounds.toFloat().reduced(2.0f), promptPopoutButton.isMouseOver(), promptPopoutButton.isDown());
    };
    diceButton.setButtonStyle(CustomButton::ButtonStyle::Terry);
    diceButton.setTitle("Roll an ACE Music prompt");
    diceButton.setTooltip("roll an ACE Music prompt");
    diceButton.onClick = [this] { rollPrompt(); };
    diceButton.onPaint = [this](juce::Graphics& g, juce::Rectangle<int> bounds)
    {
        drawDiceIcon(g, bounds.toFloat().reduced(2.0f), diceButton.isMouseOver(), diceButton.isDown());
    };
    lyricsButton.setButtonStyle(CustomButton::ButtonStyle::Terry);
    lyricsButton.setTooltip("edit lyrics and language. turn off instrumental to use them.");
    lyricsButton.onClick = [this] { openLyricsEditor(); };
    const auto setupTab = [this](CustomButton& button, const juce::String& label, Action selected)
    {
        button.setButtonText(label);
        button.onClick = [this, selected] { setAction(selected); };
        addAndMakeVisible(button);
    };
    setupTab(generateTab, "generate", Action::Generate);
    setupTab(remixTab, "remix", Action::Remix);
    setupTab(continueTab, "continue", Action::Continue);
    actionButton.setButtonStyle(CustomButton::ButtonStyle::Standard);
    actionButton.onClick = [this] { if (onGenerate) onGenerate(); };
    addAndMakeVisible(actionButton);

    sourceLabel.setText("source", juce::dontSendNotification);
    for (auto* button : { &recordingButton, &outputButton })
    {
        button->setRadioGroupId(4110);
        button->setColour(juce::ToggleButton::tickColourId, Theme::Colors::Terry);
        button->onClick = [this, button]
        {
            recordingSource = button == &recordingButton;
            updateControls();
            if (onStateChanged) onStateChanged();
        };
    }
    audioContinuationButton.setButtonText("from audio");
    audioContinuationButton.setTooltip("keep the source waveform and append new audio");
    scoreContinuationButton.setButtonText("from score");
    scoreContinuationButton.setTooltip("transcribe the source with SheetSage2, extend its score, and render a new performance");
    for (auto* button : { &audioContinuationButton, &scoreContinuationButton })
        button->onClick = [this, button]
        {
            scoreContinuation = button == &scoreContinuationButton;
            updateControls();
            if (onStateChanged) onStateChanged();
        };
    naturalLengthButton.setButtonText("let ACE Music choose");
    naturalLengthButton.setTooltip("let the model end the render up to the server's natural length limit, including any source audio. The default is 2:00.");
    fixedLengthButton.setButtonText("fixed bars");
    fixedLengthButton.setTooltip("use the selected bar count for the duration");
    for (auto* button : { &naturalLengthButton, &fixedLengthButton })
        button->onClick = [this, button]
        {
            auto& natural = action == Action::Continue ? naturalContinueLength : naturalGenerateLength;
            natural = button == &naturalLengthButton;
            updateControls();
            if (onStateChanged) onStateChanged();
        };
    scoreButton.setButtonStyle(CustomButton::ButtonStyle::Terry);
    scoreButton.setTooltip("edit an ABC score or import a melody or chord MIDI clip");
    scoreButton.onClick = [this] { openScoreEditor(); };

    viewport.setViewedComponent(&content, false);
    viewport.setScrollBarsShown(true, false);
    scrollbarLookAndFeel.setScrollbarAccentColour(Theme::Colors::Terry);
    viewport.getVerticalScrollBar().setLookAndFeel(&scrollbarLookAndFeel);
    addAndMakeVisible(viewport);
    for (auto* child : { static_cast<juce::Component*>(&prompt), static_cast<juce::Component*>(&promptLabel),
                        static_cast<juce::Component*>(&promptPopoutButton), static_cast<juce::Component*>(&diceButton),
                        static_cast<juce::Component*>(&lyricsButton), static_cast<juce::Component*>(&planning),
                        static_cast<juce::Component*>(&instrumental), static_cast<juce::Component*>(&sourceLabel),
                        static_cast<juce::Component*>(&recordingButton), static_cast<juce::Component*>(&outputButton),
                        static_cast<juce::Component*>(&audioContinuationButton), static_cast<juce::Component*>(&scoreContinuationButton),
                        static_cast<juce::Component*>(&naturalLengthButton), static_cast<juce::Component*>(&fixedLengthButton),
                        static_cast<juce::Component*>(&scoreButton) })
        content.addAndMakeVisible(*child);
    for (auto* child : { static_cast<juce::Component*>(&keyRoot), static_cast<juce::Component*>(&keyMode),
                        static_cast<juce::Component*>(&meter), static_cast<juce::Component*>(&bars),
                        static_cast<juce::Component*>(&bpm), static_cast<juce::Component*>(&hostTempo),
                        static_cast<juce::Component*>(&keyLabel), static_cast<juce::Component*>(&meterLabel),
                        static_cast<juce::Component*>(&barsLabel), static_cast<juce::Component*>(&tempoLabel) })
        addAndMakeVisible(*child);
    updateControls();
}

AceMusicUI::~AceMusicUI()
{
    if (promptWindow != nullptr) promptWindow->exitModalState(0);
    if (lyricsWindow != nullptr) lyricsWindow->exitModalState(0);
    if (scoreWindow != nullptr) scoreWindow->exitModalState(0);
    viewport.getVerticalScrollBar().setLookAndFeel(nullptr);
    viewport.setViewedComponent(nullptr);
}

void AceMusicUI::resized()
{
    auto chrome = getLocalBounds().reduced(8, 4);
    auto tabs = chrome.removeFromTop(28);
    const int tabWidth = tabs.getWidth() / 3;
    generateTab.setBounds(tabs.removeFromLeft(tabWidth).reduced(2));
    remixTab.setBounds(tabs.removeFromLeft(tabWidth).reduced(2));
    continueTab.setBounds(tabs.reduced(2));
    chrome.removeFromTop(5);

    const bool fixedLength = !usesNaturalLength();
    if (action == Action::Generate || (action == Action::Continue && fixedLength))
    {
        auto labels = chrome.removeFromTop(16);
        auto options = chrome.removeFromTop(30);
        const int column = options.getWidth() / ((action == Action::Generate ? 4 : 2) + (fixedLength ? 1 : 0));
        tempoLabel.setBounds(labels.removeFromLeft(column));
        const auto tempo = options.removeFromLeft(column).reduced(2);
        bpm.setBounds(tempo);
        hostTempo.setBounds(tempo);
        if (action == Action::Generate)
        {
            keyLabel.setBounds(labels.removeFromLeft(2 * column));
            keyRoot.setBounds(options.removeFromLeft(column).reduced(2));
            keyMode.setBounds(options.removeFromLeft(column).reduced(2));
        }
        meterLabel.setBounds(fixedLength ? labels.removeFromLeft(column) : labels);
        meter.setBounds((fixedLength ? options.removeFromLeft(column) : options).reduced(2));
        if (fixedLength)
        {
            barsLabel.setBounds(labels);
            bars.setBounds(options.reduced(2));
        }
    }

    auto footer = chrome.removeFromBottom(ScrollingPanel::kFooterHeight);
    actionButton.setBounds(footer.withSizeKeepingCentre(footer.getWidth(), ScrollingPanel::kFooterButtonHeight).reduced(2, 0));
    viewport.setBounds(chrome);
    ScrollingPanel::fitContent(viewport, content, [this](int width) { return layoutContent(width); });
}

int AceMusicUI::layoutContent(int width)
{
    auto area = juce::Rectangle<int>(0, 0, width, 240).reduced(2, 0);
    promptLabel.setBounds(area.removeFromTop(18));
    auto row = area.removeFromTop(28);
    promptPopoutButton.setBounds(row.removeFromLeft(22).withSizeKeepingCentre(22, 22));
    row.removeFromLeft(4);
    diceButton.setBounds(row.removeFromRight(22).withSizeKeepingCentre(22, 22));
    row.removeFromRight(4);
    prompt.setBounds(row.reduced(0, 1));
    area.removeFromTop(4);
    auto toggles = area.removeFromTop(28);
    lyricsButton.setBounds(toggles.removeFromLeft(64).reduced(2));
    instrumental.setBounds(toggles.removeFromLeft(116));
    if (action == Action::Generate)
        planning.setBounds(toggles.removeFromLeft(168));
    if (canChooseLength())
    {
        auto length = area.removeFromTop(30);
        naturalLengthButton.setBounds(length.removeFromLeft(150).reduced(2));
        fixedLengthButton.setBounds(length.removeFromLeft(100).reduced(2));
    }
    if (action != Action::Generate)
    {
        sourceLabel.setBounds(area.removeFromTop(16));
        auto sources = area.removeFromTop(28);
        recordingButton.setBounds(sources.removeFromLeft(104));
        outputButton.setBounds(sources.removeFromLeft(100));
    }
    if (action == Action::Continue)
    {
        auto methods = area.removeFromTop(30);
        audioContinuationButton.setBounds(methods.removeFromLeft(108).reduced(2));
        scoreContinuationButton.setBounds(methods.removeFromLeft(108).reduced(2));
    }
    if (scoreButton.isVisible())
        scoreButton.setBounds(area.removeFromTop(28).removeFromLeft(180).reduced(2));
    return area.getY() + 4;
}

void AceMusicUI::setHostBpm(double value)
{
    if (!(value > 0.0) || juce::approximatelyEqual(hostBpm, value))
        return;
    hostBpm = value;
    const int decimals = juce::approximatelyEqual(value, std::round(value)) ? 0 : 2;
    hostTempo.setText(juce::String(value, decimals), juce::dontSendNotification);
}

void AceMusicUI::setGenerationAvailable(bool available, bool running)
{
    if (online == available && generating == running)
        return;
    online = available;
    generating = running;
    updateControls();
}

void AceMusicUI::setAudioSourceAvailability(bool recording, bool output)
{
    if (hasRecording == recording && hasOutput == output)
        return;
    hasRecording = recording;
    hasOutput = output;
    updateControls();
}

void AceMusicUI::setRenderedScore(const juce::String& abc)
{
    if (abc.trim().isEmpty())
        return;
    renderedScore = abc;
    updateControls();
    if (onStateChanged) onStateChanged();
}

void AceMusicUI::setAction(Action next)
{
    action = next;
    viewport.setViewPosition(0, 0);
    updateControls();
    if (onStateChanged) onStateChanged();
}

bool AceMusicUI::canChooseLength() const
{
    return action == Action::Continue
        || (action == Action::Generate && inputScore.isEmpty() && (getModelPlanning() || getKey() == "none"));
}

bool AceMusicUI::usesNaturalLength() const
{
    return canChooseLength() && (action == Action::Continue ? naturalContinueLength : naturalGenerateLength);
}

void AceMusicUI::updateControls()
{
    const bool creating = action == Action::Generate;
    const bool continuing = action == Action::Continue;
    const bool hasScore = creating && inputScore.isNotEmpty();
    const bool naturalLength = usesNaturalLength();
    const bool showTiming = creating || (continuing && !naturalLength);
    const auto selected = CustomButton::ButtonStyle::Standard;
    const auto unselected = CustomButton::ButtonStyle::Inactive;
    generateTab.setButtonStyle(creating ? selected : unselected);
    remixTab.setButtonStyle(action == Action::Remix ? selected : unselected);
    continueTab.setButtonStyle(continuing ? selected : unselected);
    for (auto* control : { static_cast<juce::Component*>(&keyRoot), static_cast<juce::Component*>(&keyMode),
                          static_cast<juce::Component*>(&keyLabel), static_cast<juce::Component*>(&planning) })
        control->setVisible(creating);
    for (auto* control : { static_cast<juce::Component*>(&tempoLabel), static_cast<juce::Component*>(&meter),
                          static_cast<juce::Component*>(&meterLabel) })
        control->setVisible(showTiming);
    bars.setVisible(showTiming && !naturalLength);
    barsLabel.setVisible(showTiming && !naturalLength);
    for (auto* control : { static_cast<juce::Component*>(&sourceLabel), static_cast<juce::Component*>(&recordingButton),
                          static_cast<juce::Component*>(&outputButton) })
        control->setVisible(!creating);
    bpm.setVisible(showTiming && standalone);
    hostTempo.setVisible(showTiming && !standalone);
    barsLabel.setText(continuing ? "bars to add" : "bars", juce::dontSendNotification);
    keyRoot.setEnabled(!hasScore);
    keyMode.setEnabled(!hasScore && keyRoot.getSelectedId() != 1);
    meter.setEnabled(!hasScore);
    bars.setEnabled(!hasScore);
    bpm.setEnabled(!hasScore);
    planning.setEnabled(!hasScore);
    lyricsButton.setButtonText(getLyrics().isEmpty() ? "lyrics" : "lyrics*");
    recordingButton.setToggleState(recordingSource, juce::dontSendNotification);
    outputButton.setToggleState(!recordingSource, juce::dontSendNotification);
    recordingButton.setEnabled(hasRecording);
    outputButton.setEnabled(hasOutput);
    audioContinuationButton.setVisible(continuing);
    scoreContinuationButton.setVisible(continuing);
    audioContinuationButton.setButtonStyle(scoreContinuation ? unselected : selected);
    scoreContinuationButton.setButtonStyle(scoreContinuation ? selected : unselected);
    naturalLengthButton.setVisible(canChooseLength());
    fixedLengthButton.setVisible(canChooseLength());
    naturalLengthButton.setButtonStyle(naturalLength ? CustomButton::ButtonStyle::Terry : unselected);
    fixedLengthButton.setButtonStyle(naturalLength ? unselected : CustomButton::ButtonStyle::Terry);
    bars.setTooltip(continuing ? "length to add at the selected BPM and meter" : juce::String());
    scoreButton.setVisible(creating || ((!continuing || scoreContinuation) && renderedScore.isNotEmpty()));
    scoreButton.setButtonText(creating ? (hasScore ? "edit active score" : "score / import MIDI") : "edit last score");
    const bool sourceReady = creating || (recordingSource ? hasRecording : hasOutput);
    actionButton.setEnabled(online && !generating && sourceReady && getPrompt().isNotEmpty());
    actionButton.setButtonText(creating ? (hasScore ? "render score" : "generate") : continuing ? "continue" : "score remix");
    actionButton.setTooltip(!online ? "Start ACE Music in gary4local using the local backend."
        : !sourceReady ? (recordingSource ? "record or import audio first" : "generate or load output audio first")
        : continuing ? (scoreContinuation ? scoreContinuationButton.getTooltip() : audioContinuationButton.getTooltip())
        : creating ? juce::String() : "transcribe the source and perform its score in the prompted style");
    resized();
}

juce::String AceMusicUI::getKey() const { return YueyUI::selectedKey(keyRoot, keyMode); }

double AceMusicUI::getBpm() const { return standalone ? bpm.getValue() : hostBpm; }

juce::var AceMusicUI::saveState() const
{
    auto state = std::make_unique<juce::DynamicObject>();
    state->setProperty("prompt", getPrompt());
    state->setProperty("lyrics", getLyrics());
    state->setProperty("language", lyricsLanguage);
    state->setProperty("key", getKey());
    state->setProperty("bpm", bpm.getValue());
    state->setProperty("meter", meter.getSelectedId());
    state->setProperty("bars", getBars());
    state->setProperty("plan", getModelPlanning());
    state->setProperty("instrumental", getInstrumental());
    state->setProperty("audioSource", recordingSource ? 1 : 2);
    state->setProperty("scoreContinuation", scoreContinuation);
    state->setProperty("naturalGenerateLength", naturalGenerateLength);
    state->setProperty("naturalContinueLength", naturalContinueLength);
    state->setProperty("action", static_cast<int>(action));
    state->setProperty("inputScore", inputScore);
    state->setProperty("renderedScore", renderedScore);
    return state.release();
}

void AceMusicUI::restoreState(const juce::var& value)
{
    const auto* state = value.getDynamicObject();
    if (state == nullptr)
        return;
    lyricsText = state->getProperty("lyrics").toString();
    lyricsLanguage = state->getProperty("language").toString();
    YueyUI::selectKey(keyRoot, keyMode, state->getProperty("key").toString());
    bpm.setValue(static_cast<double>(state->getProperty("bpm")), false);
    meter.setSelectedId(static_cast<int>(state->getProperty("meter")), juce::dontSendNotification);
    bars.setSelectedId(static_cast<int>(state->getProperty("bars")), juce::dontSendNotification);
    planning.setToggleState(static_cast<bool>(state->getProperty("plan")), juce::dontSendNotification);
    instrumental.setToggleState(static_cast<bool>(state->getProperty("instrumental")), juce::dontSendNotification);
    recordingSource = static_cast<int>(state->getProperty("audioSource")) != 2;
    scoreContinuation = static_cast<bool>(state->getProperty("scoreContinuation"));
    naturalGenerateLength = static_cast<bool>(state->getProperty("naturalGenerateLength"));
    naturalContinueLength = static_cast<bool>(state->getProperty("naturalContinueLength"));
    inputScore = state->getProperty("inputScore").toString();
    renderedScore = state->getProperty("renderedScore").toString();
    const int savedAction = static_cast<int>(state->getProperty("action"));
    action = savedAction == static_cast<int>(Action::Continue) ? Action::Continue
        : savedAction == static_cast<int>(Action::Remix) ? Action::Remix : Action::Generate;
    setPromptText(state->getProperty("prompt").toString());
}

namespace
{
class CareyLyricsDialogContent : public juce::Component
{
public:
    explicit CareyLyricsDialogContent(const juce::String& initialText,
                                      const juce::String& initialLanguage,
                                      std::function<void(const juce::String&, const juce::String&)> onSaveCallback,
                                      bool allowAutomatic = false)
        : onSave(std::move(onSaveCallback))
    {
        titleLabel.setText("lyrics (optional)", juce::dontSendNotification);
        titleLabel.setFont(juce::FontOptions(13.0f, juce::Font::bold));
        titleLabel.setColour(juce::Label::textColourId, juce::Colours::white);
        titleLabel.setJustificationType(juce::Justification::centredLeft);
        addAndMakeVisible(titleLabel);

        hintLabel.setText("use one line per phrase - write lyrics in the selected language", juce::dontSendNotification);
        hintLabel.setFont(juce::FontOptions(11.0f));
        hintLabel.setColour(juce::Label::textColourId, juce::Colour(0xffaaaaaa));
        hintLabel.setJustificationType(juce::Justification::centredLeft);
        addAndMakeVisible(hintLabel);

        lyricsEditor.setMultiLine(true);
        lyricsEditor.setReturnKeyStartsNewLine(true);
        lyricsEditor.setScrollbarsShown(true);
        lyricsEditor.setText(initialText, juce::dontSendNotification);
        lyricsEditor.setTextToShowWhenEmpty("leave blank for wordless generation", juce::Colour(0xff666666));
        addAndMakeVisible(lyricsEditor);

        languageLabel.setText("language", juce::dontSendNotification);
        languageLabel.setFont(juce::FontOptions(11.0f));
        languageLabel.setColour(juce::Label::textColourId, juce::Colour(0xffaaaaaa));
        languageLabel.setJustificationType(juce::Justification::centredLeft);
        addAndMakeVisible(languageLabel);

        if (allowAutomatic)
        {
            languageCodes.add(juce::String());
            languageComboBox.addItem("Auto", 1);
        }
        initializeLanguageOptions();
        const int langIdx = languageCodes.indexOf(initialLanguage);
        if (langIdx >= 0)
            languageComboBox.setSelectedId(langIdx + 1, juce::dontSendNotification);
        else
            languageComboBox.setSelectedId(1, juce::dontSendNotification);
        addAndMakeVisible(languageComboBox);

        cancelButton.setButtonText("cancel");
        cancelButton.setButtonStyle(CustomButton::ButtonStyle::Standard);
        cancelButton.onClick = [this]() { closeDialog(); };
        addAndMakeVisible(cancelButton);

        saveButton.setButtonText("save");
        saveButton.setButtonStyle(CustomButton::ButtonStyle::Terry);
        saveButton.onClick = [this]()
        {
            if (onSave)
            {
                const int selectedIdx = languageComboBox.getSelectedId() - 1;
                const juce::String langCode = (selectedIdx >= 0 && selectedIdx < languageCodes.size())
                    ? languageCodes[selectedIdx] : "en";
                onSave(lyricsEditor.getText(), langCode);
            }
            closeDialog();
        };
        addAndMakeVisible(saveButton);
    }

    void resized() override
    {
        auto area = getLocalBounds().reduced(10);
        titleLabel.setBounds(area.removeFromTop(20));
        hintLabel.setBounds(area.removeFromTop(16));
        area.removeFromTop(8);

        auto buttonRow = area.removeFromBottom(34);
        auto saveBounds = buttonRow.removeFromRight(96);
        buttonRow.removeFromRight(8);
        auto cancelBounds = buttonRow.removeFromRight(96);
        saveButton.setBounds(saveBounds);
        cancelButton.setBounds(cancelBounds);

        area.removeFromBottom(8);

        auto langRow = area.removeFromBottom(26);
        languageLabel.setBounds(langRow.removeFromLeft(60));
        languageComboBox.setBounds(langRow.removeFromLeft(160));

        area.removeFromBottom(6);
        lyricsEditor.setBounds(area);
    }

private:
    void closeDialog()
    {
        if (auto* dialog = findParentComponentOfClass<juce::DialogWindow>())
            dialog->exitModalState(0);
    }

    void initializeLanguageOptions()
    {
        struct LangEntry { const char* code; const char* name; };
        const LangEntry languages[] = {
            { "en", "English" }, { "ar", "Arabic" }, { "az", "Azerbaijani" }, { "bn", "Bengali" },
            { "bg", "Bulgarian" }, { "yue", "Cantonese" }, { "ca", "Catalan" }, { "zh", "Chinese" },
            { "hr", "Croatian" }, { "cs", "Czech" }, { "da", "Danish" }, { "nl", "Dutch" },
            { "fi", "Finnish" }, { "fr", "French" }, { "de", "German" }, { "el", "Greek" },
            { "ht", "Haitian Creole" }, { "he", "Hebrew" }, { "hi", "Hindi" }, { "hu", "Hungarian" },
            { "is", "Icelandic" }, { "id", "Indonesian" }, { "it", "Italian" }, { "ja", "Japanese" },
            { "ko", "Korean" }, { "la", "Latin" }, { "lt", "Lithuanian" }, { "ms", "Malay" },
            { "ne", "Nepali" }, { "no", "Norwegian" }, { "fa", "Persian" }, { "pl", "Polish" },
            { "pt", "Portuguese" }, { "pa", "Punjabi" }, { "ro", "Romanian" }, { "ru", "Russian" },
            { "sa", "Sanskrit" }, { "sr", "Serbian" }, { "sk", "Slovak" }, { "es", "Spanish" },
            { "sw", "Swahili" }, { "sv", "Swedish" }, { "tl", "Tagalog" }, { "ta", "Tamil" },
            { "te", "Telugu" }, { "th", "Thai" }, { "tr", "Turkish" }, { "uk", "Ukrainian" },
            { "ur", "Urdu" }, { "vi", "Vietnamese" },
        };

        for (int i = 0; i < (int) (sizeof(languages) / sizeof(languages[0])); ++i)
        {
            languageCodes.add(languages[i].code);
            languageComboBox.addItem(languages[i].name, languageCodes.size());
        }
    }

    std::function<void(const juce::String&, const juce::String&)> onSave;
    juce::Label titleLabel;
    juce::Label hintLabel;
    CustomTextEditor lyricsEditor;
    juce::Label languageLabel;
    CustomComboBox languageComboBox;
    juce::StringArray languageCodes;
    CustomButton cancelButton;
    CustomButton saveButton;
};

class CareyCaptionPopoutContent : public juce::Component
{
public:
    CareyCaptionPopoutContent(const juce::String& initialText,
                              const juce::String& placeholderText,
                              std::function<void(const juce::String&)> onTextChangedCallback,
                              std::function<void()> onDiceRequestedCallback,
                              std::function<void(juce::Graphics&, juce::Rectangle<int>, bool, bool)> drawDiceCallback,
                              const juce::String& heading = "caption",
                              const juce::String& hint = "full carey caption")
        : onTextChanged(std::move(onTextChangedCallback)),
          onDiceRequested(std::move(onDiceRequestedCallback)),
          drawDice(std::move(drawDiceCallback))
    {
        captionLabel.setText(heading, juce::dontSendNotification);
        captionLabel.setFont(juce::FontOptions(13.0f, juce::Font::bold));
        captionLabel.setColour(juce::Label::textColourId, juce::Colours::white);
        captionLabel.setJustificationType(juce::Justification::centredLeft);
        addAndMakeVisible(captionLabel);

        hintLabel.setText(hint, juce::dontSendNotification);
        hintLabel.setFont(juce::FontOptions(11.0f));
        hintLabel.setColour(juce::Label::textColourId, juce::Colour(0xffaaaaaa));
        hintLabel.setJustificationType(juce::Justification::centredLeft);
        addAndMakeVisible(hintLabel);

        editor.setMultiLine(true);
        editor.setReturnKeyStartsNewLine(true);
        editor.setScrollbarsShown(true);
        editor.setPopupMenuEnabled(true);
        editor.setTextToShowWhenEmpty(placeholderText, juce::Colour(0xff666666));
        editor.setText(initialText, juce::dontSendNotification);
        editor.onTextChange = [this]()
        {
            if (onTextChanged)
                onTextChanged(editor.getText());
        };
        addAndMakeVisible(editor);

        diceButton.setButtonText("");
        diceButton.setButtonStyle(CustomButton::ButtonStyle::Terry);
        diceButton.setTooltip("generate a caption");
        diceButton.onClick = [this]()
        {
            if (onDiceRequested)
                onDiceRequested();
        };
        diceButton.onPaint = [this](juce::Graphics& g, juce::Rectangle<int> bounds)
        {
            if (drawDice)
                drawDice(g, bounds, diceButton.isMouseOver(), diceButton.isDown());
        };
        addAndMakeVisible(diceButton);
    }

    CustomTextEditor& getEditor() { return editor; }

    void resized() override
    {
        auto area = getLocalBounds().reduced(10);
        auto topRow = area.removeFromTop(24);
        captionLabel.setBounds(topRow.removeFromLeft(120));
        const auto diceBounds = topRow.removeFromRight(22).withHeight(22).withY(topRow.getY() + 1);
        diceButton.setBounds(diceBounds);

        hintLabel.setBounds(area.removeFromTop(16));
        area.removeFromTop(8);
        editor.setBounds(area);
    }

private:
    std::function<void(const juce::String&)> onTextChanged;
    std::function<void()> onDiceRequested;
    std::function<void(juce::Graphics&, juce::Rectangle<int>, bool, bool)> drawDice;
    juce::Label captionLabel;
    juce::Label hintLabel;
    CustomTextEditor editor;
    CustomButton diceButton;
};

juce::DialogWindow* openCareyTextWindow(juce::Component& anchor, juce::Component* content,
                                       const juce::String& title, juce::Point<int> size)
{
    juce::DialogWindow::LaunchOptions options;
    options.content.setOwned(content);
    content->setSize(size.x, size.y);
    options.dialogTitle = title;
    options.dialogBackgroundColour = juce::Colour(0xff1e1e1e);
    options.escapeKeyTriggersCloseButton = true;
    options.useNativeTitleBar = true;
    options.resizable = true;
    options.useBottomRightCornerResizer = true;
    options.componentToCentreAround = &anchor;
    return options.launchAsync();
}

class AceMusicScoreDialog final : public juce::Component
{
public:
    AceMusicScoreDialog(juce::String initial, juce::String original, int bpm, const juce::String& meter,
                        std::function<void(const juce::String&)> applyScore)
        : originalAbc(std::move(original)), tempo(bpm), onApply(std::move(applyScore))
    {
        const auto parts = juce::StringArray::fromTokens(meter, "/", "");
        if (parts.size() == 2)
        {
            numerator = parts[0].getIntValue();
            denominator = parts[1].getIntValue();
        }
        status.setText("Paste ABC or import MIDI. The score sets the render's tempo, meter, and length.",
                       juce::dontSendNotification);
        addAndMakeVisible(status);
        abc.setMultiLine(true, false);
        abc.setReturnKeyStartsNewLine(true);
        abc.setFont(juce::FontOptions(juce::Font::getDefaultMonospacedFontName(), 13.0f, juce::Font::plain));
        abc.setText(initial, false);
        addAndMakeVisible(abc);

        const auto button = [this](CustomButton& control, const juce::String& label, std::function<void()> click)
        {
            control.setButtonText(label);
            control.onClick = std::move(click);
            addAndMakeVisible(control);
        };
        button(importMelody, "import melody", [this] { chooseMidi(true); });
        button(importChords, "import chords", [this] { chooseMidi(false); });
        importMelody.setTooltip("use the MIDI notes as the score melody (replaces the ABC text)");
        importChords.setTooltip("use root-position major or minor triads as the chord lane (replaces the ABC text)");
        button(copy, "copy ABC", [this] { juce::SystemClipboard::copyTextToClipboard(abc.getText()); });
        button(reset, "original", [this] { abc.setText(originalAbc); });
        reset.setEnabled(originalAbc.isNotEmpty());
        button(clear, "clear active score", [this] { apply({}); });
        button(use, "use score", [this] { apply(abc.getText().trim()); });
        use.setButtonStyle(CustomButton::ButtonStyle::Standard);
        abc.onTextChange = [this] { use.setEnabled(abc.getText().trim().isNotEmpty()); };
        use.setEnabled(abc.getText().trim().isNotEmpty());
    }

    void resized() override
    {
        auto area = getLocalBounds().reduced(12);
        auto top = area.removeFromTop(34);
        for (auto* button : { &importMelody, &importChords, &copy, &reset })
            button->setBounds(top.removeFromLeft(112).reduced(2));
        status.setBounds(area.removeFromTop(26));
        auto footer = area.removeFromBottom(36);
        use.setBounds(footer.removeFromRight(112).reduced(2));
        clear.setBounds(footer.removeFromLeft(145).reduced(2));
        abc.setBounds(area.reduced(2));
    }

private:
    void apply(const juce::String& score)
    {
        if (score.getNumBytesAsUTF8() > 128 * 1024)
        {
            status.setText("The ABC score exceeds 128 KB.", juce::dontSendNotification);
            return;
        }
        onApply(score);
        if (auto* dialog = findParentComponentOfClass<juce::DialogWindow>())
            dialog->exitModalState(0);
    }

    void chooseMidi(bool asMelody)
    {
        if (chooser != nullptr)
            return;
        chooser = std::make_unique<juce::FileChooser>(asMelody ? "Import a melody clip" : "Import a chord clip",
                                                       juce::File(), "*.mid;*.midi;*.alc");
        juce::Component::SafePointer<AceMusicScoreDialog> safe(this);
        chooser->launchAsync(juce::FileBrowserComponent::openMode | juce::FileBrowserComponent::canSelectFiles,
            [safe, asMelody](const juce::FileChooser& selected)
            {
                if (safe == nullptr)
                    return;
                const auto file = selected.getResult();
                if (file != juce::File())
                    safe->importMidi(file, asMelody);
                safe->chooser.reset();
            });
    }

    void importMidi(const juce::File& file, bool asMelody)
    {
        auto result = yueymidi::readInputFile(file);
        if (!result.ok)
        {
            status.setText(result.error, juce::dontSendNotification);
            return;
        }
        const auto* melodyClip = asMelody ? &result.clip : melody ? &*melody : nullptr;
        const auto* chordClip = asMelody ? (chords ? &*chords : nullptr) : &result.clip;
        auto score = yueymidi::buildScore(melodyClip, chordClip, tempo, numerator, denominator);
        if (!score.ok)
        {
            status.setText(juce::String(score.error), juce::dontSendNotification);
            return;
        }
        (asMelody ? melody : chords) = std::move(result.clip);
        abc.setText(juce::String(score.abc));
        use.setEnabled(true);
        status.setText(yueymidi::summaryText(score, tempo), juce::dontSendNotification);
    }

    const juce::String originalAbc;
    const int tempo;
    int numerator = 4, denominator = 4;
    std::function<void(const juce::String&)> onApply;
    std::optional<yueymidi::Clip> melody, chords;
    std::unique_ptr<juce::FileChooser> chooser;
    CustomTextEditor abc;
    juce::Label status;
    CustomButton importMelody, importChords, copy, reset, clear, use;
};
}

void AceMusicUI::setPromptText(const juce::String& text)
{
    promptText = text;
    const auto preview = text.replaceCharacters("\r\n", "  ");
    if (prompt.getText() != preview)
    {
        prompt.setText(preview, false);
        prompt.setCaretPosition(0);
    }
    if (popoutPrompt != nullptr && popoutPrompt->getText() != text)
        popoutPrompt->setText(text, false);
    updateControls();
}

void AceMusicUI::rollPrompt()
{
    const int count = static_cast<int>(std::size(aceMusicPrompts));
    auto& random = juce::Random::getSystemRandom();
    int pick = random.nextInt(count);
    if (getPrompt() == aceMusicPrompts[pick])
        pick = (pick + 1 + random.nextInt(count - 1)) % count;
    setPromptText(aceMusicPrompts[pick]);
}

void AceMusicUI::openPromptPopout()
{
    if (promptWindow != nullptr)
    {
        promptWindow->toFront(true);
        return;
    }

    juce::Component::SafePointer<AceMusicUI> safeThis(this);
    auto* content = new CareyCaptionPopoutContent(
        promptText, "describe the music...",
        [safeThis](const juce::String& text)
        {
            if (safeThis != nullptr)
                safeThis->setPromptText(text);
        },
        [safeThis]
        {
            if (safeThis != nullptr)
                safeThis->rollPrompt();
        },
        [](juce::Graphics& g, juce::Rectangle<int> bounds, bool hovered, bool pressed)
        {
            drawDiceIcon(g, bounds.toFloat().reduced(2.0f), hovered, pressed);
        },
        "prompt", "describe the instrumentation, groove, and arrangement");

    popoutPrompt = &content->getEditor();
    promptWindow = openCareyTextWindow(*this, content, "ACE Music prompt", { 520, 230 });
    if (promptWindow != nullptr)
        promptWindow->setResizeLimits(360, 180, 900, 520);
}

void AceMusicUI::openLyricsEditor()
{
    if (lyricsWindow != nullptr)
    {
        lyricsWindow->toFront(true);
        return;
    }

    juce::Component::SafePointer<AceMusicUI> safeThis(this);
    auto* content = new CareyLyricsDialogContent(lyricsText, lyricsLanguage,
        [safeThis](const juce::String& text, const juce::String& language)
        {
            if (safeThis == nullptr)
                return;
            safeThis->lyricsText = text;
            safeThis->lyricsLanguage = language;
            safeThis->updateControls();
        }, true);

    lyricsWindow = openCareyTextWindow(*this, content, "ACE Music lyrics", { 560, 360 });
    if (lyricsWindow != nullptr)
        lyricsWindow->setResizeLimits(420, 260, 1000, 900);
}

void AceMusicUI::openScoreEditor()
{
    if (scoreWindow != nullptr)
    {
        scoreWindow->toFront(true);
        return;
    }
    const auto initial = action == Action::Generate && inputScore.isNotEmpty() ? inputScore : renderedScore;
    juce::Component::SafePointer<AceMusicUI> safe(this);
    auto* dialog = new AceMusicScoreDialog(initial, renderedScore, juce::roundToInt(getBpm()), getMeter(),
        [safe](const juce::String& score)
        {
            if (safe == nullptr)
                return;
            safe->inputScore = score;
            safe->setAction(Action::Generate);
        });
    scoreWindow = openCareyTextWindow(*this, dialog, "ACE Music score", { 760, 520 });
    if (scoreWindow != nullptr)
        scoreWindow->setResizeLimits(530, 320, 1400, 1100);
}

CareyUI::CareyUI()
{
    careyLabel.setText("carey (ace-step lego)", juce::dontSendNotification);
    careyLabel.setFont(juce::FontOptions(16.0f, juce::Font::bold));
    careyLabel.setColour(juce::Label::textColourId, juce::Colours::white);
    careyLabel.setJustificationType(juce::Justification::centred);
    addAndMakeVisible(careyLabel);

    auto prepareSubTabButton = [this](CustomButton& button, const juce::String& text, SubTab tab)
    {
        button.setButtonText(text);
        button.setButtonStyle(CustomButton::ButtonStyle::Inactive);
        button.onClick = [this, tab]() { setCurrentSubTabInternal(tab, true); };
        addAndMakeVisible(button);
    };

    prepareSubTabButton(legoSubTabButton, juce::String::fromUTF8("lego \xe2\x9a\xa0"), SubTab::Lego);
    legoSubTabButton.setTooltip("hit or miss: expect to try a few times for a good result. seems best with one of your loras. xl models tend to struggle here, so base is the default");
    prepareSubTabButton(generateSubTabButton, "generate", SubTab::Generate);
    generateSubTabButton.setTooltip("a new piece from the caption and lyrics alone, no recording needed");
    prepareSubTabButton(completeSubTabButton, "continue", SubTab::Continue);
    completeSubTabButton.setTooltip("keeps your recording and extends it to the target length");
    prepareSubTabButton(arrangeSubTabButton, juce::String::fromUTF8("complete \xe2\x9a\xa0"), SubTab::Complete);
    arrangeSubTabButton.setTooltip("arranges new tracks around your recording, like a band joining in. hit or miss: expect to try a few times for a good result. seems best with one of your loras. base model only");
    prepareSubTabButton(coverSubTabButton, "cover", SubTab::Cover);
    coverSubTabButton.setTooltip("works best with xl models, and is the most fun when using a lora");
    prepareSubTabButton(extractSubTabButton, juce::String::fromUTF8("extract \xe2\x9a\xa0"), SubTab::Extract);
    extractSubTabButton.setTooltip("we're still figuring out how to use this properly. if you have a stem separator it may work better");
    extractSubTabButton.setVisible(kExtractTabVisible);


    keyScaleLabel.setText("key", juce::dontSendNotification);
    keyScaleLabel.setFont(juce::FontOptions(11.0f));
    keyScaleLabel.setColour(juce::Label::textColourId, juce::Colour(0xffaaaaaa));
    keyScaleLabel.setJustificationType(juce::Justification::centredRight);
    addAndMakeVisible(keyScaleLabel);

    keyRootComboBox.addItem("none", 1);
    const juce::StringArray keyNames = { "C", "C#", "D", "D#", "E", "F", "F#", "G", "G#", "A", "A#", "B" };
    for (int i = 0; i < keyNames.size(); ++i)
        keyRootComboBox.addItem(keyNames[i], i + 2);
    keyRootComboBox.setSelectedId(1, juce::dontSendNotification);
    keyRootComboBox.setTooltip("key root (optional - helps guide generation)");
    keyRootComboBox.onChange = [this]() { onKeyScaleSelectionChanged(); };
    addAndMakeVisible(keyRootComboBox);

    keyModeComboBox.addItem("major", 1);
    keyModeComboBox.addItem("minor", 2);
    keyModeComboBox.setSelectedId(1, juce::dontSendNotification);
    keyModeComboBox.setTooltip("major or minor scale");
    keyModeComboBox.onChange = [this]() { onKeyScaleSelectionChanged(); };
    addAndMakeVisible(keyModeComboBox);
    keyModeComboBox.setVisible(false);

    timeSigLabel.setText("time", juce::dontSendNotification);
    timeSigLabel.setFont(juce::FontOptions(11.0f));
    timeSigLabel.setColour(juce::Label::textColourId, juce::Colour(0xffaaaaaa));
    timeSigLabel.setJustificationType(juce::Justification::centredRight);
    addAndMakeVisible(timeSigLabel);

    timeSigComboBox.addItem("auto", 1);
    timeSigComboBox.addItem("2/4", 2);
    timeSigComboBox.addItem("3/4", 3);
    timeSigComboBox.addItem("4/4", 4);
    timeSigComboBox.addItem("6/8", 5);
    timeSigComboBox.setSelectedId(1, juce::dontSendNotification);
    timeSigComboBox.setTooltip("time signature (auto-detected if not set)");
    timeSigComboBox.onChange = [this]()
    {
        if (onTimeSigChanged)
            onTimeSigChanged(getTimeSig());
    };
    addAndMakeVisible(timeSigComboBox);

    contentComponent = std::make_unique<juce::Component>();
    contentViewport = std::make_unique<juce::Viewport>();
    contentViewport->setViewedComponent(contentComponent.get(), false);
    contentViewport->setScrollBarsShown(true, false);
    customLookAndFeel.setScrollbarAccentColour(Theme::Colors::Terry);
    contentViewport->getVerticalScrollBar().setLookAndFeel(&customLookAndFeel);
    addAndMakeVisible(contentViewport.get());

    auto prepareFamilyButton = [this](CustomButton& button, const juce::String& text, bool xl)
    {
        button.setButtonText(text);
        button.onClick = [this, xl]()
        {
            if (modelFamilyXl == xl)
                return;
            setModelFamilyXl(xl);
            if (onModelFamilyChanged)
                onModelFamilyChanged(modelFamilyXl);
        };
        addToContent(button);
    };
    modelFamilyLabel.setText("model size", juce::dontSendNotification);
    modelFamilyLabel.setFont(juce::FontOptions(12.0f));
    modelFamilyLabel.setColour(juce::Label::textColourId, juce::Colour(0xffcccccc));
    modelFamilyLabel.setJustificationType(juce::Justification::centredLeft);
    modelFamilyLabel.setTooltip("2B is lighter; XL (4B) sounds richer and needs about 16 GB of VRAM. one choice for every carey mode");
    addToContent(modelFamilyLabel);
    prepareFamilyButton(modelFamily2bButton, "2B", false);
    prepareFamilyButton(modelFamilyXlButton, "XL", true);
    updateModelFamilyButtons();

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
    addToContent(useSeedToggle);

    seedEditor.setMultiLine(false);
    seedEditor.setTextToShowWhenEmpty("random", juce::Colour(0xff666666));
    seedEditor.setTooltip("seed for reproducible carey generations");
    seedEditor.setInputRestrictions(20, "0123456789");
    seedEditor.setEnabled(false);
    seedEditor.setAlpha(0.45f);
    addToContent(seedEditor);

    lastSeedLabel.setText("last seed: -", juce::dontSendNotification);
    lastSeedLabel.setFont(juce::FontOptions(11.0f));
    lastSeedLabel.setColour(juce::Label::textColourId, juce::Colour(0xffaaaaaa));
    lastSeedLabel.setJustificationType(juce::Justification::centred);
    addToContent(lastSeedLabel);

    captionLabel.setText("caption", juce::dontSendNotification);
    captionLabel.setFont(juce::FontOptions(12.0f));
    captionLabel.setColour(juce::Label::textColourId, juce::Colour(0xffcccccc));
    captionLabel.setJustificationType(juce::Justification::centredLeft);
    addToContent(captionLabel);

    captionPopoutButton.setButtonText("");
    captionPopoutButton.setButtonStyle(CustomButton::ButtonStyle::Terry);
    captionPopoutButton.setTooltip("open full caption editor");
    captionPopoutButton.onClick = [this]()
    {
        openCaptionPopout(CaptionPopoutTarget::Lego,
                          captionEditor,
                          "describe the vocal or drum stem...",
                          [this]() { applyRandomLegoCaption(); });
    };
    captionPopoutButton.onPaint = [this](juce::Graphics& g, juce::Rectangle<int> bounds)
    {
        drawPopoutIcon(g, bounds.toFloat().reduced(2.0f), captionPopoutButton.isMouseOver(), captionPopoutButton.isDown());
    };
    addToContent(captionPopoutButton);

    captionEditor.setTextToShowWhenEmpty("describe the vocal or drum stem...", juce::Colour(0xff666666));
    captionEditor.setMultiLine(false);
    captionEditor.setReturnKeyStartsNewLine(false);
    captionEditor.setScrollbarsShown(false);
    captionEditor.onTextChange = [this]()
    {
        syncActiveCaptionPopout(CaptionPopoutTarget::Lego, captionEditor.getText());
        if (onCaptionChanged)
            onCaptionChanged(captionEditor.getText());
    };
    addToContent(captionEditor);

    captionDiceButton.setButtonText("");
    captionDiceButton.setButtonStyle(CustomButton::ButtonStyle::Terry);
    captionDiceButton.setTooltip("generate a random caption for selected track");
    captionDiceButton.onClick = [this]() { applyRandomLegoCaption(); };
    captionDiceButton.onPaint = [this](juce::Graphics& g, juce::Rectangle<int> bounds)
    {
        drawDiceIcon(g, bounds.toFloat().reduced(2.0f), captionDiceButton.isMouseOver(), captionDiceButton.isDown());
    };
    addToContent(captionDiceButton);

    legoLyricsButton.setButtonText("lyrics");
    legoLyricsButton.setButtonStyle(CustomButton::ButtonStyle::Terry);
    legoLyricsButton.setTooltip("open multiline lyrics editor (optional)");
    legoLyricsButton.onClick = [this]() { openLyricsEditor(); };
    addToContent(legoLyricsButton);

    trackLabel.setText("track", juce::dontSendNotification);
    trackLabel.setFont(juce::FontOptions(12.0f));
    trackLabel.setColour(juce::Label::textColourId, juce::Colour(0xffcccccc));
    trackLabel.setJustificationType(juce::Justification::centredLeft);
    addToContent(trackLabel);

    initializeTrackOptions();
    trackComboBox.setTextWhenNothingSelected("select stem track...");
    trackComboBox.setTooltip("which stem type to generate (vocals, backing vocals, etc.)");
    trackComboBox.onChange = [this]()
    {
        if (onTrackChanged)
            onTrackChanged(getTrackName());
    };
    trackComboBox.setSelectedId(1, juce::dontSendNotification);
    addToContent(trackComboBox);

    legoAdvancedToggle.setButtonText(juce::String::fromUTF8("advanced \xe2\x96\xb6"));
    legoAdvancedToggle.setButtonStyle(CustomButton::ButtonStyle::Inactive);
    legoAdvancedToggle.setTooltip("show/hide advanced generation settings");
    legoAdvancedToggle.onClick = [this]() {
        legoAdvancedOpen = !legoAdvancedOpen;
        legoAdvancedToggle.setButtonText(legoAdvancedOpen
            ? juce::String::fromUTF8("advanced \xe2\x96\xbc")
            : juce::String::fromUTF8("advanced \xe2\x96\xb6"));
        updateContentLayout();
        if (onLayoutHeightChanged)
            onLayoutHeightChanged();
    };
    addToContent(legoAdvancedToggle);

    legoUseLoraToggle.setButtonText("use lora");
    legoUseLoraToggle.setToggleState(false, juce::dontSendNotification);
    legoUseLoraToggle.setTooltip("enable a backend LoRA adapter for lego generation");
    legoUseLoraToggle.setEnabled(false);
    legoUseLoraToggle.onClick = [this]()
    {
        const bool enabled = legoUseLoraToggle.getToggleState() && !legoLoraOptionValues.isEmpty();
        legoUseLoraToggle.setToggleState(enabled, juce::dontSendNotification);
        if (onLegoUseLoraChanged)
            onLegoUseLoraChanged(enabled);
        updateContentLayout();
    };
    addToContent(legoUseLoraToggle);

    legoLoraLabel.setText("lora", juce::dontSendNotification);
    legoLoraLabel.setFont(juce::FontOptions(12.0f));
    legoLoraLabel.setColour(juce::Label::textColourId, juce::Colour(0xffcccccc));
    legoLoraLabel.setJustificationType(juce::Justification::centredLeft);
    addToContent(legoLoraLabel);

    legoLoraComboBox.setTextWhenNothingSelected("select lora...");
    legoLoraComboBox.setTooltip("choose which backend LoRA adapter to use for lego mode");
    legoLoraComboBox.setEnabled(false);
    legoLoraComboBox.onChange = [this]()
    {
        if (onLegoLoraChanged)
            onLegoLoraChanged(getLegoSelectedLora());
    };
    addToContent(legoLoraComboBox);

    legoLoraScaleLabel.setText("lora strength", juce::dontSendNotification);
    legoLoraScaleLabel.setFont(juce::FontOptions(12.0f));
    legoLoraScaleLabel.setColour(juce::Label::textColourId, juce::Colour(0xffcccccc));
    legoLoraScaleLabel.setJustificationType(juce::Justification::centredLeft);
    legoLoraScaleLabel.setTooltip("blend between the base model and the selected LoRA");
    addToContent(legoLoraScaleLabel);

    legoLoraScaleSlider.setRange(0.0, 1.0, 0.01);
    legoLoraScaleSlider.setValue(1.0);
    legoLoraScaleSlider.setNumDecimalPlacesToDisplay(2);
    legoLoraScaleSlider.setTextBoxStyle(juce::Slider::TextBoxRight, false, 70, 20);
    legoLoraScaleSlider.setTooltip("LoRA strength: 0 = base model, 1 = full adapter");
    legoLoraScaleSlider.setEnabled(false);
    legoLoraScaleSlider.onValueChange = [this]()
    {
        if (onLegoLoraScaleChanged)
            onLegoLoraScaleChanged(getLegoLoraScale());
    };
    addToContent(legoLoraScaleSlider);

    stepsLabel.setText("steps", juce::dontSendNotification);
    stepsLabel.setFont(juce::FontOptions(12.0f));
    stepsLabel.setColour(juce::Label::textColourId, juce::Colour(0xffcccccc));
    stepsLabel.setJustificationType(juce::Justification::centredLeft);
    addToContent(stepsLabel);

    stepsSlider.setRange(32, 100, 1);
    stepsSlider.setValue(50);
    stepsSlider.setTextBoxStyle(juce::Slider::TextBoxRight, false, 60, 20);
    stepsSlider.setTooltip("diffusion steps. more = refined but slower. recommended: 50");
    stepsSlider.onValueChange = [this]()
    {
        if (onStepsChanged)
            onStepsChanged(getSteps());
    };
    addToContent(stepsSlider);

    legoCfgLabel.setText("cfg scale", juce::dontSendNotification);
    legoCfgLabel.setFont(juce::FontOptions(12.0f));
    legoCfgLabel.setColour(juce::Label::textColourId, juce::Colour(0xffcccccc));
    legoCfgLabel.setJustificationType(juce::Justification::centredLeft);
    addToContent(legoCfgLabel);

    legoCfgSlider.setRange(3.0, 10.0, 0.1);
    legoCfgSlider.setValue(7.0);
    legoCfgSlider.setNumDecimalPlacesToDisplay(1);
    legoCfgSlider.setTextBoxStyle(juce::Slider::TextBoxRight, false, 70, 20);
    legoCfgSlider.setTooltip("cfg scale - how strongly the model follows the caption. higher = more literal. 3=loose, 7=balanced, 10=strict");
    legoCfgSlider.onValueChange = [this]()
    {
        if (onLegoCfgChanged)
            onLegoCfgChanged(getLegoCfg());
    };
    addToContent(legoCfgSlider);

    loopAssistLabel.setText("loop assist", juce::dontSendNotification);
    loopAssistLabel.setFont(juce::FontOptions(12.0f));
    loopAssistLabel.setColour(juce::Label::textColourId, juce::Colour(0xffcccccc));
    loopAssistLabel.setJustificationType(juce::Justification::centredLeft);
    addToContent(loopAssistLabel);

    loopAssistToggle.setButtonText("");
    loopAssistToggle.setToggleState(true, juce::dontSendNotification);
    loopAssistToggle.setTooltip("loops short input to at least 2 minutes for better output quality. leave on unless your input is already long enough");
    loopAssistToggle.onClick = [this]()
    {
        if (onLoopAssistChanged)
            onLoopAssistChanged(loopAssistToggle.getToggleState());
    };
    addToContent(loopAssistToggle);

    trimToInputLabel.setText("trim to input", juce::dontSendNotification);
    trimToInputLabel.setFont(juce::FontOptions(12.0f));
    trimToInputLabel.setColour(juce::Label::textColourId, juce::Colour(0xffcccccc));
    trimToInputLabel.setJustificationType(juce::Justification::centredLeft);
    addToContent(trimToInputLabel);

    trimToInputToggle.setButtonText("");
    trimToInputToggle.setToggleState(true, juce::dontSendNotification);
    trimToInputToggle.setTooltip("trim output to your input length. disable for full 32-bar output");
    trimToInputToggle.onClick = [this]()
    {
        if (onTrimToInputChanged)
            onTrimToInputChanged(trimToInputToggle.getToggleState());
    };
    addToContent(trimToInputToggle);

    legoGenerateButton.setButtonText("send to carey");
    legoGenerateButton.setButtonStyle(CustomButton::ButtonStyle::Terry);
    legoGenerateButton.setTooltip("generate a carey stem from your saved buffer");
    legoGenerateButton.setEnabled(false);
    legoGenerateButton.onClick = [this]()
    {
        if (onGenerate)
            onGenerate();
    };
    addAndMakeVisible(legoGenerateButton);

    legoInfoLabel.setText("carey local backend remains experimental. remote is recommended.", juce::dontSendNotification);
    legoInfoLabel.setFont(juce::FontOptions(11.0f));
    legoInfoLabel.setColour(juce::Label::textColourId, juce::Colour(0xffaaaaaa));
    legoInfoLabel.setJustificationType(juce::Justification::centred);
    addToContent(legoInfoLabel);

    completeCaptionLabel.setText("caption", juce::dontSendNotification);
    completeCaptionLabel.setFont(juce::FontOptions(12.0f));
    completeCaptionLabel.setColour(juce::Label::textColourId, juce::Colour(0xffcccccc));
    completeCaptionLabel.setJustificationType(juce::Justification::centredLeft);
    addToContent(completeCaptionLabel);

    completeCaptionPopoutButton.setButtonText("");
    completeCaptionPopoutButton.setButtonStyle(CustomButton::ButtonStyle::Terry);
    completeCaptionPopoutButton.setTooltip("open full caption editor");
    completeCaptionPopoutButton.onClick = [this]()
    {
        openCaptionPopout(CaptionPopoutTarget::Complete,
                          completeCaptionEditor,
                          continuePanelPlaceholder(),
                          [this]()
                          {
                              if (onCompleteCaptionDiceRequested)
                                  onCompleteCaptionDiceRequested();
                          });
    };
    completeCaptionPopoutButton.onPaint = [this](juce::Graphics& g, juce::Rectangle<int> bounds)
    {
        drawPopoutIcon(g, bounds.toFloat().reduced(2.0f), completeCaptionPopoutButton.isMouseOver(), completeCaptionPopoutButton.isDown());
    };
    addToContent(completeCaptionPopoutButton);

    completeCaptionEditor.setTextToShowWhenEmpty(continuePanelPlaceholder(), juce::Colour(0xff666666));
    completeCaptionEditor.setMultiLine(false);
    completeCaptionEditor.setReturnKeyStartsNewLine(false);
    completeCaptionEditor.setScrollbarsShown(false);
    completeCaptionEditor.onTextChange = [this]()
    {
        syncActiveCaptionPopout(CaptionPopoutTarget::Complete, completeCaptionEditor.getText());
        if (onCompleteCaptionChanged)
            onCompleteCaptionChanged(completeCaptionEditor.getText());
    };
    addToContent(completeCaptionEditor);

    completeCaptionDiceButton.setButtonText("");
    completeCaptionDiceButton.setButtonStyle(CustomButton::ButtonStyle::Terry);
    completeCaptionDiceButton.setTooltip("fetch a backend caption for complete mode");
    completeCaptionDiceButton.onClick = [this]()
    {
        if (onCompleteCaptionDiceRequested)
            onCompleteCaptionDiceRequested();
    };
    completeCaptionDiceButton.onPaint = [this](juce::Graphics& g, juce::Rectangle<int> bounds)
    {
        drawDiceIcon(g, bounds.toFloat().reduced(2.0f), completeCaptionDiceButton.isMouseOver(), completeCaptionDiceButton.isDown());
    };
    addToContent(completeCaptionDiceButton);

    completeLyricsButton.setButtonText("lyrics");
    completeLyricsButton.setButtonStyle(CustomButton::ButtonStyle::Terry);
    completeLyricsButton.setTooltip("open multiline lyrics editor (optional)");
    completeLyricsButton.onClick = [this]() { openLyricsEditor(); };
    addToContent(completeLyricsButton);

    completeUseLoraToggle.setButtonText("use lora");
    completeUseLoraToggle.setToggleState(false, juce::dontSendNotification);
    completeUseLoraToggle.setTooltip("enable a backend LoRA adapter and use its caption pool for the dice button");
    completeUseLoraToggle.setEnabled(false);
    completeUseLoraToggle.onClick = [this]()
    {
        const bool enabled = completeUseLoraToggle.getToggleState() && !completeLoraOptionValues.isEmpty();
        completeUseLoraToggle.setToggleState(enabled, juce::dontSendNotification);
        if (onCompleteUseLoraChanged)
            onCompleteUseLoraChanged(enabled);
        updateContentLayout();
    };
    addToContent(completeUseLoraToggle);

    completeLoraLabel.setText("lora", juce::dontSendNotification);
    completeLoraLabel.setFont(juce::FontOptions(12.0f));
    completeLoraLabel.setColour(juce::Label::textColourId, juce::Colour(0xffcccccc));
    completeLoraLabel.setJustificationType(juce::Justification::centredLeft);
    addToContent(completeLoraLabel);

    completeLoraComboBox.setTextWhenNothingSelected("select lora...");
    completeLoraComboBox.setTooltip("choose which backend LoRA adapter to use for complete mode");
    completeLoraComboBox.setEnabled(false);
    completeLoraComboBox.onChange = [this]()
    {
        if (onCompleteLoraChanged)
            onCompleteLoraChanged(getCompleteSelectedLora());
    };
    addToContent(completeLoraComboBox);

    completeLoraScaleLabel.setText("lora strength", juce::dontSendNotification);
    completeLoraScaleLabel.setFont(juce::FontOptions(12.0f));
    completeLoraScaleLabel.setColour(juce::Label::textColourId, juce::Colour(0xffcccccc));
    completeLoraScaleLabel.setJustificationType(juce::Justification::centredLeft);
    completeLoraScaleLabel.setTooltip("blend between the base model and the selected LoRA");
    addToContent(completeLoraScaleLabel);

    completeLoraScaleSlider.setRange(0.0, 1.0, 0.01);
    completeLoraScaleSlider.setValue(1.0);
    completeLoraScaleSlider.setNumDecimalPlacesToDisplay(2);
    completeLoraScaleSlider.setTextBoxStyle(juce::Slider::TextBoxRight, false, 70, 20);
    completeLoraScaleSlider.setTooltip("LoRA strength: 0 = base model, 1 = full adapter");
    completeLoraScaleSlider.setEnabled(false);
    completeLoraScaleSlider.onValueChange = [this]()
    {
        if (onCompleteLoraScaleChanged)
            onCompleteLoraScaleChanged(getCompleteLoraScale());
    };
    addToContent(completeLoraScaleSlider);

    completeAdvancedToggle.setButtonText(juce::String::fromUTF8("advanced \xe2\x96\xb6"));
    completeAdvancedToggle.setButtonStyle(CustomButton::ButtonStyle::Inactive);
    completeAdvancedToggle.setTooltip("show/hide advanced generation settings");
    completeAdvancedToggle.onClick = [this]() {
        completeAdvancedOpen = !completeAdvancedOpen;
        completeAdvancedToggle.setButtonText(completeAdvancedOpen
            ? juce::String::fromUTF8("advanced \xe2\x96\xbc")
            : juce::String::fromUTF8("advanced \xe2\x96\xb6"));
        updateContentLayout();
        if (onLayoutHeightChanged)
            onLayoutHeightChanged();
    };
    addToContent(completeAdvancedToggle);

    completeModelLabel.setText("model", juce::dontSendNotification);
    completeModelLabel.setFont(juce::FontOptions(12.0f));
    completeModelLabel.setColour(juce::Label::textColourId, juce::Colour(0xffcccccc));
    completeModelLabel.setJustificationType(juce::Justification::centredLeft);
    addToContent(completeModelLabel);

    completeTurboModelToggle.setToggleState(true, juce::dontSendNotification);
    completeTurboModelToggle.onClick = [this]() { setCompleteModel("turbo"); };
    addToContent(completeTurboModelToggle);

    completeBaseModelToggle.setToggleState(false, juce::dontSendNotification);
    completeBaseModelToggle.onClick = [this]() { setCompleteModel("base"); };
    addToContent(completeBaseModelToggle);

    completeSftModelToggle.setToggleState(false, juce::dontSendNotification);
    completeSftModelToggle.onClick = [this]() { setCompleteModel("sft"); };
    addToContent(completeSftModelToggle);

    completeBpmControl.setRange(40.0, 240.0, 1.0);
    completeBpmControl.setValue(120.0, false);
    completeBpmControl.setAccentColour(Theme::Colors::PrimaryRed);
    completeBpmControl.setTooltip("completion bpm: drag, wheel, or double-click to type");
    completeBpmControl.onValueChange = [this](double)
    {
        if (onCompleteBpmChanged)
            onCompleteBpmChanged(getCompleteBpm());
    };
    addToContent(completeBpmControl);

    completeStepsLabel.setText("steps", juce::dontSendNotification);
    completeStepsLabel.setFont(juce::FontOptions(12.0f));
    completeStepsLabel.setColour(juce::Label::textColourId, juce::Colour(0xffcccccc));
    completeStepsLabel.setJustificationType(juce::Justification::centredLeft);
    addToContent(completeStepsLabel);

    completeStepsSlider.setRange(32, 100, 1);
    completeStepsSlider.setValue(50);
    completeStepsSlider.setTextBoxStyle(juce::Slider::TextBoxRight, false, 70, 20);
    completeStepsSlider.setTooltip("diffusion steps. more = refined but slower. recommended: 50");
    completeStepsSlider.onValueChange = [this]()
    {
        if (onCompleteStepsChanged)
            onCompleteStepsChanged(getCompleteSteps());
    };
    addToContent(completeStepsSlider);

    completeCfgLabel.setText("cfg scale", juce::dontSendNotification);
    completeCfgLabel.setFont(juce::FontOptions(12.0f));
    completeCfgLabel.setColour(juce::Label::textColourId, juce::Colour(0xffcccccc));
    completeCfgLabel.setJustificationType(juce::Justification::centredLeft);
    addToContent(completeCfgLabel);

    completeCfgSlider.setRange(3.0, 10.0, 0.1);
    completeCfgSlider.setValue(7.0);
    completeCfgSlider.setNumDecimalPlacesToDisplay(1);
    completeCfgSlider.setTextBoxStyle(juce::Slider::TextBoxRight, false, 70, 20);
    completeCfgSlider.setTooltip("cfg scale - how strongly the model follows the caption. higher = more literal. 3=loose, 7=balanced, 10=strict");
    completeCfgSlider.onValueChange = [this]()
    {
        if (onCompleteCfgChanged)
            onCompleteCfgChanged(getCompleteCfg());
    };
    addToContent(completeCfgSlider);

    completeDurationLabel.setText("duration (sec)", juce::dontSendNotification);
    completeDurationLabel.setFont(juce::FontOptions(12.0f));
    completeDurationLabel.setColour(juce::Label::textColourId, juce::Colour(0xffcccccc));
    completeDurationLabel.setJustificationType(juce::Justification::centredLeft);
    addToContent(completeDurationLabel);

    completeDurationSlider.setRange(30, kRemoteMaximumDurationSeconds, 1);
    completeDurationSlider.setValue(120);
    completeDurationSlider.setTextBoxStyle(juce::Slider::TextBoxRight, false, 70, 20);
    completeDurationSlider.setTooltip("output duration in seconds (30-240). includes your input audio at the start");
    completeDurationSlider.onValueChange = [this]()
    {
        if (onCompleteDurationChanged)
            onCompleteDurationChanged(getCompleteDurationSeconds());
    };
    addToContent(completeDurationSlider);

    completeUseSrcAsRefToggle.setButtonText("use source as reference");
    completeUseSrcAsRefToggle.setToggleState(false, juce::dontSendNotification);
    completeUseSrcAsRefToggle.setTooltip("pass source audio as ref_audio for subtler continuation that retains more of the original character");
    completeUseSrcAsRefToggle.onClick = [this]()
    {
        if (onCompleteUseSrcAsRefChanged)
            onCompleteUseSrcAsRefChanged(completeUseSrcAsRefToggle.getToggleState());
    };
    addToContent(completeUseSrcAsRefToggle);

    completeGenerateButton.setButtonText("continue with carey");
    completeGenerateButton.setButtonStyle(CustomButton::ButtonStyle::Terry);
    completeGenerateButton.setTooltip({});
    completeGenerateButton.setEnabled(false);
    completeGenerateButton.onClick = [this]()
    {
        const auto& handler = currentSubTab == SubTab::Generate ? onGenerateGenerate : onCompleteGenerate;
        if (handler)
            handler();
    };
    addAndMakeVisible(completeGenerateButton);

    completeInfoLabel.setText("complete mode extends your audio up to 3:00. use dice for ideas and lyrics when needed.", juce::dontSendNotification);
    completeInfoLabel.setFont(juce::FontOptions(11.0f));
    completeInfoLabel.setColour(juce::Label::textColourId, juce::Colour(0xffaaaaaa));
    completeInfoLabel.setJustificationType(juce::Justification::centred);
    addToContent(completeInfoLabel);

    coverCaptionLabel.setText("caption", juce::dontSendNotification);
    coverCaptionLabel.setFont(juce::FontOptions(12.0f));
    coverCaptionLabel.setColour(juce::Label::textColourId, juce::Colour(0xffcccccc));
    coverCaptionLabel.setJustificationType(juce::Justification::centredLeft);
    addToContent(coverCaptionLabel);

    coverCaptionPopoutButton.setButtonText("");
    coverCaptionPopoutButton.setButtonStyle(CustomButton::ButtonStyle::Terry);
    coverCaptionPopoutButton.setTooltip("open full caption editor");
    coverCaptionPopoutButton.onClick = [this]()
    {
        openCaptionPopout(CaptionPopoutTarget::Cover,
                          coverCaptionEditor,
                          "describe the remix style...",
                          [this]()
                          {
                              if (onCoverCaptionDiceRequested)
                                  onCoverCaptionDiceRequested();
                          });
    };
    coverCaptionPopoutButton.onPaint = [this](juce::Graphics& g, juce::Rectangle<int> bounds)
    {
        drawPopoutIcon(g, bounds.toFloat().reduced(2.0f), coverCaptionPopoutButton.isMouseOver(), coverCaptionPopoutButton.isDown());
    };
    addToContent(coverCaptionPopoutButton);

    coverCaptionEditor.setTextToShowWhenEmpty("describe the remix style...", juce::Colour(0xff666666));
    coverCaptionEditor.setMultiLine(false);
    coverCaptionEditor.setReturnKeyStartsNewLine(false);
    coverCaptionEditor.setScrollbarsShown(false);
    coverCaptionEditor.onTextChange = [this]()
    {
        syncActiveCaptionPopout(CaptionPopoutTarget::Cover, coverCaptionEditor.getText());
        if (onCoverCaptionChanged)
            onCoverCaptionChanged(coverCaptionEditor.getText());
    };
    addToContent(coverCaptionEditor);

    coverCaptionDiceButton.setButtonText("");
    coverCaptionDiceButton.setButtonStyle(CustomButton::ButtonStyle::Terry);
    coverCaptionDiceButton.setTooltip("fetch a backend caption for cover mode");
    coverCaptionDiceButton.onClick = [this]()
    {
        if (onCoverCaptionDiceRequested)
            onCoverCaptionDiceRequested();
    };
    coverCaptionDiceButton.onPaint = [this](juce::Graphics& g, juce::Rectangle<int> bounds)
    {
        drawDiceIcon(g, bounds.toFloat().reduced(2.0f), coverCaptionDiceButton.isMouseOver(), coverCaptionDiceButton.isDown());
    };
    addToContent(coverCaptionDiceButton);

    coverLyricsButton.setButtonText("lyrics");
    coverLyricsButton.setButtonStyle(CustomButton::ButtonStyle::Terry);
    coverLyricsButton.setTooltip("open multiline lyrics editor (optional)");
    coverLyricsButton.onClick = [this]() { openLyricsEditor(); };
    addToContent(coverLyricsButton);

    coverUseLoraToggle.setButtonText("use lora");
    coverUseLoraToggle.setToggleState(false, juce::dontSendNotification);
    coverUseLoraToggle.setTooltip("enable a backend LoRA adapter and use its caption pool for the dice button");
    coverUseLoraToggle.setEnabled(false);
    coverUseLoraToggle.onClick = [this]()
    {
        const bool enabled = coverUseLoraToggle.getToggleState() && !coverLoraOptionValues.isEmpty();
        coverUseLoraToggle.setToggleState(enabled, juce::dontSendNotification);
        if (onCoverUseLoraChanged)
            onCoverUseLoraChanged(enabled);
        updateContentLayout();
    };
    addToContent(coverUseLoraToggle);

    coverLoraLabel.setText("lora", juce::dontSendNotification);
    coverLoraLabel.setFont(juce::FontOptions(12.0f));
    coverLoraLabel.setColour(juce::Label::textColourId, juce::Colour(0xffcccccc));
    coverLoraLabel.setJustificationType(juce::Justification::centredLeft);
    addToContent(coverLoraLabel);

    coverLoraComboBox.setTextWhenNothingSelected("select lora...");
    coverLoraComboBox.setTooltip("choose which backend LoRA adapter to use for cover mode");
    coverLoraComboBox.setEnabled(false);
    coverLoraComboBox.onChange = [this]()
    {
        if (onCoverLoraChanged)
            onCoverLoraChanged(getCoverSelectedLora());
    };
    addToContent(coverLoraComboBox);

    coverLoraScaleLabel.setText("lora strength", juce::dontSendNotification);
    coverLoraScaleLabel.setFont(juce::FontOptions(12.0f));
    coverLoraScaleLabel.setColour(juce::Label::textColourId, juce::Colour(0xffcccccc));
    coverLoraScaleLabel.setJustificationType(juce::Justification::centredLeft);
    coverLoraScaleLabel.setTooltip("blend between the base model and the selected LoRA");
    addToContent(coverLoraScaleLabel);

    coverLoraScaleSlider.setRange(0.0, 1.0, 0.01);
    coverLoraScaleSlider.setValue(1.0);
    coverLoraScaleSlider.setNumDecimalPlacesToDisplay(2);
    coverLoraScaleSlider.setTextBoxStyle(juce::Slider::TextBoxRight, false, 70, 20);
    coverLoraScaleSlider.setTooltip("LoRA strength: 0 = base model, 1 = full adapter");
    coverLoraScaleSlider.setEnabled(false);
    coverLoraScaleSlider.onValueChange = [this]()
    {
        if (onCoverLoraScaleChanged)
            onCoverLoraScaleChanged(getCoverLoraScale());
    };
    addToContent(coverLoraScaleSlider);

    coverAdvancedToggle.setButtonText(juce::String::fromUTF8("advanced \xe2\x96\xb6"));
    coverAdvancedToggle.setButtonStyle(CustomButton::ButtonStyle::Inactive);
    coverAdvancedToggle.setTooltip("show/hide advanced generation settings");
    coverAdvancedToggle.onClick = [this]() {
        coverAdvancedOpen = !coverAdvancedOpen;
        coverAdvancedToggle.setButtonText(coverAdvancedOpen
            ? juce::String::fromUTF8("advanced \xe2\x96\xbc")
            : juce::String::fromUTF8("advanced \xe2\x96\xb6"));
        updateContentLayout();
        if (onLayoutHeightChanged)
            onLayoutHeightChanged();
    };
    addToContent(coverAdvancedToggle);

    coverModelLabel.setText("model", juce::dontSendNotification);
    coverModelLabel.setFont(juce::FontOptions(12.0f));
    coverModelLabel.setColour(juce::Label::textColourId, juce::Colour(0xffcccccc));
    coverModelLabel.setJustificationType(juce::Justification::centredLeft);
    addToContent(coverModelLabel);

    coverTurboModelToggle.setToggleState(true, juce::dontSendNotification);
    coverTurboModelToggle.onClick = [this]() { setCoverModel("turbo"); };
    addToContent(coverTurboModelToggle);

    coverBaseModelToggle.setToggleState(false, juce::dontSendNotification);
    coverBaseModelToggle.onClick = [this]() { setCoverModel("base"); };
    addToContent(coverBaseModelToggle);

    coverNoiseStrengthLabel.setText("noise strength", juce::dontSendNotification);
    coverNoiseStrengthLabel.setFont(juce::FontOptions(12.0f));
    coverNoiseStrengthLabel.setColour(juce::Label::textColourId, juce::Colour(0xffcccccc));
    coverNoiseStrengthLabel.setJustificationType(juce::Justification::centredLeft);
    addToContent(coverNoiseStrengthLabel);

    coverNoiseStrengthSlider.setRange(0.0, 1.0, 0.001);
    coverNoiseStrengthSlider.setValue(0.2);
    coverNoiseStrengthSlider.setNumDecimalPlacesToDisplay(3);
    coverNoiseStrengthSlider.setTextBoxStyle(juce::Slider::TextBoxRight, false, 70, 20);
    coverNoiseStrengthSlider.setTooltip("how close the starting point is to your source. higher = more faithful, lower = more creative. recommended: 0.2");
    coverNoiseStrengthSlider.onValueChange = [this]()
    {
        if (onCoverNoiseStrengthChanged)
            onCoverNoiseStrengthChanged(getCoverNoiseStrength());
    };
    addToContent(coverNoiseStrengthSlider);

    coverAudioStrengthLabel.setText("audio strength", juce::dontSendNotification);
    coverAudioStrengthLabel.setFont(juce::FontOptions(12.0f));
    coverAudioStrengthLabel.setColour(juce::Label::textColourId, juce::Colour(0xffcccccc));
    coverAudioStrengthLabel.setJustificationType(juce::Justification::centredLeft);
    addToContent(coverAudioStrengthLabel);

    coverAudioStrengthSlider.setRange(0.0, 1.0, 0.01);
    coverAudioStrengthSlider.setValue(0.3);
    coverAudioStrengthSlider.setNumDecimalPlacesToDisplay(2);
    coverAudioStrengthSlider.setTextBoxStyle(juce::Slider::TextBoxRight, false, 70, 20);
    coverAudioStrengthSlider.setTooltip("fraction of steps guided by source harmonic structure. 0.3 for instrumental, 0.5-0.7 for vocal tracks");
    coverAudioStrengthSlider.onValueChange = [this]()
    {
        if (onCoverAudioStrengthChanged)
            onCoverAudioStrengthChanged(getCoverAudioStrength());
    };
    addToContent(coverAudioStrengthSlider);

    coverStepsLabel.setText("steps", juce::dontSendNotification);
    coverStepsLabel.setFont(juce::FontOptions(12.0f));
    coverStepsLabel.setColour(juce::Label::textColourId, juce::Colour(0xffcccccc));
    coverStepsLabel.setJustificationType(juce::Justification::centredLeft);
    addToContent(coverStepsLabel);

    coverStepsSlider.setRange(8, 100, 1);
    coverStepsSlider.setValue(kFixedCoverSteps);
    coverStepsSlider.setTextBoxStyle(juce::Slider::TextBoxRight, false, 70, 20);
    coverStepsSlider.onValueChange = [this]()
    {
        if (onCoverStepsChanged)
            onCoverStepsChanged(getCoverSteps());
    };
    addToContent(coverStepsSlider);

    coverCfgLabel.setText("cfg scale", juce::dontSendNotification);
    coverCfgLabel.setFont(juce::FontOptions(12.0f));
    coverCfgLabel.setColour(juce::Label::textColourId, juce::Colour(0xffcccccc));
    coverCfgLabel.setJustificationType(juce::Justification::centredLeft);
    addToContent(coverCfgLabel);

    coverCfgSlider.setRange(1.0, 10.0, 0.1);
    coverCfgSlider.setValue(kFixedCoverCfg);
    coverCfgSlider.setNumDecimalPlacesToDisplay(1);
    coverCfgSlider.setTextBoxStyle(juce::Slider::TextBoxRight, false, 70, 20);
    coverCfgSlider.onValueChange = [this]()
    {
        if (onCoverCfgChanged)
            onCoverCfgChanged(getCoverCfg());
    };
    addToContent(coverCfgSlider);

    coverLoopAssistLabel.setText("loop assist", juce::dontSendNotification);
    coverLoopAssistLabel.setFont(juce::FontOptions(12.0f));
    coverLoopAssistLabel.setColour(juce::Label::textColourId, juce::Colour(0xffcccccc));
    coverLoopAssistLabel.setJustificationType(juce::Justification::centredLeft);
    addToContent(coverLoopAssistLabel);

    coverLoopAssistToggle.setButtonText("");
    coverLoopAssistToggle.setToggleState(true, juce::dontSendNotification);
    coverLoopAssistToggle.setTooltip("extends short input audio to 32 bars for better output quality. leave on unless your input is already long enough");
    coverLoopAssistToggle.onClick = [this]()
    {
        if (onCoverLoopAssistChanged)
            onCoverLoopAssistChanged(coverLoopAssistToggle.getToggleState());
    };
    addToContent(coverLoopAssistToggle);

    coverTrimToInputLabel.setText("trim to input", juce::dontSendNotification);
    coverTrimToInputLabel.setFont(juce::FontOptions(12.0f));
    coverTrimToInputLabel.setColour(juce::Label::textColourId, juce::Colour(0xffcccccc));
    coverTrimToInputLabel.setJustificationType(juce::Justification::centredLeft);
    addToContent(coverTrimToInputLabel);

    coverTrimToInputToggle.setButtonText("");
    coverTrimToInputToggle.setToggleState(true, juce::dontSendNotification);
    coverTrimToInputToggle.setTooltip("trim output to your input length. disable for full 32-bar output");
    coverTrimToInputToggle.onClick = [this]()
    {
        if (onCoverTrimToInputChanged)
            onCoverTrimToInputChanged(coverTrimToInputToggle.getToggleState());
    };
    addToContent(coverTrimToInputToggle);

    coverUseSrcAsRefToggle.setButtonText("use source as reference");
    coverUseSrcAsRefToggle.setToggleState(false, juce::dontSendNotification);
    coverUseSrcAsRefToggle.setTooltip("pass source audio as ref_audio for subtler transformation that retains more of the original sound");
    coverUseSrcAsRefToggle.onClick = [this]()
    {
        if (onCoverUseSrcAsRefChanged)
            onCoverUseSrcAsRefChanged(coverUseSrcAsRefToggle.getToggleState());
    };
    addToContent(coverUseSrcAsRefToggle);

    coverGenerateButton.setButtonText("remix with carey");
    coverGenerateButton.setButtonStyle(CustomButton::ButtonStyle::Terry);
    coverGenerateButton.setTooltip("send audio to carey cover mode for remix/arrangement");
    coverGenerateButton.setEnabled(false);
    coverGenerateButton.onClick = [this]()
    {
        if (onCoverGenerate)
            onCoverGenerate();
    };
    addAndMakeVisible(coverGenerateButton);

    // The complete tab: ace-step's complete task arranges the ticked tracks
    // around the recording, styled by a caption for the whole song.
    arrangeTracksLabel.setText("tracks to add", juce::dontSendNotification);
    arrangeTracksLabel.setFont(juce::FontOptions(12.0f));
    arrangeTracksLabel.setColour(juce::Label::textColourId, juce::Colour(0xffcccccc));
    arrangeTracksLabel.setJustificationType(juce::Justification::centredLeft);
    const juce::String arrangeTracksTip = "these are super optimistic. expect a lot of instrument bleed and happy accidents";
    arrangeTracksLabel.setTooltip(arrangeTracksTip);
    addToContent(arrangeTracksLabel);

    for (const auto& track : trackNames())
    {
        auto* toggle = arrangeTrackToggles.add(new juce::ToggleButton(track.replace("_", " ")));
        toggle->setToggleState(track == "drums" || track == "bass", juce::dontSendNotification);
        toggle->setColour(juce::ToggleButton::textColourId, juce::Colour(0xffcccccc));
        toggle->setColour(juce::ToggleButton::tickColourId, Theme::Colors::Terry);
        toggle->setTooltip(arrangeTracksTip);
        toggle->onClick = [this]()
        {
            if (onArrangeTracksChanged)
                onArrangeTracksChanged(getArrangeTracks());
        };
        addToContent(*toggle);
    }

    arrangeCaptionLabel.setText("caption", juce::dontSendNotification);
    arrangeCaptionLabel.setFont(juce::FontOptions(12.0f));
    arrangeCaptionLabel.setColour(juce::Label::textColourId, juce::Colour(0xffcccccc));
    arrangeCaptionLabel.setJustificationType(juce::Justification::centredLeft);
    addToContent(arrangeCaptionLabel);

    arrangeCaptionPopoutButton.setButtonText("");
    arrangeCaptionPopoutButton.setButtonStyle(CustomButton::ButtonStyle::Terry);
    arrangeCaptionPopoutButton.setTooltip("open full caption editor");
    arrangeCaptionPopoutButton.onClick = [this]()
    {
        openCaptionPopout(CaptionPopoutTarget::Arrange,
                          arrangeCaptionEditor,
                          "describe the whole song you want around your recording...",
                          [this]()
                          {
                              if (onArrangeCaptionDiceRequested)
                                  onArrangeCaptionDiceRequested();
                          });
    };
    arrangeCaptionPopoutButton.onPaint = [this](juce::Graphics& g, juce::Rectangle<int> bounds)
    {
        drawPopoutIcon(g, bounds.toFloat().reduced(2.0f), arrangeCaptionPopoutButton.isMouseOver(), arrangeCaptionPopoutButton.isDown());
    };
    addToContent(arrangeCaptionPopoutButton);

    arrangeCaptionEditor.setTextToShowWhenEmpty("describe the whole song you want around your recording...", juce::Colour(0xff666666));
    arrangeCaptionEditor.setMultiLine(false);
    arrangeCaptionEditor.setReturnKeyStartsNewLine(false);
    arrangeCaptionEditor.setScrollbarsShown(false);
    arrangeCaptionEditor.onTextChange = [this]()
    {
        syncActiveCaptionPopout(CaptionPopoutTarget::Arrange, arrangeCaptionEditor.getText());
        if (onArrangeCaptionChanged)
            onArrangeCaptionChanged(arrangeCaptionEditor.getText());
    };
    addToContent(arrangeCaptionEditor);

    arrangeCaptionDiceButton.setButtonText("");
    arrangeCaptionDiceButton.setButtonStyle(CustomButton::ButtonStyle::Terry);
    arrangeCaptionDiceButton.setTooltip("a caption the chosen lora was trained with, or a built-in one");
    arrangeCaptionDiceButton.onClick = [this]()
    {
        if (onArrangeCaptionDiceRequested)
            onArrangeCaptionDiceRequested();
    };
    arrangeCaptionDiceButton.onPaint = [this](juce::Graphics& g, juce::Rectangle<int> bounds)
    {
        drawDiceIcon(g, bounds.toFloat().reduced(2.0f), arrangeCaptionDiceButton.isMouseOver(), arrangeCaptionDiceButton.isDown());
    };
    addToContent(arrangeCaptionDiceButton);

    arrangeLyricsButton.setButtonText("lyrics");
    arrangeLyricsButton.setButtonStyle(CustomButton::ButtonStyle::Terry);
    arrangeLyricsButton.setTooltip("open multiline lyrics editor (optional)");
    arrangeLyricsButton.onClick = [this]() { openLyricsEditor(); };
    addToContent(arrangeLyricsButton);

    arrangeUseLoraToggle.setButtonText("use lora");
    arrangeUseLoraToggle.setToggleState(false, juce::dontSendNotification);
    arrangeUseLoraToggle.setEnabled(false);
    arrangeUseLoraToggle.onClick = [this]()
    {
        const bool enabled = arrangeUseLoraToggle.getToggleState() && !arrangeLoraOptionValues.isEmpty();
        arrangeUseLoraToggle.setToggleState(enabled, juce::dontSendNotification);
        if (onArrangeUseLoraChanged)
            onArrangeUseLoraChanged(enabled);
        updateContentLayout();
    };
    addToContent(arrangeUseLoraToggle);

    const auto prepareLabel = [this](juce::Label& label, const juce::String& text)
    {
        label.setText(text, juce::dontSendNotification);
        label.setFont(juce::FontOptions(12.0f));
        label.setColour(juce::Label::textColourId, juce::Colour(0xffcccccc));
        label.setJustificationType(juce::Justification::centredLeft);
        addToContent(label);
    };

    prepareLabel(arrangeLoraLabel, "lora");
    arrangeLoraComboBox.setTextWhenNothingSelected("select lora...");
    arrangeLoraComboBox.setTooltip("choose which backend LoRA adapter to use for complete mode");
    arrangeLoraComboBox.setEnabled(false);
    arrangeLoraComboBox.onChange = [this]()
    {
        if (onArrangeLoraChanged)
            onArrangeLoraChanged(getArrangeSelectedLora());
    };
    addToContent(arrangeLoraComboBox);

    prepareLabel(arrangeLoraScaleLabel, "lora strength");
    arrangeLoraScaleSlider.setRange(0.0, 1.0, 0.01);
    arrangeLoraScaleSlider.setValue(1.0);
    arrangeLoraScaleSlider.setNumDecimalPlacesToDisplay(2);
    arrangeLoraScaleSlider.setTextBoxStyle(juce::Slider::TextBoxRight, false, 70, 20);
    arrangeLoraScaleSlider.setTooltip("LoRA strength: 0 = base model, 1 = full adapter");
    arrangeLoraScaleSlider.setEnabled(false);
    arrangeLoraScaleSlider.onValueChange = [this]()
    {
        if (onArrangeLoraScaleChanged)
            onArrangeLoraScaleChanged(getArrangeLoraScale());
    };
    addToContent(arrangeLoraScaleSlider);

    arrangeAdvancedToggle.setButtonText(juce::String::fromUTF8("advanced \xe2\x96\xb6"));
    arrangeAdvancedToggle.setButtonStyle(CustomButton::ButtonStyle::Inactive);
    arrangeAdvancedToggle.setTooltip("show/hide advanced generation settings");
    arrangeAdvancedToggle.onClick = [this]()
    {
        setArrangeAdvancedOpen(!arrangeAdvancedOpen);
        if (onLayoutHeightChanged)
            onLayoutHeightChanged();
    };
    addToContent(arrangeAdvancedToggle);

    prepareLabel(arrangeStrengthLabel, "audio strength");
    arrangeStrengthSlider.setRange(0.0, 1.0, 0.01);
    arrangeStrengthSlider.setValue(1.0);
    arrangeStrengthSlider.setNumDecimalPlacesToDisplay(2);
    arrangeStrengthSlider.setTextBoxStyle(juce::Slider::TextBoxRight, false, 70, 20);
    arrangeStrengthSlider.setTooltip("fraction of steps that hear your recording. 1.0 keeps the new tracks locked to it; lower lets them drift");
    arrangeStrengthSlider.onValueChange = [this]()
    {
        if (onArrangeStrengthChanged)
            onArrangeStrengthChanged(getArrangeStrength());
    };
    addToContent(arrangeStrengthSlider);

    prepareLabel(arrangeStepsLabel, "steps");
    arrangeStepsSlider.setRange(32, 100, 1);
    arrangeStepsSlider.setValue(50);
    arrangeStepsSlider.setTextBoxStyle(juce::Slider::TextBoxRight, false, 70, 20);
    arrangeStepsSlider.setTooltip("diffusion steps. more = refined but slower. recommended: 50");
    arrangeStepsSlider.onValueChange = [this]()
    {
        if (onArrangeStepsChanged)
            onArrangeStepsChanged(getArrangeSteps());
    };
    addToContent(arrangeStepsSlider);

    prepareLabel(arrangeCfgLabel, "cfg scale");
    arrangeCfgSlider.setRange(3.0, 10.0, 0.1);
    arrangeCfgSlider.setValue(7.0);
    arrangeCfgSlider.setNumDecimalPlacesToDisplay(1);
    arrangeCfgSlider.setTextBoxStyle(juce::Slider::TextBoxRight, false, 70, 20);
    arrangeCfgSlider.setTooltip("cfg scale - how strongly the model follows the caption. 3=loose, 7=balanced, 10=strict");
    arrangeCfgSlider.onValueChange = [this]()
    {
        if (onArrangeCfgChanged)
            onArrangeCfgChanged(getArrangeCfg());
    };
    addToContent(arrangeCfgSlider);

    prepareLabel(arrangeLoopAssistLabel, "loop assist");
    arrangeLoopAssistToggle.setToggleState(true, juce::dontSendNotification);
    arrangeLoopAssistToggle.setTooltip("extends short input audio to 32 bars for better output quality. leave on unless your input is already long enough");
    arrangeLoopAssistToggle.onClick = [this]()
    {
        if (onArrangeLoopAssistChanged)
            onArrangeLoopAssistChanged(arrangeLoopAssistToggle.getToggleState());
    };
    addToContent(arrangeLoopAssistToggle);

    prepareLabel(arrangeTrimToInputLabel, "trim to input");
    arrangeTrimToInputToggle.setToggleState(true, juce::dontSendNotification);
    arrangeTrimToInputToggle.setTooltip("trim output to your input length. disable for full 32-bar output");
    arrangeTrimToInputToggle.onClick = [this]()
    {
        if (onArrangeTrimToInputChanged)
            onArrangeTrimToInputChanged(arrangeTrimToInputToggle.getToggleState());
    };
    addToContent(arrangeTrimToInputToggle);

    arrangeGenerateButton.setButtonText("complete with carey");
    arrangeGenerateButton.setButtonStyle(CustomButton::ButtonStyle::Terry);
    arrangeGenerateButton.setEnabled(false);
    arrangeGenerateButton.onClick = [this]()
    {
        if (onArrangeGenerate)
            onArrangeGenerate();
    };
    addAndMakeVisible(arrangeGenerateButton);

    arrangeInfoLabel.setText("complete arranges the ticked tracks around your recording, in the style of the caption. it uses the base model.", juce::dontSendNotification);
    arrangeInfoLabel.setFont(juce::FontOptions(11.0f));
    arrangeInfoLabel.setColour(juce::Label::textColourId, juce::Colour(0xffaaaaaa));
    arrangeInfoLabel.setJustificationType(juce::Justification::centred);
    addToContent(arrangeInfoLabel);

    coverInfoLabel.setText("cover mode remixes your audio into a new arrangement guided by the caption. adjust noise/audio strength to control faithfulness vs. creativity.", juce::dontSendNotification);
    coverInfoLabel.setFont(juce::FontOptions(11.0f));
    coverInfoLabel.setColour(juce::Label::textColourId, juce::Colour(0xffaaaaaa));
    coverInfoLabel.setJustificationType(juce::Justification::centred);
    addToContent(coverInfoLabel);

    extractTrackLabel.setText("track", juce::dontSendNotification);
    extractTrackLabel.setFont(juce::FontOptions(12.0f));
    extractTrackLabel.setColour(juce::Label::textColourId, juce::Colour(0xffcccccc));
    extractTrackLabel.setJustificationType(juce::Justification::centredLeft);
    addToContent(extractTrackLabel);

    initializeExtractTrackOptions();
    extractTrackComboBox.setTextWhenNothingSelected("select stem to extract...");
    extractTrackComboBox.setTooltip("drums and vocals are the most reliable. other stems are still experimental.");
    extractTrackComboBox.onChange = [this]()
    {
        if (onExtractTrackChanged)
            onExtractTrackChanged(getExtractTrackName());
    };
    extractTrackComboBox.setSelectedId(1, juce::dontSendNotification);
    addToContent(extractTrackComboBox);

    extractBpmLabel.setText("bpm", juce::dontSendNotification);
    extractBpmLabel.setFont(juce::FontOptions(12.0f));
    extractBpmLabel.setColour(juce::Label::textColourId, juce::Colour(0xffcccccc));
    extractBpmLabel.setJustificationType(juce::Justification::centredLeft);
    addToContent(extractBpmLabel);

    extractBpmSlider.setRange(20, 300, 1);
    extractBpmSlider.setValue(120);
    extractBpmSlider.setTextBoxStyle(juce::Slider::TextBoxRight, false, 70, 20);
    extractBpmSlider.setTooltip("BPM for the source audio. extract works best when this matches the input.");
    extractBpmSlider.onValueChange = [this]()
    {
        if (onExtractBpmChanged)
            onExtractBpmChanged(getExtractBpm());
    };
    addToContent(extractBpmSlider);

    extractAdvancedToggle.setButtonText(juce::String::fromUTF8("advanced \xe2\x96\xb6"));
    extractAdvancedToggle.setButtonStyle(CustomButton::ButtonStyle::Inactive);
    extractAdvancedToggle.setTooltip("show/hide advanced extraction settings");
    extractAdvancedToggle.onClick = [this]() {
        extractAdvancedOpen = !extractAdvancedOpen;
        extractAdvancedToggle.setButtonText(extractAdvancedOpen
            ? juce::String::fromUTF8("advanced \xe2\x96\xbc")
            : juce::String::fromUTF8("advanced \xe2\x96\xb6"));
        updateContentLayout();
        if (onLayoutHeightChanged)
            onLayoutHeightChanged();
    };
    addToContent(extractAdvancedToggle);

    extractStepsLabel.setText("steps", juce::dontSendNotification);
    extractStepsLabel.setFont(juce::FontOptions(12.0f));
    extractStepsLabel.setColour(juce::Label::textColourId, juce::Colour(0xffcccccc));
    extractStepsLabel.setJustificationType(juce::Justification::centredLeft);
    addToContent(extractStepsLabel);

    extractStepsSlider.setRange(32, 100, 1);
    extractStepsSlider.setValue(kDefaultExtractSteps);
    extractStepsSlider.setTextBoxStyle(juce::Slider::TextBoxRight, false, 70, 20);
    extractStepsSlider.setTooltip("diffusion steps for extract. more = slower but usually cleaner. recommended: 80");
    extractStepsSlider.onValueChange = [this]()
    {
        if (onExtractStepsChanged)
            onExtractStepsChanged(getExtractSteps());
    };
    addToContent(extractStepsSlider);

    extractCfgLabel.setText("cfg scale", juce::dontSendNotification);
    extractCfgLabel.setFont(juce::FontOptions(12.0f));
    extractCfgLabel.setColour(juce::Label::textColourId, juce::Colour(0xffcccccc));
    extractCfgLabel.setJustificationType(juce::Justification::centredLeft);
    addToContent(extractCfgLabel);

    extractCfgSlider.setRange(3.0, 10.0, 0.1);
    extractCfgSlider.setValue(kDefaultExtractCfg);
    extractCfgSlider.setNumDecimalPlacesToDisplay(1);
    extractCfgSlider.setTextBoxStyle(juce::Slider::TextBoxRight, false, 70, 20);
    extractCfgSlider.setTooltip("guidance scale for extract. recommended: 10.0");
    extractCfgSlider.onValueChange = [this]()
    {
        if (onExtractCfgChanged)
            onExtractCfgChanged(getExtractCfg());
    };
    addToContent(extractCfgSlider);

    extractGenerateButton.setButtonText(juce::String::fromUTF8("extract with carey \xe2\x9a\xa0"));
    extractGenerateButton.setButtonStyle(CustomButton::ButtonStyle::Terry);
    extractGenerateButton.setTooltip("we're still figuring out how to use this properly. if you have a stem separator it may work better");
    extractGenerateButton.setEnabled(false);
    extractGenerateButton.onClick = [this]()
    {
        if (onExtractGenerate)
            onExtractGenerate();
    };
    addAndMakeVisible(extractGenerateButton);

    extractInfoLabel.setText("drums and vocals work best. other stem types are still experimental.", juce::dontSendNotification);
    extractInfoLabel.setFont(juce::FontOptions(11.0f));
    extractInfoLabel.setColour(juce::Label::textColourId, juce::Colour(0xffaaaaaa));
    extractInfoLabel.setJustificationType(juce::Justification::centred);
    addToContent(extractInfoLabel);

    updateCompleteModelSelectorCopy();
    updateCoverModelSelectorCopy();
    updateCoverModelControls(false);
    updateLyricsButtonLabels();
    setCurrentSubTabInternal(SubTab::Lego, false);
}

juce::String CareyUI::getCompleteModel() const
{
    if (completeSftModelToggle.getToggleState())
        return "sft";
    if (completeBaseModelToggle.getToggleState())
        return "base";
    return "turbo";
}

void CareyUI::setCompleteModel(const juce::String& model)
{
    const juce::String normalized = model.trim().toLowerCase();
    const bool useTurboModel = normalized.isEmpty() || normalized.contains("turbo");
    const bool useSftModel = !useTurboModel && normalized.contains("sft");
    const bool useBaseModel = !useTurboModel && !useSftModel;

    completeTurboModelToggle.setToggleState(useTurboModel, juce::dontSendNotification);
    completeBaseModelToggle.setToggleState(useBaseModel, juce::dontSendNotification);
    completeSftModelToggle.setToggleState(useSftModel, juce::dontSendNotification);

    updateCompleteModelControls(true);
}

void CareyUI::setAvailableDits(const juce::StringArray& dits)
{
    availableDits = dits;
    updateModelFamilyButtons();
    updateCompleteModelControls(false);
    updateCoverModelControls(false);
}

void CareyUI::setModelFamilyXl(bool xl)
{
    modelFamilyXl = xl;
    updateModelFamilyButtons();
    updateCompleteModelControls(false);
    updateCoverModelControls(false);
}

// Whether the backend lists `variant` (base, sft or turbo) in the chosen
// family. Before the backend has answered, every variant counts.
bool CareyUI::isVariantAvailable(const juce::String& variant) const
{
    return availableDits.isEmpty() || carey_native::resolveDit(availableDits, variant, modelFamilyXl).isNotEmpty();
}

void CareyUI::updateModelFamilyButtons()
{
    const auto familyAvailable = [this](bool xl)
    {
        if (availableDits.isEmpty())
            return true;
        for (const auto* variant : { "base", "sft", "turbo" })
            if (carey_native::resolveDit(availableDits, variant, xl).isNotEmpty())
                return true;
        return false;
    };
    modelFamily2bButton.setEnabled(familyAvailable(false));
    modelFamilyXlButton.setEnabled(familyAvailable(true));
    modelFamily2bButton.setButtonStyle(!modelFamilyXl ? CustomButton::ButtonStyle::Terry : CustomButton::ButtonStyle::Inactive);
    modelFamilyXlButton.setButtonStyle(modelFamilyXl ? CustomButton::ButtonStyle::Terry : CustomButton::ButtonStyle::Inactive);
    const juce::String tip = "model size for every carey mode: 2B is lighter, XL (4B) sounds richer and needs about 16 GB of VRAM. "
                             "loras only work on the size they were trained on. download models in gary4local.";
    modelFamily2bButton.setTooltip(familyAvailable(false) ? tip : "no 2B carey models on this backend. " + tip);
    modelFamilyXlButton.setTooltip(familyAvailable(true) ? tip : "no XL carey models on this backend. " + tip);
}

void CareyUI::setCompleteMaximumDurationSeconds(int seconds)
{
    const int maximumSeconds = juce::jmax(30, seconds);
    const int previousValue = getCompleteDurationSeconds();
    const int clampedValue = juce::jlimit(30, maximumSeconds, previousValue);

    completeDurationSlider.setRange(30, maximumSeconds, 1);
    completeDurationSlider.setValue(clampedValue, juce::dontSendNotification);
    completeDurationSlider.setTooltip(
        "output duration in seconds (30-" + juce::String(maximumSeconds)
        + "). includes your input audio at the start");

    if (clampedValue != previousValue && onCompleteDurationChanged)
        onCompleteDurationChanged(clampedValue);
}

void CareyUI::updateCompleteModelSelectorCopy()
{
    const juce::String missing = " this backend has no such model at the chosen size; download it in gary4local.";
    completeModelLabel.setTooltip("turbo is fixed at 8 steps / cfg 1.0. base and sft keep editable steps and cfg. the 2B / XL buttons above pick the size.");

    completeTurboModelToggle.setButtonText("turbo");
    completeTurboModelToggle.setTooltip("fast model, fixed at 8 steps and cfg 1.0." + juce::String(isVariantAvailable("turbo") ? "" : missing));
    completeTurboModelToggle.setEnabled(isVariantAvailable("turbo"));

    completeBaseModelToggle.setButtonText("base");
    completeBaseModelToggle.setTooltip("base model with editable steps and cfg." + juce::String(isVariantAvailable("base") ? "" : missing));
    completeBaseModelToggle.setEnabled(isVariantAvailable("base"));

    completeSftModelToggle.setButtonText("sft");
    completeSftModelToggle.setTooltip("sft model with editable steps and cfg." + juce::String(isVariantAvailable("sft") ? "" : missing));
    completeSftModelToggle.setEnabled(isVariantAvailable("sft"));
}

juce::String CareyUI::getCoverModel() const
{
    return coverBaseModelToggle.getToggleState() ? "base" : "turbo";
}

void CareyUI::setCoverModel(const juce::String& model)
{
    const juce::String normalized = model.trim().toLowerCase();
    const bool useTurboModel = normalized.isEmpty() || normalized.contains("turbo");

    coverTurboModelToggle.setToggleState(useTurboModel, juce::dontSendNotification);
    coverBaseModelToggle.setToggleState(!useTurboModel, juce::dontSendNotification);

    updateCoverModelControls(true);
}

void CareyUI::setCoverModelSelectionEnabled(bool enabled)
{
    if (coverModelSelectionEnabled == enabled)
        return;

    coverModelSelectionEnabled = enabled;
    if (!coverModelSelectionEnabled)
        setCoverModel("turbo");
    else
        updateCoverModelControls(true);

    updateContentLayout();
}

void CareyUI::setCoverSteps(int steps)
{
    if (getCoverModel().containsIgnoreCase("turbo"))
        coverStepsSlider.setValue(kFixedCoverSteps, juce::dontSendNotification);
    else
        coverStepsSlider.setValue(juce::jlimit(8, 100, steps), juce::dontSendNotification);
}

void CareyUI::setCoverCfg(double value)
{
    if (getCoverModel().containsIgnoreCase("turbo"))
        coverCfgSlider.setValue(kFixedCoverCfg, juce::dontSendNotification);
    else
        coverCfgSlider.setValue(juce::jlimit(3.0, 10.0, value), juce::dontSendNotification);
}

void CareyUI::updateCoverModelSelectorCopy()
{
    const juce::String missing = " this backend has no such model at the chosen size; download it in gary4local.";
    coverModelLabel.setTooltip("turbo is fixed at 8 steps / cfg 1.0. base unlocks editable steps and cfg. the 2B / XL buttons above pick the size.");

    coverTurboModelToggle.setButtonText("turbo");
    coverTurboModelToggle.setTooltip("fast model, fixed at 8 steps and cfg 1.0." + juce::String(isVariantAvailable("turbo") ? "" : missing));
    coverTurboModelToggle.setEnabled(isVariantAvailable("turbo"));

    coverBaseModelToggle.setButtonText("base");
    coverBaseModelToggle.setTooltip("base model with editable steps and cfg." + juce::String(isVariantAvailable("base") ? "" : missing));
    coverBaseModelToggle.setEnabled(isVariantAvailable("base"));
}

CareyUI::~CareyUI()
{
    closeAuxiliaryWindows();

    if (contentViewport != nullptr)
        contentViewport->getVerticalScrollBar().setLookAndFeel(nullptr);
}

juce::int64 CareyUI::getSeed() const
{
    if (!useSeedToggle.getToggleState())
        return -1;

    const auto text = seedEditor.getText().trim();
    if (text.isEmpty())
        return -1;

    return text.getLargeIntValue();
}

void CareyUI::setSeedState(bool enabled, const juce::String& seedText)
{
    useSeedToggle.setToggleState(enabled, juce::dontSendNotification);
    seedEditor.setText(seedText.trim(), false);
    seedEditor.setEnabled(enabled);
    seedEditor.setAlpha(enabled ? 1.0f : 0.45f);
}

void CareyUI::setLastSeed(const juce::String& seed)
{
    const auto trimmed = seed.trim();
    if (trimmed.isEmpty())
        return;

    lastSeed = trimmed;
    lastSeedLabel.setText("last seed: " + trimmed, juce::dontSendNotification);
    seedEditor.setText(trimmed, false);
}

void CareyUI::paint(juce::Graphics&)
{
}

void CareyUI::resized()
{
    constexpr int margin = 12;
    auto area = getLocalBounds().reduced(margin);

    titleBounds = area.removeFromTop(30);
    careyLabel.setBounds(titleBounds);

    area.removeFromTop(6);
    auto subTabRow = area.removeFromTop(30);
    // Each tab gets its label's width plus an equal share of the rest, so a
    // label with a warning sign is not cut short to keep the tabs equal.
    juce::Array<CustomButton*> tabs { &generateSubTabButton, &legoSubTabButton, &arrangeSubTabButton,
                                      &completeSubTabButton, &coverSubTabButton };
    if constexpr (kExtractTabVisible)
        tabs.add(&extractSubTabButton);
    const juce::Font tabFont(Theme::Fonts::Body);
    juce::Array<int> labelWidths;
    int labelsWidth = 0;
    for (auto* tab : tabs)
    {
        const int width = juce::roundToInt(std::ceil(juce::GlyphArrangement::getStringWidth(tabFont, tab->getButtonText()))) + 12;
        labelWidths.add(width);
        labelsWidth += width;
    }
    const int rowWidth = subTabRow.getWidth();
    const int spare = juce::jmax(0, rowWidth - labelsWidth) / tabs.size();
    for (int i = 0; i < tabs.size(); ++i)
    {
        // Too narrow for every label: shrink them all in proportion.
        const int width = labelsWidth > rowWidth ? labelWidths[i] * rowWidth / labelsWidth : labelWidths[i] + spare;
        tabs[i]->setBounds((i == tabs.size() - 1 ? subTabRow : subTabRow.removeFromLeft(width)).reduced(2, 2));
    }

    const bool showGlobalMusicFields = (currentSubTab != SubTab::Extract);
    keyScaleLabel.setVisible(showGlobalMusicFields);
    keyRootComboBox.setVisible(showGlobalMusicFields);
    keyModeComboBox.setVisible(showGlobalMusicFields && keyRootComboBox.getSelectedId() > 1);
    timeSigLabel.setVisible(showGlobalMusicFields);
    timeSigComboBox.setVisible(showGlobalMusicFields);

    area.removeFromTop(4);
    auto keyRow = area.removeFromTop(22);
    if (showGlobalMusicFields)
    {
        keyScaleLabel.setBounds(keyRow.removeFromLeft(26));
        keyRow.removeFromLeft(4);
        keyRootComboBox.setBounds(keyRow.removeFromLeft(72));
        if (keyModeComboBox.getSelectedId() > 0 && keyModeComboBox.isVisible())
        {
            keyRow.removeFromLeft(4);
            keyModeComboBox.setBounds(keyRow.removeFromLeft(68));
        }
        keyRow.removeFromLeft(4);
        timeSigLabel.setBounds(keyRow.removeFromLeft(30));
        keyRow.removeFromLeft(4);
        timeSigComboBox.setBounds(keyRow.removeFromLeft(68));
    }
    area.removeFromTop(4);

    // Each sub-tab's action button stays in a footer at the bottom, and the
    // controls between it and the key row scroll when the panel is short.
    // Only the current sub-tab's button is visible.
    auto footer = area.removeFromBottom(ScrollingPanel::kFooterHeight);
    const auto actionBounds = footer.withSizeKeepingCentre(footer.getWidth(), ScrollingPanel::kFooterButtonHeight)
                                  .reduced(juce::jmin(50, footer.getWidth() / 8), 0);
    for (auto* button : { &legoGenerateButton, &completeGenerateButton, &coverGenerateButton,
                          &arrangeGenerateButton, &extractGenerateButton })
        button->setBounds(actionBounds);

    if (contentViewport != nullptr)
        contentViewport->setBounds(area);

    updateContentLayout();
}

void CareyUI::addToContent(juce::Component& component)
{
    if (contentComponent != nullptr)
        contentComponent->addAndMakeVisible(component);
}

void CareyUI::setCurrentSubTabInternal(SubTab tab, bool notify)
{
    // A state saved before extract was hidden may still name it.
    if (tab == SubTab::Extract && ! kExtractTabVisible)
        tab = SubTab::Lego;

    if (currentSubTab == tab && notify)
        return;

    currentSubTab = tab;
    updateSubTabButtonStyles();
    setGenerateButtonEnabled(lastBackendOnline, lastHasInputAudio, lastIsGenerating);
    resized();

    if (notify && onSubTabChanged)
        onSubTabChanged(currentSubTab);
}

void CareyUI::updateSubTabButtonStyles()
{
    generateSubTabButton.setButtonStyle(currentSubTab == SubTab::Generate
        ? CustomButton::ButtonStyle::Terry : CustomButton::ButtonStyle::Inactive);
    arrangeSubTabButton.setButtonStyle(currentSubTab == SubTab::Complete
        ? CustomButton::ButtonStyle::Terry : CustomButton::ButtonStyle::Inactive);
    legoSubTabButton.setButtonStyle(currentSubTab == SubTab::Lego
        ? CustomButton::ButtonStyle::Terry : CustomButton::ButtonStyle::Inactive);
    completeSubTabButton.setButtonStyle(currentSubTab == SubTab::Continue
        ? CustomButton::ButtonStyle::Terry : CustomButton::ButtonStyle::Inactive);
    coverSubTabButton.setButtonStyle(currentSubTab == SubTab::Cover
        ? CustomButton::ButtonStyle::Terry : CustomButton::ButtonStyle::Inactive);
    extractSubTabButton.setButtonStyle(currentSubTab == SubTab::Extract
        ? CustomButton::ButtonStyle::Terry : CustomButton::ButtonStyle::Inactive);
}

void CareyUI::updateContentLayout()
{
    if (contentComponent == nullptr || contentViewport == nullptr)
        return;

    ScrollingPanel::fitContent(*contentViewport, *contentComponent,
                               [this](int width) { return layoutContent(width); }, 220);
}

int CareyUI::layoutContent(int contentWidth)
{
    const bool showingLego = (currentSubTab == SubTab::Lego);
    // Generate shares continue's panel, less what concerns a recording.
    const bool showingComplete = (currentSubTab == SubTab::Continue || currentSubTab == SubTab::Generate);
    const bool showingGenerate = (currentSubTab == SubTab::Generate);
    const bool showingCover = (currentSubTab == SubTab::Cover);
    const bool showingArrange = (currentSubTab == SubTab::Complete);
    const bool showingExtract = (currentSubTab == SubTab::Extract);
    setLegoControlsVisible(showingLego);
    setArrangeControlsVisible(showingArrange);
    setCompleteControlsVisible(showingComplete);
    setCoverControlsVisible(showingCover);
    setExtractControlsVisible(showingExtract);

    const bool showingSeededMode = showingLego || showingComplete || showingCover || showingArrange;
    const bool showSeedControls = (showingLego && legoAdvancedOpen)
        || (showingComplete && completeAdvancedOpen)
        || (showingCover && coverAdvancedOpen)
        || (showingArrange && arrangeAdvancedOpen);
    useSeedToggle.setVisible(showSeedControls);
    seedEditor.setVisible(showSeedControls);
    const bool showModelSize = showSeedControls && modelFamilySelectable;
    modelFamilyLabel.setVisible(showModelSize);
    modelFamily2bButton.setVisible(showModelSize);
    modelFamilyXlButton.setVisible(showModelSize);
    lastSeedLabel.setVisible(showingSeededMode);

    constexpr int sidePadding = 8;
    int y = 8;
    auto contentArea = juce::Rectangle<int>(0, 0, contentWidth, 0);
    juce::ignoreUnused(contentArea);

    const auto fullRow = [&](int height) { return juce::Rectangle<int>(sidePadding, y, contentWidth - (sidePadding * 2), height); };

    // The model size row, first in every tab's advanced settings: one choice for all of carey.
    const auto layoutModelSizeRow = [&]()
    {
        if (!modelFamilySelectable)
            return;
        auto row = fullRow(28);
        modelFamilyLabel.setBounds(row.removeFromLeft(110));
        constexpr int buttonWidth = 56;
        modelFamily2bButton.setBounds(row.removeFromLeft(buttonWidth).reduced(0, 2));
        row.removeFromLeft(6);
        modelFamilyXlButton.setBounds(row.removeFromLeft(buttonWidth).reduced(0, 2));
        y += 36;
    };

    if (showingLego)
    {
        captionLabel.setBounds(fullRow(18));
        y += 20;

        auto captionRow = fullRow(28);
        auto lyricsBounds = captionRow.removeFromRight(64);
        captionRow.removeFromRight(4);
        auto diceBounds = captionRow.removeFromRight(22);
        captionRow.removeFromRight(4);
        auto popoutBounds = captionRow.removeFromLeft(22);
        captionRow.removeFromLeft(4);
        captionEditor.setBounds(captionRow);
        const auto popoutSquare = popoutBounds.withHeight(22).withY(popoutBounds.getY() + 3);
        captionPopoutButton.setBounds(popoutSquare);
        const auto diceSquare = diceBounds.withHeight(22).withY(diceBounds.getY() + 3);
        captionDiceButton.setBounds(diceSquare);
        legoLyricsButton.setBounds(lyricsBounds.withHeight(24).withY(lyricsBounds.getY() + 2));
        y += 36;

        trackLabel.setBounds(fullRow(18));
        y += 20;

        trackComboBox.setBounds(fullRow(28));
        y += 36;

        legoAdvancedToggle.setBounds(fullRow(26));
        y += 32;

        if (legoAdvancedOpen)
        {
            layoutModelSizeRow();

            legoUseLoraToggle.setBounds(fullRow(22));
            y += 30;

            if (legoUseLoraToggle.getToggleState() && !legoLoraOptionValues.isEmpty())
            {
                auto legoLoraRow = fullRow(28);
                legoLoraLabel.setBounds(legoLoraRow.removeFromLeft(110));
                legoLoraComboBox.setBounds(legoLoraRow);
                y += 36;

                auto legoLoraScaleRow = fullRow(28);
                legoLoraScaleLabel.setBounds(legoLoraScaleRow.removeFromLeft(110));
                legoLoraScaleSlider.setBounds(legoLoraScaleRow);
                y += 36;
            }

            auto stepsRow = fullRow(28);
            stepsLabel.setBounds(stepsRow.removeFromLeft(60));
            stepsSlider.setBounds(stepsRow);
            y += 36;

            auto legoCfgRow = fullRow(28);
            legoCfgLabel.setBounds(legoCfgRow.removeFromLeft(60));
            legoCfgSlider.setBounds(legoCfgRow);
            y += 36;

            auto assistRow = fullRow(22);
            auto leftAssist = assistRow.removeFromLeft(assistRow.getWidth() / 2);
            loopAssistLabel.setBounds(leftAssist.removeFromLeft(80));
            loopAssistToggle.setBounds(leftAssist.removeFromLeft(22));

            trimToInputLabel.setBounds(assistRow.removeFromLeft(90));
            trimToInputToggle.setBounds(assistRow.removeFromLeft(22));
            y += 30;

            auto seedRow = fullRow(22);
            useSeedToggle.setBounds(seedRow.removeFromLeft(92));
            seedRow.removeFromLeft(8);
            seedEditor.setBounds(seedRow.removeFromLeft(120));
            y += 26;
        }

        lastSeedLabel.setBounds(fullRow(16));
        y += 22;

        legoInfoLabel.setBounds(fullRow(24));
        y += 32;
    }
    else if (showingComplete)
    {
        const bool isStandalone = juce::JUCEApplicationBase::isStandaloneApp();

        completeCaptionLabel.setBounds(fullRow(18));
        y += 20;

        auto completeCaptionRow = fullRow(28);
        auto completeLyricsBounds = completeCaptionRow.removeFromRight(64);
        completeCaptionRow.removeFromRight(4);
        auto completeDiceBounds = completeCaptionRow.removeFromRight(22);
        completeCaptionRow.removeFromRight(4);
        auto completePopoutBounds = completeCaptionRow.removeFromLeft(22);
        completeCaptionRow.removeFromLeft(4);
        completeCaptionEditor.setBounds(completeCaptionRow);
        const auto completePopoutSquare = completePopoutBounds.withHeight(22).withY(completePopoutBounds.getY() + 3);
        completeCaptionPopoutButton.setBounds(completePopoutSquare);
        const auto completeDiceSquare = completeDiceBounds.withHeight(22).withY(completeDiceBounds.getY() + 3);
        completeCaptionDiceButton.setBounds(completeDiceSquare);
        completeLyricsButton.setBounds(completeLyricsBounds.withHeight(24).withY(completeLyricsBounds.getY() + 2));
        y += 36;

        if (isStandalone)
        {
            completeBpmControl.setBounds(fullRow(20).withSizeKeepingCentre(76, 20));
            y += 28;
        }

        completeAdvancedToggle.setBounds(fullRow(26));
        y += 32;

        if (completeAdvancedOpen)
        {
            layoutModelSizeRow();

            auto modelRow = fullRow(28);
            completeModelLabel.setBounds(modelRow.removeFromLeft(110));
            const int toggleCount = 3;
            const int toggleGap = 8;
            const int totalGap = toggleGap * (toggleCount - 1);
            const int toggleWidth = (modelRow.getWidth() - totalGap) / toggleCount;
            completeTurboModelToggle.setBounds(modelRow.removeFromLeft(toggleWidth));
            modelRow.removeFromLeft(toggleGap);
            completeBaseModelToggle.setBounds(modelRow.removeFromLeft(toggleWidth));
            modelRow.removeFromLeft(toggleGap);
            completeSftModelToggle.setBounds(modelRow);
            y += 36;

            completeUseLoraToggle.setBounds(fullRow(22));
            y += 30;

            if (completeUseLoraToggle.getToggleState() && !completeLoraOptionValues.isEmpty())
            {
                auto completeLoraRow = fullRow(28);
                completeLoraLabel.setBounds(completeLoraRow.removeFromLeft(110));
                completeLoraComboBox.setBounds(completeLoraRow);
                y += 36;

                auto completeLoraScaleRow = fullRow(28);
                completeLoraScaleLabel.setBounds(completeLoraScaleRow.removeFromLeft(110));
                completeLoraScaleSlider.setBounds(completeLoraScaleRow);
                y += 36;
            }

            auto stepsRow = fullRow(28);
            completeStepsLabel.setBounds(stepsRow.removeFromLeft(110));
            completeStepsSlider.setBounds(stepsRow);
            y += 36;

            auto completeCfgRow = fullRow(28);
            completeCfgLabel.setBounds(completeCfgRow.removeFromLeft(110));
            completeCfgSlider.setBounds(completeCfgRow);
            y += 36;

            auto durationRow = fullRow(28);
            completeDurationLabel.setBounds(durationRow.removeFromLeft(110));
            completeDurationSlider.setBounds(durationRow);
            y += 36;

            if (!showingGenerate)
            {
                completeUseSrcAsRefToggle.setBounds(fullRow(22));
                y += 30;
            }

            auto seedRow = fullRow(22);
            useSeedToggle.setBounds(seedRow.removeFromLeft(92));
            seedRow.removeFromLeft(8);
            seedEditor.setBounds(seedRow.removeFromLeft(120));
            y += 26;
        }

        lastSeedLabel.setBounds(fullRow(16));
        y += 22;

        completeInfoLabel.setText(showingGenerate
            ? "generate makes a new piece from the caption and lyrics, no recording needed."
            : "continue extends your audio to the target length. use dice for ideas and lyrics when needed.",
            juce::dontSendNotification);
        completeCaptionEditor.setTextToShowWhenEmpty(continuePanelPlaceholder(), juce::Colour(0xff666666));
        completeInfoLabel.setBounds(fullRow(32));
        y += 40;
    }
    else if (showingCover)
    {
        coverCaptionLabel.setBounds(fullRow(18));
        y += 20;

        auto coverCaptionRow = fullRow(28);
        auto coverLyricsBounds = coverCaptionRow.removeFromRight(64);
        coverCaptionRow.removeFromRight(4);
        auto coverDiceBounds = coverCaptionRow.removeFromRight(22);
        coverCaptionRow.removeFromRight(4);
        auto coverPopoutBounds = coverCaptionRow.removeFromLeft(22);
        coverCaptionRow.removeFromLeft(4);
        coverCaptionEditor.setBounds(coverCaptionRow);
        const auto coverPopoutSquare = coverPopoutBounds.withHeight(22).withY(coverPopoutBounds.getY() + 3);
        coverCaptionPopoutButton.setBounds(coverPopoutSquare);
        const auto coverDiceSquare = coverDiceBounds.withHeight(22).withY(coverDiceBounds.getY() + 3);
        coverCaptionDiceButton.setBounds(coverDiceSquare);
        coverLyricsButton.setBounds(coverLyricsBounds.withHeight(24).withY(coverLyricsBounds.getY() + 2));
        y += 36;

        coverAdvancedToggle.setBounds(fullRow(26));
        y += 32;

        if (coverAdvancedOpen)
        {
            layoutModelSizeRow();

            if (coverModelSelectionEnabled)
            {
                auto modelRow = fullRow(28);
                coverModelLabel.setBounds(modelRow.removeFromLeft(110));
                const int toggleGap = 8;
                const int toggleWidth = (modelRow.getWidth() - toggleGap) / 2;
                coverTurboModelToggle.setBounds(modelRow.removeFromLeft(toggleWidth));
                modelRow.removeFromLeft(toggleGap);
                coverBaseModelToggle.setBounds(modelRow);
                y += 36;
            }

            coverUseLoraToggle.setBounds(fullRow(22));
            y += 30;

            if (coverUseLoraToggle.getToggleState() && !coverLoraOptionValues.isEmpty())
            {
                auto coverLoraRow = fullRow(28);
                coverLoraLabel.setBounds(coverLoraRow.removeFromLeft(110));
                coverLoraComboBox.setBounds(coverLoraRow);
                y += 36;

                auto coverLoraScaleRow = fullRow(28);
                coverLoraScaleLabel.setBounds(coverLoraScaleRow.removeFromLeft(110));
                coverLoraScaleSlider.setBounds(coverLoraScaleRow);
                y += 36;
            }

            auto noiseRow = fullRow(28);
            coverNoiseStrengthLabel.setBounds(noiseRow.removeFromLeft(110));
            coverNoiseStrengthSlider.setBounds(noiseRow);
            y += 36;

            auto audioRow = fullRow(28);
            coverAudioStrengthLabel.setBounds(audioRow.removeFromLeft(110));
            coverAudioStrengthSlider.setBounds(audioRow);
            y += 36;

            auto stepsRow = fullRow(28);
            coverStepsLabel.setBounds(stepsRow.removeFromLeft(110));
            coverStepsSlider.setBounds(stepsRow);
            y += 36;

            auto cfgRow = fullRow(28);
            coverCfgLabel.setBounds(cfgRow.removeFromLeft(110));
            coverCfgSlider.setBounds(cfgRow);
            y += 36;

            auto coverAssistRow = fullRow(22);
            auto leftCoverAssist = coverAssistRow.removeFromLeft(coverAssistRow.getWidth() / 2);
            coverLoopAssistLabel.setBounds(leftCoverAssist.removeFromLeft(80));
            coverLoopAssistToggle.setBounds(leftCoverAssist.removeFromLeft(22));

            coverTrimToInputLabel.setBounds(coverAssistRow.removeFromLeft(90));
            coverTrimToInputToggle.setBounds(coverAssistRow.removeFromLeft(22));
            y += 30;

            coverUseSrcAsRefToggle.setBounds(fullRow(22));
            y += 30;

            auto seedRow = fullRow(22);
            useSeedToggle.setBounds(seedRow.removeFromLeft(92));
            seedRow.removeFromLeft(8);
            seedEditor.setBounds(seedRow.removeFromLeft(120));
            y += 26;
        }

        lastSeedLabel.setBounds(fullRow(16));
        y += 22;

        coverInfoLabel.setBounds(fullRow(40));
        y += 48;
    }
    else if (showingArrange)
    {
        arrangeTracksLabel.setBounds(fullRow(18));
        y += 20;

        constexpr int columns = 3;
        for (int i = 0; i < arrangeTrackToggles.size(); i += columns)
        {
            auto row = fullRow(22);
            const int width = row.getWidth() / columns;
            for (int column = 0; column < columns && i + column < arrangeTrackToggles.size(); ++column)
                arrangeTrackToggles[i + column]->setBounds(row.removeFromLeft(width));
            y += 24;
        }
        y += 6;

        arrangeCaptionLabel.setBounds(fullRow(18));
        y += 20;

        auto captionRow = fullRow(28);
        auto lyricsBounds = captionRow.removeFromRight(64);
        captionRow.removeFromRight(4);
        auto diceBounds = captionRow.removeFromRight(22);
        captionRow.removeFromRight(4);
        auto popoutBounds = captionRow.removeFromLeft(22);
        captionRow.removeFromLeft(4);
        arrangeCaptionEditor.setBounds(captionRow);
        arrangeCaptionPopoutButton.setBounds(popoutBounds.withHeight(22).withY(popoutBounds.getY() + 3));
        arrangeCaptionDiceButton.setBounds(diceBounds.withHeight(22).withY(diceBounds.getY() + 3));
        arrangeLyricsButton.setBounds(lyricsBounds.withHeight(24).withY(lyricsBounds.getY() + 2));
        y += 36;

        arrangeAdvancedToggle.setBounds(fullRow(26));
        y += 32;

        if (arrangeAdvancedOpen)
        {
            layoutModelSizeRow();

            arrangeUseLoraToggle.setBounds(fullRow(22));
            y += 30;

            if (arrangeUseLoraToggle.getToggleState() && !arrangeLoraOptionValues.isEmpty())
            {
                auto loraRow = fullRow(28);
                arrangeLoraLabel.setBounds(loraRow.removeFromLeft(110));
                arrangeLoraComboBox.setBounds(loraRow);
                y += 36;

                auto loraScaleRow = fullRow(28);
                arrangeLoraScaleLabel.setBounds(loraScaleRow.removeFromLeft(110));
                arrangeLoraScaleSlider.setBounds(loraScaleRow);
                y += 36;
            }

            auto strengthRow = fullRow(28);
            arrangeStrengthLabel.setBounds(strengthRow.removeFromLeft(110));
            arrangeStrengthSlider.setBounds(strengthRow);
            y += 36;

            auto stepsRow = fullRow(28);
            arrangeStepsLabel.setBounds(stepsRow.removeFromLeft(110));
            arrangeStepsSlider.setBounds(stepsRow);
            y += 36;

            auto cfgRow = fullRow(28);
            arrangeCfgLabel.setBounds(cfgRow.removeFromLeft(110));
            arrangeCfgSlider.setBounds(cfgRow);
            y += 36;

            auto assistRow = fullRow(22);
            auto leftAssist = assistRow.removeFromLeft(assistRow.getWidth() / 2);
            arrangeLoopAssistLabel.setBounds(leftAssist.removeFromLeft(80));
            arrangeLoopAssistToggle.setBounds(leftAssist.removeFromLeft(22));
            arrangeTrimToInputLabel.setBounds(assistRow.removeFromLeft(90));
            arrangeTrimToInputToggle.setBounds(assistRow.removeFromLeft(22));
            y += 30;

            auto seedRow = fullRow(22);
            useSeedToggle.setBounds(seedRow.removeFromLeft(92));
            seedRow.removeFromLeft(8);
            seedEditor.setBounds(seedRow.removeFromLeft(120));
            y += 26;
        }

        lastSeedLabel.setBounds(fullRow(16));
        y += 22;

        arrangeInfoLabel.setBounds(fullRow(32));
        y += 40;
    }
    else
    {
        const bool isStandalone = juce::JUCEApplicationBase::isStandaloneApp();

        extractTrackLabel.setBounds(fullRow(18));
        y += 20;

        extractTrackComboBox.setBounds(fullRow(28));
        y += 36;

        if (isStandalone)
        {
            auto bpmRow = fullRow(28);
            extractBpmLabel.setBounds(bpmRow.removeFromLeft(60));
            extractBpmSlider.setBounds(bpmRow);
            y += 36;
        }

        extractAdvancedToggle.setBounds(fullRow(26));
        y += 32;

        if (extractAdvancedOpen)
        {
            auto stepsRow = fullRow(28);
            extractStepsLabel.setBounds(stepsRow.removeFromLeft(110));
            extractStepsSlider.setBounds(stepsRow);
            y += 36;

            auto cfgRow = fullRow(28);
            extractCfgLabel.setBounds(cfgRow.removeFromLeft(110));
            extractCfgSlider.setBounds(cfgRow);
            y += 36;
        }

        extractInfoLabel.setBounds(fullRow(32));
        y += 40;
    }

    return y + 8;
}

void CareyUI::setLegoControlsVisible(bool shouldBeVisible)
{
    captionLabel.setVisible(shouldBeVisible);
    captionPopoutButton.setVisible(shouldBeVisible);
    captionEditor.setVisible(shouldBeVisible);
    captionDiceButton.setVisible(shouldBeVisible);
    legoLyricsButton.setVisible(shouldBeVisible);
    trackLabel.setVisible(shouldBeVisible);
    trackComboBox.setVisible(shouldBeVisible);
    legoAdvancedToggle.setVisible(shouldBeVisible);
    legoGenerateButton.setVisible(shouldBeVisible);
    legoInfoLabel.setVisible(shouldBeVisible);

    const bool showAdvanced = shouldBeVisible && legoAdvancedOpen;
    legoUseLoraToggle.setVisible(showAdvanced);
    const bool showLoraSelector = showAdvanced && legoUseLoraToggle.getToggleState() && !legoLoraOptionValues.isEmpty();
    legoLoraLabel.setVisible(showLoraSelector);
    legoLoraComboBox.setVisible(showLoraSelector);
    legoLoraScaleLabel.setVisible(showLoraSelector);
    legoLoraScaleSlider.setVisible(showLoraSelector);
    stepsLabel.setVisible(showAdvanced);
    stepsSlider.setVisible(showAdvanced);
    legoCfgLabel.setVisible(showAdvanced);
    legoCfgSlider.setVisible(showAdvanced);
    loopAssistLabel.setVisible(showAdvanced);
    loopAssistToggle.setVisible(showAdvanced);
    trimToInputLabel.setVisible(showAdvanced);
    trimToInputToggle.setVisible(showAdvanced);
}

void CareyUI::setCompleteControlsVisible(bool shouldBeVisible)
{
    const bool isStandalone = juce::JUCEApplicationBase::isStandaloneApp();
    const bool showAdvanced = shouldBeVisible && completeAdvancedOpen;

    completeCaptionLabel.setVisible(shouldBeVisible);
    completeCaptionPopoutButton.setVisible(shouldBeVisible);
    completeCaptionEditor.setVisible(shouldBeVisible);
    completeCaptionDiceButton.setVisible(shouldBeVisible);
    completeLyricsButton.setVisible(shouldBeVisible);
    completeUseLoraToggle.setVisible(showAdvanced);
    const bool showLoraSelector = showAdvanced && completeUseLoraToggle.getToggleState() && !completeLoraOptionValues.isEmpty();
    completeLoraLabel.setVisible(showLoraSelector);
    completeLoraComboBox.setVisible(showLoraSelector);
    completeLoraScaleLabel.setVisible(showLoraSelector);
    completeLoraScaleSlider.setVisible(showLoraSelector);
    completeAdvancedToggle.setVisible(shouldBeVisible);
    completeGenerateButton.setVisible(shouldBeVisible);
    completeInfoLabel.setVisible(shouldBeVisible);

    completeModelLabel.setVisible(showAdvanced);
    completeTurboModelToggle.setVisible(showAdvanced);
    completeBaseModelToggle.setVisible(showAdvanced);
    completeSftModelToggle.setVisible(showAdvanced);
    completeBpmControl.setVisible(shouldBeVisible && isStandalone);
    completeStepsLabel.setVisible(showAdvanced);
    completeStepsSlider.setVisible(showAdvanced);
    completeCfgLabel.setVisible(showAdvanced);
    completeCfgSlider.setVisible(showAdvanced);
    completeDurationLabel.setVisible(showAdvanced);
    completeDurationSlider.setVisible(showAdvanced);
    completeUseSrcAsRefToggle.setVisible(showAdvanced && currentSubTab != SubTab::Generate);
}

void CareyUI::updateCompleteModelControls(bool notify)
{
    updateCompleteModelSelectorCopy();

    const bool turboSelected = getCompleteModel().containsIgnoreCase("turbo");
    const bool heldTurboValues = getCompleteSteps() <= kFixedCompleteTurboSteps
        && getCompleteCfg() <= kFixedCompleteTurboCfg;

    if (turboSelected)
    {
        completeStepsSlider.setRange(kFixedCompleteTurboSteps, 100, 1);
        completeStepsSlider.setValue(kFixedCompleteTurboSteps, juce::dontSendNotification);
        completeStepsSlider.setEnabled(false);
        completeStepsSlider.setTooltip("turbo is fixed at 8 steps for complete generation.");
        completeStepsLabel.setTooltip("turbo is fixed at 8 steps for complete generation.");

        completeCfgSlider.setRange(kFixedCompleteTurboCfg, 10.0, 0.1);
        completeCfgSlider.setValue(kFixedCompleteTurboCfg, juce::dontSendNotification);
        completeCfgSlider.setEnabled(false);
        completeCfgSlider.setTooltip("turbo is fixed at cfg 1.0 for complete generation.");
        completeCfgLabel.setTooltip("turbo is fixed at cfg 1.0 for complete generation.");
    }
    else
    {
        completeStepsSlider.setRange(32, 100, 1);
        if (heldTurboValues)
            completeStepsSlider.setValue(kDefaultCompleteBaseSteps, juce::dontSendNotification);
        completeStepsSlider.setEnabled(true);
        completeStepsSlider.setTooltip("diffusion steps. more = refined but slower. recommended: 50");
        completeStepsLabel.setTooltip({});

        completeCfgSlider.setRange(3.0, 10.0, 0.1);
        if (heldTurboValues)
            completeCfgSlider.setValue(kDefaultCompleteBaseCfg, juce::dontSendNotification);
        completeCfgSlider.setEnabled(true);
        completeCfgSlider.setTooltip("cfg scale - how strongly the model follows the caption. higher = more literal. 3=loose, 7=balanced, 10=strict");
        completeCfgLabel.setTooltip({});
    }

    if (notify)
    {
        if (onCompleteModelChanged)
            onCompleteModelChanged(getCompleteModel());
        if (onCompleteStepsChanged)
            onCompleteStepsChanged(getCompleteSteps());
        if (onCompleteCfgChanged)
            onCompleteCfgChanged(getCompleteCfg());
    }
}

void CareyUI::setAvailableLegoLoras(const juce::StringArray& loraNames)
{
    fillLoraChoices(loraNames, legoLoraOptionValues, legoLoraComboBox, legoUseLoraToggle, legoLoraScaleSlider,
                    "enable a backend LoRA adapter for lego generation");
}

void CareyUI::setAvailableCompleteLoras(const juce::StringArray& loraNames)
{
    fillLoraChoices(loraNames, completeLoraOptionValues, completeLoraComboBox, completeUseLoraToggle, completeLoraScaleSlider,
                    "enable a backend LoRA adapter and use its caption pool for the dice button");
}

void CareyUI::setAvailableCoverLoras(const juce::StringArray& loraNames)
{
    fillLoraChoices(loraNames, coverLoraOptionValues, coverLoraComboBox, coverUseLoraToggle, coverLoraScaleSlider,
                    "enable a backend LoRA adapter and use its caption pool for the dice button");
}

void CareyUI::setArrangeControlsVisible(bool shouldBeVisible)
{
    arrangeTracksLabel.setVisible(shouldBeVisible);
    for (auto* toggle : arrangeTrackToggles)
        toggle->setVisible(shouldBeVisible);
    arrangeCaptionLabel.setVisible(shouldBeVisible);
    arrangeCaptionPopoutButton.setVisible(shouldBeVisible);
    arrangeCaptionEditor.setVisible(shouldBeVisible);
    arrangeCaptionDiceButton.setVisible(shouldBeVisible);
    arrangeLyricsButton.setVisible(shouldBeVisible);
    arrangeAdvancedToggle.setVisible(shouldBeVisible);
    arrangeGenerateButton.setVisible(shouldBeVisible);
    arrangeInfoLabel.setVisible(shouldBeVisible);

    const bool showAdvanced = shouldBeVisible && arrangeAdvancedOpen;
    arrangeUseLoraToggle.setVisible(showAdvanced);
    const bool showLoraSelector = showAdvanced && arrangeUseLoraToggle.getToggleState() && !arrangeLoraOptionValues.isEmpty();
    arrangeLoraLabel.setVisible(showLoraSelector);
    arrangeLoraComboBox.setVisible(showLoraSelector);
    arrangeLoraScaleLabel.setVisible(showLoraSelector);
    arrangeLoraScaleSlider.setVisible(showLoraSelector);
    arrangeStrengthLabel.setVisible(showAdvanced);
    arrangeStrengthSlider.setVisible(showAdvanced);
    arrangeStepsLabel.setVisible(showAdvanced);
    arrangeStepsSlider.setVisible(showAdvanced);
    arrangeCfgLabel.setVisible(showAdvanced);
    arrangeCfgSlider.setVisible(showAdvanced);
    arrangeLoopAssistLabel.setVisible(showAdvanced);
    arrangeLoopAssistToggle.setVisible(showAdvanced);
    arrangeTrimToInputLabel.setVisible(showAdvanced);
    arrangeTrimToInputToggle.setVisible(showAdvanced);
}

juce::StringArray CareyUI::getArrangeTracks() const
{
    juce::StringArray tracks;
    for (int i = 0; i < arrangeTrackToggles.size(); ++i)
        if (arrangeTrackToggles[i]->getToggleState())
            tracks.add(trackNames()[i]);
    return tracks;
}

void CareyUI::setArrangeTracks(const juce::StringArray& tracks)
{
    for (int i = 0; i < arrangeTrackToggles.size(); ++i)
        arrangeTrackToggles[i]->setToggleState(tracks.contains(trackNames()[i]), juce::dontSendNotification);
}

void CareyUI::applyRandomArrangeCaption()
{
    const juce::String caption = pickRandomCaption(getCompletePromptBank(),
                                                   "A warm indie folk arrangement with fingerpicked acoustic guitar, soft upright bass and brushed drums.");
    arrangeCaptionEditor.setText(caption, juce::sendNotification);
}

void CareyUI::setAvailableArrangeLoras(const juce::StringArray& loraNames)
{
    fillLoraChoices(loraNames, arrangeLoraOptionValues, arrangeLoraComboBox, arrangeUseLoraToggle, arrangeLoraScaleSlider,
                    "enable a backend LoRA adapter and use its caption pool for the dice button");
}

// Offer `loraNames` in one mode's LoRA controls, keeping its choice when
// it is still offered.
void CareyUI::fillLoraChoices(const juce::StringArray& loraNames,
                              juce::StringArray& optionValues,
                              CustomComboBox& comboBox,
                              juce::ToggleButton& useToggle,
                              CustomSlider& scaleSlider,
                              const juce::String& enabledTooltip)
{
    const int previousIndex = comboBox.getSelectedId() - 1;
    const juce::String previousSelection = previousIndex >= 0 && previousIndex < optionValues.size()
        ? optionValues[previousIndex] : juce::String();
    const bool wasUsingLora = useToggle.getToggleState();

    optionValues.clear();
    comboBox.clear(juce::dontSendNotification);

    juce::StringArray names;
    for (const auto& rawName : loraNames)
    {
        const juce::String name = rawName.trim();
        if (name.isNotEmpty() && !names.contains(name))
            names.add(name);
    }
    names.sortNatural();

    for (int i = 0; i < names.size(); ++i)
    {
        optionValues.add(names[i]);
        comboBox.addItem(names[i], i + 1);
    }

    const bool hasLoras = !optionValues.isEmpty();
    useToggle.setEnabled(hasLoras);
    useToggle.setTooltip(hasLoras ? enabledTooltip : "no LoRA adapters for this model size on the current Carey backend");
    comboBox.setEnabled(hasLoras);
    scaleSlider.setEnabled(hasLoras);
    comboBox.setTextWhenNothingSelected(hasLoras ? "select lora..." : "no loras available");

    if (hasLoras)
    {
        const int restoredIndex = findTrackIndex(optionValues, previousSelection.trim());
        comboBox.setSelectedId(restoredIndex >= 0 ? restoredIndex + 1 : 1, juce::dontSendNotification);
    }
    else
    {
        comboBox.setSelectedId(0, juce::dontSendNotification);
    }
    useToggle.setToggleState(hasLoras && wasUsingLora, juce::dontSendNotification);

    updateContentLayout();
}

void CareyUI::setCoverControlsVisible(bool shouldBeVisible)
{
    coverCaptionLabel.setVisible(shouldBeVisible);
    coverCaptionPopoutButton.setVisible(shouldBeVisible);
    coverCaptionEditor.setVisible(shouldBeVisible);
    coverCaptionDiceButton.setVisible(shouldBeVisible);
    coverLyricsButton.setVisible(shouldBeVisible);
    coverAdvancedToggle.setVisible(shouldBeVisible);
    coverGenerateButton.setVisible(shouldBeVisible);
    coverInfoLabel.setVisible(shouldBeVisible);

    const bool showAdvanced = shouldBeVisible && coverAdvancedOpen;
    const bool showModelSelector = showAdvanced && coverModelSelectionEnabled;
    coverModelLabel.setVisible(showModelSelector);
    coverTurboModelToggle.setVisible(showModelSelector);
    coverBaseModelToggle.setVisible(showModelSelector);
    coverUseLoraToggle.setVisible(showAdvanced);
    const bool showLoraSelector = showAdvanced && coverUseLoraToggle.getToggleState() && !coverLoraOptionValues.isEmpty();
    coverLoraLabel.setVisible(showLoraSelector);
    coverLoraComboBox.setVisible(showLoraSelector);
    coverLoraScaleLabel.setVisible(showLoraSelector);
    coverLoraScaleSlider.setVisible(showLoraSelector);
    coverNoiseStrengthLabel.setVisible(showAdvanced);
    coverNoiseStrengthSlider.setVisible(showAdvanced);
    coverAudioStrengthLabel.setVisible(showAdvanced);
    coverAudioStrengthSlider.setVisible(showAdvanced);
    coverStepsLabel.setVisible(showAdvanced);
    coverStepsSlider.setVisible(showAdvanced);
    coverCfgLabel.setVisible(showAdvanced);
    coverCfgSlider.setVisible(showAdvanced);
    coverLoopAssistLabel.setVisible(showAdvanced);
    coverLoopAssistToggle.setVisible(showAdvanced);
    coverTrimToInputLabel.setVisible(showAdvanced);
    coverTrimToInputToggle.setVisible(showAdvanced);
    coverUseSrcAsRefToggle.setVisible(showAdvanced);
}

void CareyUI::updateCoverModelControls(bool notify)
{
    updateCoverModelSelectorCopy();

    const bool turboSelected = getCoverModel().containsIgnoreCase("turbo");
    const bool heldTurboValues = getCoverSteps() <= kFixedCoverSteps
        && getCoverCfg() <= kFixedCoverCfg;

    if (turboSelected)
    {
        coverStepsSlider.setRange(kFixedCoverSteps, 100, 1);
        coverStepsSlider.setValue(kFixedCoverSteps, juce::dontSendNotification);
        coverStepsSlider.setEnabled(false);
        coverStepsSlider.setTooltip("turbo is fixed at 8 steps for cover generation.");
        coverStepsLabel.setTooltip("turbo is fixed at 8 steps for cover generation.");

        coverCfgSlider.setRange(kFixedCoverCfg, 10.0, 0.1);
        coverCfgSlider.setValue(kFixedCoverCfg, juce::dontSendNotification);
        coverCfgSlider.setEnabled(false);
        coverCfgSlider.setTooltip("turbo is fixed at cfg 1.0 for cover generation.");
        coverCfgLabel.setTooltip("turbo is fixed at cfg 1.0 for cover generation.");
    }
    else
    {
        coverStepsSlider.setRange(8, 100, 1);
        if (heldTurboValues)
            coverStepsSlider.setValue(kDefaultCoverBaseSteps, juce::dontSendNotification);
        coverStepsSlider.setEnabled(true);
        coverStepsSlider.setTooltip("diffusion steps. more = refined but slower. cover mode supports quick tests down to 8.");
        coverStepsLabel.setTooltip({});

        coverCfgSlider.setRange(3.0, 10.0, 0.1);
        if (heldTurboValues)
            coverCfgSlider.setValue(kDefaultCoverBaseCfg, juce::dontSendNotification);
        coverCfgSlider.setEnabled(true);
        coverCfgSlider.setTooltip("cfg scale - how strongly the model follows the caption. higher = more literal. 3=loose, 7=balanced, 10=strict");
        coverCfgLabel.setTooltip({});
    }

    if (notify)
    {
        if (onCoverModelChanged)
            onCoverModelChanged(getCoverModel());
        if (onCoverStepsChanged)
            onCoverStepsChanged(getCoverSteps());
        if (onCoverCfgChanged)
            onCoverCfgChanged(getCoverCfg());
    }
}

void CareyUI::setExtractControlsVisible(bool shouldBeVisible)
{
    const bool isStandalone = juce::JUCEApplicationBase::isStandaloneApp();

    extractTrackLabel.setVisible(shouldBeVisible);
    extractTrackComboBox.setVisible(shouldBeVisible);
    extractBpmLabel.setVisible(shouldBeVisible && isStandalone);
    extractBpmSlider.setVisible(shouldBeVisible && isStandalone);
    extractAdvancedToggle.setVisible(shouldBeVisible);
    extractGenerateButton.setVisible(shouldBeVisible);
    extractInfoLabel.setVisible(shouldBeVisible);

    const bool showAdvanced = shouldBeVisible && extractAdvancedOpen;
    extractStepsLabel.setVisible(showAdvanced);
    extractStepsSlider.setVisible(showAdvanced);
    extractCfgLabel.setVisible(showAdvanced);
    extractCfgSlider.setVisible(showAdvanced);
}

void CareyUI::onKeyScaleSelectionChanged()
{
    const bool keySelected = (keyRootComboBox.getSelectedId() > 1);
    keyModeComboBox.setVisible(keySelected);
    resized();

    if (onKeyScaleChanged)
        onKeyScaleChanged(getKeyScale());
}

void CareyUI::initializeTrackOptions()
{
    addTrackOption(trackOptionValues, trackComboBox, "vocals", "vocals");
    addTrackOption(trackOptionValues, trackComboBox, "backing vocals", "backing_vocals");
    addTrackOption(trackOptionValues, trackComboBox, "drums", "drums");
    addTrackOption(trackOptionValues, trackComboBox, "bass", "bass");
    addTrackOption(trackOptionValues, trackComboBox, "guitar", "guitar");
    addTrackOption(trackOptionValues, trackComboBox, "strings", "strings");
    addTrackOption(trackOptionValues, trackComboBox, "synth", "synth");
    addTrackOption(trackOptionValues, trackComboBox, "keyboard", "keyboard");
    addTrackOption(trackOptionValues, trackComboBox, "percussion", "percussion");
    addTrackOption(trackOptionValues, trackComboBox, "brass", "brass");
    addTrackOption(trackOptionValues, trackComboBox, "woodwinds", "woodwinds");
    addTrackOption(trackOptionValues, trackComboBox, "fx", "fx");
}

void CareyUI::initializeExtractTrackOptions()
{
    const juce::String warningSuffix = juce::String::fromUTF8(" \xe2\x9a\xa0");

    addTrackOption(extractTrackOptionValues, extractTrackComboBox, "drums", "drums");
    addTrackOption(extractTrackOptionValues, extractTrackComboBox, "vocals", "vocals");
    addTrackOption(extractTrackOptionValues, extractTrackComboBox, "backing vocals" + warningSuffix, "backing_vocals");
    addTrackOption(extractTrackOptionValues, extractTrackComboBox, "bass" + warningSuffix, "bass");
    addTrackOption(extractTrackOptionValues, extractTrackComboBox, "guitar" + warningSuffix, "guitar");
    addTrackOption(extractTrackOptionValues, extractTrackComboBox, "synth" + warningSuffix, "synth");
    addTrackOption(extractTrackOptionValues, extractTrackComboBox, "keyboard" + warningSuffix, "keyboard");
    addTrackOption(extractTrackOptionValues, extractTrackComboBox, "strings" + warningSuffix, "strings");
    addTrackOption(extractTrackOptionValues, extractTrackComboBox, "percussion" + warningSuffix, "percussion");
    addTrackOption(extractTrackOptionValues, extractTrackComboBox, "brass" + warningSuffix, "brass");
    addTrackOption(extractTrackOptionValues, extractTrackComboBox, "woodwinds" + warningSuffix, "woodwinds");
}

void CareyUI::addTrackOption(juce::StringArray& optionValues,
                             CustomComboBox& comboBox,
                             const juce::String& label,
                             const juce::String& value)
{
    optionValues.add(value);
    comboBox.addItem(label, optionValues.size());
}

int CareyUI::findTrackIndex(const juce::StringArray& optionValues, const juce::String& normalizedTrackName) const
{
    for (int i = 0; i < optionValues.size(); ++i)
    {
        if (optionValues[i].equalsIgnoreCase(normalizedTrackName))
            return i;
    }
    return -1;
}

namespace
{
void drawDiceIcon(juce::Graphics& g, juce::Rectangle<float> bounds, bool isHovered, bool isPressed)
{
    juce::Colour bgColour = Theme::Colors::Terry.withAlpha(0.9f);
    if (isPressed)
        bgColour = Theme::Colors::Terry.brighter(0.2f);
    else if (isHovered)
        bgColour = Theme::Colors::Terry.brighter(0.3f);

    g.setColour(bgColour);
    g.fillRoundedRectangle(bounds, 2.0f);

    const float pipRadius = bounds.getWidth() * 0.12f;
    const float cx = bounds.getCentreX();
    const float cy = bounds.getCentreY();
    const float offset = bounds.getWidth() * 0.25f;

    g.setColour(juce::Colours::white);
    auto drawPip = [&](float x, float y)
    {
        g.fillEllipse(x - pipRadius, y - pipRadius, pipRadius * 2.0f, pipRadius * 2.0f);
    };

    drawPip(cx, cy);
    drawPip(cx - offset, cy - offset);
    drawPip(cx + offset, cy - offset);
    drawPip(cx - offset, cy + offset);
    drawPip(cx + offset, cy + offset);
}

void drawPopoutIcon(juce::Graphics& g, juce::Rectangle<float> bounds, bool isHovered, bool isPressed)
{
    juce::Colour bgColour = Theme::Colors::Terry.withAlpha(0.9f);
    if (isPressed)
        bgColour = Theme::Colors::Terry.brighter(0.2f);
    else if (isHovered)
        bgColour = Theme::Colors::Terry.brighter(0.3f);

    g.setColour(bgColour);
    g.fillRoundedRectangle(bounds, 2.0f);

    g.setColour(juce::Colours::white);
    const auto inner = bounds.reduced(5.0f);
    const auto box = inner.withTrimmedTop(inner.getHeight() * 0.28f)
                          .withTrimmedRight(inner.getWidth() * 0.28f);
    g.drawRect(box, 1.4f);

    juce::Path arrow;
    const auto start = inner.getBottomLeft() + juce::Point<float>(inner.getWidth() * 0.38f, -inner.getHeight() * 0.38f);
    const auto end = inner.getTopRight();
    arrow.startNewSubPath(start);
    arrow.lineTo(end);
    arrow.lineTo(end.translated(-inner.getWidth() * 0.34f, 0.0f));
    arrow.startNewSubPath(end);
    arrow.lineTo(end.translated(0.0f, inner.getHeight() * 0.34f));
    g.strokePath(arrow, juce::PathStrokeType(1.5f, juce::PathStrokeType::curved, juce::PathStrokeType::rounded));
}
}

void CareyUI::openCaptionPopout(CaptionPopoutTarget target,
                                CustomTextEditor& sourceEditor,
                                const juce::String& placeholderText,
                                std::function<void()> diceCallback)
{
    juce::Component::SafePointer<CareyUI> safeThis(this);

    auto* dialogContent = new CareyCaptionPopoutContent(
        sourceEditor.getText(),
        placeholderText,
        [safeThis, target](const juce::String& text)
        {
            if (safeThis == nullptr)
                return;

            auto updateEditor = [&text](CustomTextEditor& editor)
            {
                if (editor.getText() != text)
                    editor.setText(text, juce::sendNotification);
            };

            if (target == CaptionPopoutTarget::Lego)
                updateEditor(safeThis->captionEditor);
            else if (target == CaptionPopoutTarget::Complete)
                updateEditor(safeThis->completeCaptionEditor);
            else if (target == CaptionPopoutTarget::Cover)
                updateEditor(safeThis->coverCaptionEditor);
            else if (target == CaptionPopoutTarget::Arrange)
                updateEditor(safeThis->arrangeCaptionEditor);
        },
        [safeThis, diceCallback = std::move(diceCallback)]()
        {
            if (safeThis != nullptr && diceCallback)
                diceCallback();
        },
        [](juce::Graphics& g, juce::Rectangle<int> bounds, bool isHovered, bool isPressed)
        {
            drawDiceIcon(g, bounds.toFloat().reduced(2.0f), isHovered, isPressed);
        });

    activeCaptionPopoutEditor = &dialogContent->getEditor();
    activeCaptionPopoutTarget = target;

    juce::DialogWindow::LaunchOptions options;
    options.content.setOwned(dialogContent);
    options.content->setSize(520, 230);
    options.dialogTitle = "carey caption";
    options.dialogBackgroundColour = juce::Colour(0x1e, 0x1e, 0x1e);
    options.escapeKeyTriggersCloseButton = true;
    options.useNativeTitleBar = true;
    options.resizable = true;
    options.useBottomRightCornerResizer = true;
    options.componentToCentreAround = this;

    if (auto* window = options.launchAsync())
    {
        auxiliaryWindows.emplace_back(window);
        window->setResizeLimits(360, 180, 900, 520);
    }
}

void CareyUI::syncActiveCaptionPopout(CaptionPopoutTarget target, const juce::String& text)
{
    if (activeCaptionPopoutTarget != target || activeCaptionPopoutEditor == nullptr)
        return;

    if (activeCaptionPopoutEditor->getText() != text)
        activeCaptionPopoutEditor->setText(text, juce::dontSendNotification);
}

juce::String CareyUI::pickRandomCaption(const juce::StringArray& prompts, const juce::String& fallback)
{
    if (prompts.isEmpty())
        return fallback;
    return prompts[random.nextInt(prompts.size())];
}

juce::StringArray CareyUI::getLegoPromptBankForTrack(const juce::String& trackName) const
{
    const juce::String track = trackName.trim().toLowerCase();

    if (track == "vocals")
    {
        return {
            "soulful rnb vocal",
            "airy indie vocal hook",
            "dream pop vocal oohs",
            "gospel vocal adlibs"
        };
    }

    if (track == "backing_vocals")
    {
        return {
            "gospel backing harmonies",
            "dream pop vocal pads",
            "doo wop backing vocals",
            "rnb harmony stack"
        };
    }

    if (track == "drums")
    {
        return {
            "lo-fi hiphop drums",
            "funk breakbeat drums",
            "indie rock drum groove",
            "disco four-on-floor drums"
        };
    }

    if (track == "bass")
        return { "synthwave bass line", "funk slap bass", "dub reggae bass", "motown bass groove" };
    if (track == "guitar")
        return { "funk rhythm guitar", "surf rock guitar riff", "shoegaze guitar wash", "folk acoustic guitar" };
    if (track == "strings")
        return { "cinematic string swell", "disco string stabs", "baroque violin line", "romantic cello melody" };
    if (track == "synth")
        return { "retro synthwave lead", "ambient synth pad", "acid synth line", "electro arpeggio synth" };
    if (track == "keyboard")
        return { "smooth rhodes chords", "funk organ comping", "warm wurlitzer riff", "jazzy keyboard chords" };
    if (track == "percussion")
        return { "afrobeat shaker groove", "latin conga loop", "disco tambourine hits", "bossa percussion accents" };
    if (track == "brass")
        return { "jazzy trumpet solo", "funky horn stabs", "soul brass section", "muted trumpet melody" };
    if (track == "woodwinds")
        return { "bossa flute melody", "swing clarinet line", "jazzy saxophone solo", "folk woodwind harmony" };
    if (track == "fx")
        return { "cinematic riser and impact fx", "tape stop and vinyl crackle fx", "ambient texture swells", "glitchy stutter fx" };

    return {
        "supporting stem with clear articulation, musical phrasing, controlled dynamics, and cohesive mix balance"
    };
}

juce::StringArray CareyUI::getCompletePromptBank() const
{
    return {
        "A dark, aggressive phonk and trap track built on chopped soul samples and a crushing 808 bassline, with pitched-down vocal chops, menacing minor-key synth stabs, and relentless trap hi-hat patterns. The energy escalates through a heavy, cinematic drop with layered distorted synths and punishing sub bass. The arrangement is dense and relentless, driving forward with a locked groove and an atmosphere that is suffocating, menacing, and intensely physical.",
        "A warm indie folk arrangement with fingerpicked acoustic guitar, soft upright bass, brushed drums, and intimate vocal textures. Gentle strings bloom in the background while piano doubles key melodic moments. The track grows naturally from sparse verses into a wide, emotional chorus with layered harmonies, preserving an organic feel and hand-played dynamics throughout.",
        "A modern alt-pop production with tight drums, pulsing synth bass, and glossy vocal layers that alternate between breathy restraint and powerful hook delivery. The arrangement balances clean verse sections with a high-impact chorus, adding subtle ear-candy, reverse textures, and rhythmic vocal chops while maintaining a polished, radio-ready mix.",
        "A cinematic post-rock soundscape driven by evolving clean electric guitars, wide reverbs, and emotional piano motifs over a steady rhythm section. The dynamics rise in waves, moving from introspective ambient passages into broad, cathartic crescendos with sustained harmonic tension, thick low-end support, and expansive stereo depth.",
        "A soulful neo-RnB groove with warm Rhodes chords, tight pocket drums, melodic electric bass, and expressive lead vocals supported by lush harmonies. The production favors smooth transitions, tasteful guitar fills, and rich midrange detail, creating a late-night atmosphere that feels intimate, confident, and deeply musical.",
        "A high-energy electro-pop and dance track with punchy four-on-the-floor drums, sidechained synth stacks, and euphoric topline hooks. Bright arpeggios and riser effects build momentum into explosive drops, while layered vocals and rhythmic ad-libs keep the arrangement energetic, modern, and festival-ready.",
        "A moody lo-fi hip-hop and jazz fusion piece with dusty drums, mellow piano voicings, tape-style saturation, and subtle ambient textures. The groove stays relaxed but focused, with soft melodic motifs and understated harmonic movement that feel reflective, nocturnal, and emotionally grounded.",
        "A contemporary rock production with driving drums, gritty rhythm guitars, melodic lead lines, and anthemic vocal phrasing. The arrangement combines tight verse groove, soaring choruses, and a dynamic bridge with cinematic lift, delivering raw energy while keeping instrument separation and mix clarity strong."
    };
}

void CareyUI::applyRandomLegoCaption()
{
    const juce::String caption = pickRandomCaption(getLegoPromptBankForTrack(getTrackName()),
                                                   "supporting stem with musical clarity");
    captionEditor.setText(caption, juce::sendNotification);
}

void CareyUI::applyRandomCompleteCaption()
{
    const juce::String caption = pickRandomCaption(getCompletePromptBank(),
                                                   "A dark, aggressive phonk and trap track built on chopped soul samples and crushing low-end, with menacing synth movement and relentless rhythmic drive.");
    completeCaptionEditor.setText(caption, juce::sendNotification);
}

juce::StringArray CareyUI::getCoverPromptBank() const
{
    return {
        "orchestral symphonic arrangement with lush strings and cinematic dynamics",
        "lo-fi bedroom pop reimagining with tape warmth and dreamy vocal processing",
        "stripped-down acoustic folk cover with fingerpicked guitar and intimate vocals",
        "heavy metal reinterpretation with distorted guitars and aggressive energy",
        "jazzy lounge arrangement with smooth piano, walking bass, and mellow horns",
        "electronic synthwave rework with retro synths, gated reverb, and pulsing arpeggios",
        "reggae dub version with offbeat guitar, deep bass, and echo-heavy mixing",
        "bossa nova arrangement with nylon guitar, soft percussion, and gentle phrasing"
    };
}

void CareyUI::applyRandomCoverCaption()
{
    const juce::String caption = pickRandomCaption(getCoverPromptBank(),
                                                   "orchestral symphonic arrangement with lush strings and cinematic dynamics");
    coverCaptionEditor.setText(caption, juce::sendNotification);
}

void CareyUI::setLyricsTextInternal(const juce::String& text, bool notify)
{
    lyricsText = text;
    updateLyricsButtonLabels();
    if (notify && onLyricsChanged)
        onLyricsChanged(lyricsText);
}

void CareyUI::updateLyricsButtonLabels()
{
    const bool hasLyrics = !lyricsText.trim().isEmpty();
    legoLyricsButton.setButtonText(hasLyrics ? "lyrics*" : "lyrics");
    completeLyricsButton.setButtonText(hasLyrics ? "lyrics*" : "lyrics");
    coverLyricsButton.setButtonText(hasLyrics ? "lyrics*" : "lyrics");
}

void CareyUI::openLyricsEditor()
{
    juce::Component::SafePointer<CareyUI> safeThis(this);
    auto* dialogContent = new CareyLyricsDialogContent(
        lyricsText,
        lyricsLanguage,
        [safeThis](const juce::String& text, const juce::String& language)
        {
            if (safeThis == nullptr)
                return;

            safeThis->setLyricsTextInternal(text, true);
            safeThis->lyricsLanguage = language;
            if (safeThis->onLyricsLanguageChanged)
                safeThis->onLyricsLanguageChanged(safeThis->lyricsLanguage);
        });

    juce::DialogWindow::LaunchOptions options;
    options.content.setOwned(dialogContent);
    options.content->setSize(560, 360);
    options.dialogTitle = "carey lyrics";
    options.dialogBackgroundColour = juce::Colour(0x1e, 0x1e, 0x1e);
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

void CareyUI::closeAuxiliaryWindows()
{
    activeCaptionPopoutEditor = nullptr;

    auto windows = std::move(auxiliaryWindows);
    auxiliaryWindows.clear();

    for (auto& window : windows)
        if (auto* dialog = window.getComponent())
            dialog->exitModalState(0);
}
