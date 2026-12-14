// SPDX-FileCopyrightText: 2025-2026 Kevin Griffing
// SPDX-License-Identifier: AGPL-3.0-only

#include "DariusMrt3UI.h"
#include "../../Utils/ScrollingPanel.h"
#include "../../Utils/Theme.h"

#include <algorithm>

namespace
{
    constexpr int kOuterMargin = 12;
    constexpr int kRowHeight = 24;

    // Labels shown, and the role names the darius server takes.
    const juce::StringArray roleLabels { "bass", "drums", "other", "bass + drums",
                                         "bass + other", "drums + other", "all parts" };
    const juce::StringArray roleIds { "bass", "drums", "other", "bass+drums",
                                      "bass+other", "drums+other", "bass+drums+other" };
    constexpr int primeChoices[] { 0, 1, 2, 4 };

    // Each role's bit: bass 1, drums 2, other 4, in roleIds order.
    constexpr int roleBits[] { 1, 2, 4, 3, 5, 6, 7 };

    // What the dice offers, the same list as MRTIPlug2Demo's. Instruments are
    // only offered for a part MRT3 is playing, so drums rolls drum styles.
    struct Suggestion { int category; int roles; const char* text; };
    constexpr Suggestion suggestions[] {
        {0, 1, "Bass guitar"}, {0, 1, "Upright bass"}, {0, 1, "Synth bass"},
        {0, 1, "Round electric bass with syncopated plucks"}, {0, 1, "Deep dub sub-bass"},
        {0, 1, "Warm upright jazz bass"}, {0, 1, "Rubbery analog synth bass"},
        {0, 2, "Congas"}, {0, 2, "Tambourine"}, {0, 2, "Brush kit"},
        {0, 2, "Roomy acoustic kit with ghost snares"}, {0, 2, "Brushed snare and soft ride cymbal"},
        {0, 2, "Punchy drum machine with tight hats"}, {0, 2, "Hand percussion and shakers"},
        {0, 4, "Saxophone"}, {0, 4, "Breathy tenor saxophone"}, {0, 4, "Alto saxophone solo"},
        {0, 4, "Trumpet"}, {0, 4, "Muted trumpet solo"}, {0, 4, "Trombone"},
        {0, 4, "Flute"}, {0, 4, "Clarinet"}, {0, 4, "Oboe"},
        {0, 4, "Violin"}, {0, 4, "Pizzicato cello"}, {0, 4, "Harp"},
        {0, 4, "Felt piano"}, {0, 4, "Hammond organ"}, {0, 4, "Vibraphone"},
        {0, 4, "Fingerpicked nylon-string guitar"}, {0, 4, "Slide guitar"}, {0, 4, "Analog synth lead"},
        {0, 4, "Warm Rhodes chords"}, {0, 4, "Airy flute counter-melody"},
        {0, 4, "Soft analog pads"}, {0, 4, "Muted brass stabs"},
        {1, 7, "Dreamy and spacious with a soft touch"}, {1, 7, "Dark, driving, and syncopated"},
        {1, 7, "Laid-back, dusty, and intimate"}, {1, 7, "Bright, playful, and bouncy"},
        {1, 7, "Loose and warm with a live-room feel"}, {1, 7, "Tense and sparse with lots of space"},
        {2, 7, "Liquid drum and bass"}, {2, 7, "Broken-beat neo-soul"}, {2, 7, "UK garage two-step"},
        {2, 7, "Dub reggae"}, {2, 7, "Disco funk"}, {2, 7, "Ambient jazz"}, {2, 7, "Downtempo trip-hop"}
    };

    // MRT3's recommended values. The guidance ranges and steps are the ones it was trained on.
    constexpr double defaultStyleGuidance = 1.4, defaultAudioGuidance = 0.6, defaultRoleGuidance = 3.6;
    constexpr double defaultTemperature = 1.0, defaultTopK = 30.0;
}

juce::Label& DariusMrt3UI::styleLabel(juce::Label& label, const juce::String& text)
{
    label.setText(text, juce::dontSendNotification);
    label.setFont(juce::FontOptions(12.0f));
    label.setColour(juce::Label::textColourId, Theme::Colors::TextSecondary);
    label.setJustificationType(juce::Justification::centredLeft);
    return label;
}

DariusMrt3UI::DariusMrt3UI()
{
    viewport.setViewedComponent(&content, false);
    viewport.setScrollBarsShown(true, false);
    scrollLookAndFeel.setScrollbarAccentColour(Theme::Colors::Darius);
    viewport.getVerticalScrollBar().setLookAndFeel(&scrollLookAndFeel);
    addAndMakeVisible(viewport);

    titleLabel.setText("darius (MRT3)", juce::dontSendNotification);
    titleLabel.setFont(juce::FontOptions(16.0f, juce::Font::bold));
    titleLabel.setColour(juce::Label::textColourId, Theme::Colors::TextPrimary);
    titleLabel.setJustificationType(juce::Justification::centred);
    addAndMakeVisible(titleLabel);

    styleLabel(statusLabel, {});
    statusLabel.setJustificationType(juce::Justification::centred);
    addAndMakeVisible(statusLabel);

    content.addAndMakeVisible(styleLabel(sourceLabel, "accompany"));
    for (auto* button : { &recordingButton, &outputButton })
    {
        button->setRadioGroupId(0x4d5233);
        button->setColour(juce::ToggleButton::textColourId, juce::Colour(0xffcccccc));
        button->setColour(juce::ToggleButton::tickColourId, Theme::Colors::Darius);
        content.addAndMakeVisible(*button);
    }
    recordingButton.setButtonText("recording");
    outputButton.setButtonText("output");
    recordingButton.onClick = [this]
    {
        if (!recordingButton.getToggleState() || audioSourceRecording) return;
        audioSourceRecording = true;
        if (onAudioSourceChanged) onAudioSourceChanged(true);
    };
    outputButton.onClick = [this]
    {
        if (!outputButton.getToggleState() || !audioSourceRecording) return;
        audioSourceRecording = false;
        if (onAudioSourceChanged) onAudioSourceChanged(false);
    };

    content.addAndMakeVisible(styleLabel(roleLabel, "parts"));
    for (int i = 0; i < roleLabels.size(); ++i)
        roleBox.addItem(roleLabels[i], i + 1);
    roleBox.setSelectedId(roleLabels.size(), juce::dontSendNotification);
    roleBox.setTooltip("which parts MRT3 plays along with you");
    roleBox.onChange = [this] { stateChanged(); };
    content.addAndMakeVisible(roleBox);

    content.addAndMakeVisible(styleLabel(primingLabel, "priming"));
    primingBox.addItem("off", 1);
    primingBox.addItem("1 bar", 2);
    primingBox.addItem("2 bars", 3);
    primingBox.addItem("4 bars", 4);
    primingBox.setSelectedId(3, juce::dontSendNotification);
    primingBox.onChange = [this] { stateChanged(); };
    content.addAndMakeVisible(primingBox);
    content.addAndMakeVisible(styleLabel(tempoLabel, {}));
    tempoLabel.setJustificationType(juce::Justification::centredRight);

    content.addAndMakeVisible(styleLabel(stylesLabel, "styles"));
    addStyleButton.setButtonText("+");
    addStyleButton.setButtonStyle(CustomButton::ButtonStyle::Darius);
    addStyleButton.setTooltip("add a style. weights are relative, and empty styles are skipped");
    addStyleButton.onClick = [this]
    {
        addStyleRow({}, 1.0);
        resized();
        stateChanged();
    };
    content.addAndMakeVisible(addStyleButton);
    addStyleRow({}, 1.0);

    advancedButton.setButtonText("advanced");
    advancedButton.setButtonStyle(CustomButton::ButtonStyle::Darius);
    advancedButton.setTooltip("seed, sampling and guidance");
    advancedButton.onClick = [this] { setAdvancedOpen(!advancedOpen); stateChanged(); };
    content.addAndMakeVisible(advancedButton);

    defaultsButton.setButtonText("defaults");
    defaultsButton.setButtonStyle(CustomButton::ButtonStyle::Darius);
    defaultsButton.setTooltip("return sampling and guidance to MRT3's recommended values");
    defaultsButton.onClick = [this] { resetSound(); };
    content.addChildComponent(defaultsButton);

    // The same pattern as the other tabs: the field shows the last seed, greyed
    // out, until "use seed" is ticked.
    content.addChildComponent(styleLabel(seedLabel, "seed"));
    useSeedToggle.setButtonText("use seed");
    useSeedToggle.setTooltip("when enabled, submit the seed value below instead of a random seed");
    useSeedToggle.setColour(juce::ToggleButton::textColourId, juce::Colour(0xffcccccc));
    useSeedToggle.setColour(juce::ToggleButton::tickColourId, Theme::Colors::Darius);
    useSeedToggle.onClick = [this]
    {
        updateSeedEditor();
        stateChanged();
    };
    content.addChildComponent(useSeedToggle);
    seedEditor.setMultiLine(false);
    seedEditor.setInputRestrictions(10, "0123456789");
    seedEditor.setTextToShowWhenEmpty("random", juce::Colour(0xff666666));
    seedEditor.setTooltip("fills in with the seed darius just used - tick \"use seed\" to run that one again "
                          "with the same source and settings");
    seedEditor.onTextChange = [this] { stateChanged(); };
    content.addChildComponent(seedEditor);
    updateSeedEditor();

    setupSoundSlider(styleGuidanceSlider, styleGuidanceLabel, "style guidance", -1.0, 4.0, 0.2, defaultStyleGuidance,
                     "how firmly MRT3 follows the styles");
    setupSoundSlider(audioGuidanceSlider, audioGuidanceLabel, "audio guidance", 0.0, 2.0, 0.1, defaultAudioGuidance,
                     "how closely MRT3 follows the source audio");
    setupSoundSlider(roleGuidanceSlider, roleGuidanceLabel, "role guidance", -1.0, 4.0, 0.2, defaultRoleGuidance,
                     "how strictly MRT3 keeps to the parts you chose");
    setupSoundSlider(temperatureSlider, temperatureLabel, "temperature", 0.0, 2.0, 0.05, defaultTemperature,
                     "lower is steadier and more repetitive. higher is looser and stranger");
    setupSoundSlider(topKSlider, topKLabel, "top-k", 1.0, 1024.0, 1.0, defaultTopK,
                     "how many candidates MRT3 chooses from at each step");
    topKSlider.setSkewFactorFromMidPoint(100.0);

    generateButton.setButtonText("generate");
    generateButton.setButtonStyle(CustomButton::ButtonStyle::Darius);
    generateButton.onClick = [this] { if (onGenerate) onGenerate(); };
    addAndMakeVisible(generateButton);

    content.addAndMakeVisible(styleLabel(hintLabel,
        "the output lines up with the start of the source. drop it at the same position."));
    hintLabel.setJustificationType(juce::Justification::centred);
    hintLabel.setMinimumHorizontalScale(0.8f);

    updateSourceButtons();
    setHostTempo(0.0, 0);
    updateEnablement();
}

DariusMrt3UI::~DariusMrt3UI()
{
    viewport.getVerticalScrollBar().setLookAndFeel(nullptr);
}

void DariusMrt3UI::paint(juce::Graphics&) {}

void DariusMrt3UI::resized()
{
    auto area = getLocalBounds();
    titleBounds = area.removeFromTop(28).reduced(kOuterMargin, 0);
    titleLabel.setBounds(titleBounds);
    // The status line only takes room when it has something to say.
    if (statusLabel.isVisible())
    {
        statusLabel.setBounds(area.removeFromTop(18).reduced(kOuterMargin, 0));
        area.removeFromTop(6);
    }

    auto footer = area.removeFromBottom(ScrollingPanel::kFooterHeight);
    generateButton.setBounds(footer.withSizeKeepingCentre(juce::jmin(220, footer.getWidth() - 2 * kOuterMargin),
                                                          ScrollingPanel::kFooterButtonHeight));

    viewport.setBounds(area);
    ScrollingPanel::fitContent(viewport, content, [this](int width) { return layoutContent(width); });
}

int DariusMrt3UI::layoutContent(int width)
{
    auto area = juce::Rectangle<int>(0, 0, width, 10000).reduced(kOuterMargin, 0);
    const int top = area.getY();
    area.removeFromTop(2);

    auto row = area.removeFromTop(kRowHeight);
    sourceLabel.setBounds(row.removeFromLeft(70));
    recordingButton.setBounds(row.removeFromLeft(100));
    outputButton.setBounds(row.removeFromLeft(90));
    area.removeFromTop(6);

    row = area.removeFromTop(kRowHeight);
    roleLabel.setBounds(row.removeFromLeft(70));
    roleBox.setBounds(row.removeFromLeft(140));
    area.removeFromTop(6);

    row = area.removeFromTop(kRowHeight);
    primingLabel.setBounds(row.removeFromLeft(70));
    primingBox.setBounds(row.removeFromLeft(140));
    tempoLabel.setBounds(row);
    area.removeFromTop(10);

    row = area.removeFromTop(kRowHeight);
    stylesLabel.setBounds(row.removeFromLeft(70));
    addStyleButton.setBounds(row.removeFromRight(22));
    area.removeFromTop(4);

    for (auto& style : styleRows)
    {
        row = area.removeFromTop(kRowHeight);
        style.remove->setBounds(row.removeFromRight(22));
        row.removeFromRight(4);
        style.dice->setBounds(row.removeFromRight(20).withSizeKeepingCentre(18, 18));
        row.removeFromRight(4);
        style.text->setBounds(row.removeFromLeft(juce::roundToInt(row.getWidth() * 0.6f)));
        style.weight->setBounds(row.reduced(4, 6));
        area.removeFromTop(6);
    }

    area.removeFromTop(4);
    row = area.removeFromTop(kRowHeight);
    advancedButton.setBounds(row.removeFromLeft(110));
    if (advancedOpen)
    {
        defaultsButton.setBounds(row.removeFromRight(80));
        area.removeFromTop(8);

        row = area.removeFromTop(kRowHeight);
        seedLabel.setBounds(row.removeFromLeft(100));
        useSeedToggle.setBounds(row.removeFromLeft(92));
        row.removeFromLeft(6);
        seedEditor.setBounds(row.removeFromLeft(juce::jmin(160, row.getWidth())));
        area.removeFromTop(6);

        for (auto [slider, label] : { std::pair { &styleGuidanceSlider, &styleGuidanceLabel },
                                      { &audioGuidanceSlider, &audioGuidanceLabel },
                                      { &roleGuidanceSlider, &roleGuidanceLabel },
                                      { &temperatureSlider, &temperatureLabel },
                                      { &topKSlider, &topKLabel } })
        {
            row = area.removeFromTop(kRowHeight);
            label->setBounds(row.removeFromLeft(100));
            slider->setBounds(row.reduced(0, 3));
            area.removeFromTop(4);
        }
    }

    area.removeFromTop(6);
    hintLabel.setBounds(area.removeFromTop(18));
    area.removeFromTop(4);
    return area.getY() - top;
}

void DariusMrt3UI::addStyleRow(const juce::String& text, double weight)
{
    if (static_cast<int>(styleRows.size()) >= maxStyles)
        return;

    StyleRow row;
    row.text = std::make_unique<CustomTextEditor>();
    row.text->setMultiLine(false);
    row.text->setReturnKeyStartsNewLine(false);
    row.text->setTextToShowWhenEmpty("style, instrument, mood or genre", juce::Colour(0xff666666));
    row.text->setText(text, juce::dontSendNotification);
    row.text->onTextChange = [this] { stateChanged(); };

    row.weight = std::make_unique<CustomSlider>();
    row.weight->setRange(0.0, 1.0, 0.01);
    row.weight->setValue(juce::jlimit(0.0, 1.0, weight), juce::dontSendNotification);
    row.weight->setThemeColors(Theme::Colors::ButtonInactive, Theme::Colors::Darius,
                               Theme::Colors::TextPrimary, Theme::Colors::TextSecondary);
    row.weight->setTooltip("relative weight. zero mutes this style");
    row.weight->onValueChange = [this] { stateChanged(); };

    auto* editor = row.text.get();
    row.dice = std::make_unique<CustomButton>();
    row.dice->setButtonStyle(CustomButton::ButtonStyle::Darius);
    row.dice->setTooltip("roll a style");
    auto* dice = row.dice.get();
    row.dice->onClick = [this, editor] { rollStyle(editor); };
    row.dice->onPaint = [dice](juce::Graphics& g, juce::Rectangle<int> bounds)
    {
        drawDice(g, bounds.toFloat().reduced(1), dice->isMouseOver(), dice->isDown());
    };

    row.remove = std::make_unique<CustomButton>();
    row.remove->setButtonText("-");
    row.remove->setButtonStyle(CustomButton::ButtonStyle::Darius);
    row.remove->setTooltip("remove this style");
    auto* remove = row.remove.get();
    row.remove->onClick = [this, remove]
    {
        for (size_t i = 0; i < styleRows.size(); ++i)
            if (styleRows[i].remove.get() == remove)
            {
                // Removing the clicked button's row from inside its own click is
                // unsafe, so let the click finish first.
                const juce::Component::SafePointer<DariusMrt3UI> safe(this);
                const int index = static_cast<int>(i);
                juce::MessageManager::callAsync([safe, index]
                {
                    if (safe != nullptr) safe->removeStyleRow(index);
                });
                return;
            }
    };

    for (auto* component : { static_cast<juce::Component*>(row.text.get()), static_cast<juce::Component*>(row.weight.get()),
                             static_cast<juce::Component*>(row.dice.get()), static_cast<juce::Component*>(row.remove.get()) })
        content.addAndMakeVisible(component);
    styleRows.push_back(std::move(row));
    updateEnablement();
}

void DariusMrt3UI::setupSoundSlider(CustomSlider& slider, juce::Label& label, const juce::String& name,
                                    double min, double max, double step, double fallback, const juce::String& tip)
{
    content.addChildComponent(styleLabel(label, name));
    slider.setRange(min, max, step);
    slider.setValue(fallback, juce::dontSendNotification);
    slider.setDoubleClickReturnValue(true, fallback);
    slider.setThemeColors(Theme::Colors::ButtonInactive, Theme::Colors::Darius,
                          Theme::Colors::TextPrimary, Theme::Colors::TextSecondary);
    slider.setTooltip(tip + ". double-click to reset");
    slider.onValueChange = [this] { stateChanged(); };
    content.addChildComponent(slider);
}

void DariusMrt3UI::setAdvancedOpen(bool open)
{
    advancedOpen = open;
    for (auto* component : std::initializer_list<juce::Component*> {
             &defaultsButton, &seedLabel, &seedEditor, &useSeedToggle,
             &styleGuidanceLabel, &styleGuidanceSlider, &audioGuidanceLabel, &audioGuidanceSlider,
             &roleGuidanceLabel, &roleGuidanceSlider, &temperatureLabel, &temperatureSlider,
             &topKLabel, &topKSlider })
        component->setVisible(open);
    resized();
}

void DariusMrt3UI::resetSound()
{
    styleGuidanceSlider.setValue(defaultStyleGuidance, juce::dontSendNotification);
    audioGuidanceSlider.setValue(defaultAudioGuidance, juce::dontSendNotification);
    roleGuidanceSlider.setValue(defaultRoleGuidance, juce::dontSendNotification);
    temperatureSlider.setValue(defaultTemperature, juce::dontSendNotification);
    topKSlider.setValue(defaultTopK, juce::dontSendNotification);
    stateChanged();
}

void DariusMrt3UI::updateSeedEditor()
{
    const bool on = useSeedToggle.getToggleState();
    seedEditor.setEnabled(on);
    seedEditor.setAlpha(on ? 1.0f : 0.45f);
}

void DariusMrt3UI::addSoundSettings(juce::DynamicObject& request)
{
    auto seed = static_cast<juce::uint32>(juce::jlimit<juce::int64>(0, 0xffffffffLL, seedEditor.getText().getLargeIntValue()));
    if (!useSeedToggle.getToggleState() || seedEditor.isEmpty())
    {
        seed = static_cast<juce::uint32>(juce::Random::getSystemRandom().nextInt());
        seedEditor.setText(juce::String(static_cast<juce::int64>(seed)), juce::dontSendNotification);
        stateChanged();
    }
    request.setProperty("seed", static_cast<juce::int64>(seed));
    request.setProperty("temperature", temperatureSlider.getValue());
    request.setProperty("topK", juce::roundToInt(topKSlider.getValue()));
    request.setProperty("styleGuidance", styleGuidanceSlider.getValue());
    request.setProperty("audioGuidance", audioGuidanceSlider.getValue());
    request.setProperty("roleGuidance", roleGuidanceSlider.getValue());
}

void DariusMrt3UI::removeStyleRow(int index)
{
    if (!juce::isPositiveAndBelow(index, static_cast<int>(styleRows.size())) || styleRows.size() <= 1)
        return;
    styleRows.erase(styleRows.begin() + index);
    updateEnablement();
    resized();
    stateChanged();
}

void DariusMrt3UI::setServerStatus(const juce::String& problem, const juce::String& location)
{
    if (serverProblem == problem && serverLocation == location)
        return;
    serverProblem = problem;
    serverLocation = location;
    // No location means there's nothing to report when all is well (the remote
    // backend), so the line goes away.
    const auto text = problem.isNotEmpty() ? problem
                    : location.isNotEmpty() ? "ready on " + location : juce::String();
    statusLabel.setText(text, juce::dontSendNotification);
    statusLabel.setColour(juce::Label::textColourId, problem.isNotEmpty() ? juce::Colours::orange : juce::Colours::green);
    if (statusLabel.isVisible() != text.isNotEmpty())
    {
        statusLabel.setVisible(text.isNotEmpty());
        resized();
    }
    updateEnablement();
}

void DariusMrt3UI::setHostTempo(double beatBpm, int beatsPerBar)
{
    const bool known = beatBpm > 0.0 && juce::isPositiveAndBelow(beatsPerBar - 1, 32);
    if (!known) { beatBpm = 0.0; beatsPerBar = 0; }
    if (beatBpm == hostBeatBpm && beatsPerBar == hostBeatsPerBar && tempoLabel.getText().isNotEmpty())
        return;
    hostBeatBpm = beatBpm;
    hostBeatsPerBar = beatsPerBar;
    tempoLabel.setText(known ? juce::String(beatBpm, 1) + " bpm, " + juce::String(beatsPerBar) + " beats a bar"
                             : "needs tempo from your DAW", juce::dontSendNotification);
    primingBox.setEnabled(known);
    primingBox.setTooltip(known ? "MRT3 listens to these opening bars once, then plays along from the start. start the source on a downbeat."
                                : "priming needs tempo and meter from your DAW");
}

void DariusMrt3UI::setAudioSourceRecording(bool useRecording)
{
    audioSourceRecording = useRecording;
    updateSourceButtons();
    updateEnablement();
}

void DariusMrt3UI::setAudioSourceAvailability(bool recording, bool output)
{
    if (recordingAvailable == recording && outputAvailable == output)
        return;
    recordingAvailable = recording;
    outputAvailable = output;
    updateSourceButtons();
    updateEnablement();
}

void DariusMrt3UI::setGenerating(bool isGenerating)
{
    generating = isGenerating;
    generateButton.setButtonText(generating ? "generating..." : "generate");
    updateEnablement();
}

void DariusMrt3UI::setVisibleForTab(bool visible)
{
    setVisible(visible);
    if (visible) toFront(false);
}

void DariusMrt3UI::rollStyle(CustomTextEditor* editor)
{
    auto row = std::find_if(styleRows.begin(), styleRows.end(),
                            [editor](const StyleRow& candidate) { return candidate.text.get() == editor; });
    if (row == styleRows.end())
        return;

    const int role = roleBits[juce::jlimit(0, roleIds.size() - 1, roleBox.getSelectedId() - 1)];
    const int category = row->diceCategory;
    row->diceCategory = (category + 1) % 3;

    // Prefer a style no row is using; failing that, anything but this row's own.
    const auto inUse = [this](const char* text)
    {
        return std::any_of(styleRows.begin(), styleRows.end(),
                           [text](const StyleRow& other) { return other.text->getText() == text; });
    };
    std::vector<const char*> choices;
    for (const auto& suggestion : suggestions)
        if (suggestion.category == category && (suggestion.roles & role) && !inUse(suggestion.text))
            choices.push_back(suggestion.text);
    if (choices.empty())
        for (const auto& suggestion : suggestions)
            if (suggestion.category == category && (suggestion.roles & role) && editor->getText() != suggestion.text)
                choices.push_back(suggestion.text);
    if (choices.empty())
        return;

    editor->setText(choices[(size_t) juce::Random::getSystemRandom().nextInt((int) choices.size())],
                    juce::sendNotification);
}

juce::String DariusMrt3UI::getRole() const
{
    return roleIds[juce::jlimit(0, roleIds.size() - 1, roleBox.getSelectedId() - 1)];
}

int DariusMrt3UI::getPrimeBars() const
{
    if (!primingBox.isEnabled())
        return 0;
    return primeChoices[juce::jlimit(0, 3, primingBox.getSelectedId() - 1)];
}

juce::Array<juce::var> DariusMrt3UI::getStyles() const
{
    juce::Array<juce::var> styles;
    for (const auto& row : styleRows)
    {
        const auto text = row.text->getText().trim();
        if (text.isEmpty() || row.weight->getValue() <= 0.0)
            continue;
        auto style = std::make_unique<juce::DynamicObject>();
        style->setProperty("text", text);
        style->setProperty("weight", row.weight->getValue());
        styles.add(juce::var(style.release()));
    }
    return styles;
}

void DariusMrt3UI::updateSourceButtons()
{
    recordingButton.setToggleState(audioSourceRecording, juce::dontSendNotification);
    outputButton.setToggleState(!audioSourceRecording, juce::dontSendNotification);
    recordingButton.setEnabled(recordingAvailable || audioSourceRecording);
    outputButton.setEnabled(outputAvailable || !audioSourceRecording);
}

void DariusMrt3UI::updateEnablement()
{
    const bool sourceReady = audioSourceRecording ? recordingAvailable : outputAvailable;
    generateButton.setEnabled(!generating && serverProblem.isEmpty() && sourceReady);
    generateButton.setTooltip(serverProblem.isNotEmpty() ? serverProblem
                              : !sourceReady ? juce::String(audioSourceRecording ? "record something first" : "no output yet")
                              : juce::String());
    addStyleButton.setEnabled(static_cast<int>(styleRows.size()) < maxStyles);
    for (auto& row : styleRows)
        row.remove->setVisible(styleRows.size() > 1);
}

void DariusMrt3UI::stateChanged()
{
    if (onStateChanged) onStateChanged();
}

juce::String DariusMrt3UI::serializeState() const
{
    auto state = std::make_unique<juce::DynamicObject>();
    state->setProperty("role", getRole());
    state->setProperty("primingBars", primeChoices[juce::jlimit(0, 3, primingBox.getSelectedId() - 1)]);
    juce::Array<juce::var> styles;
    for (const auto& row : styleRows)
    {
        auto style = std::make_unique<juce::DynamicObject>();
        style->setProperty("text", row.text->getText());
        style->setProperty("weight", row.weight->getValue());
        styles.add(juce::var(style.release()));
    }
    state->setProperty("styles", styles);
    state->setProperty("advancedOpen", advancedOpen);
    state->setProperty("seed", seedEditor.getText());
    state->setProperty("useSeed", useSeedToggle.getToggleState());
    state->setProperty("styleGuidance", styleGuidanceSlider.getValue());
    state->setProperty("audioGuidance", audioGuidanceSlider.getValue());
    state->setProperty("roleGuidance", roleGuidanceSlider.getValue());
    state->setProperty("temperature", temperatureSlider.getValue());
    state->setProperty("topK", topKSlider.getValue());
    return juce::JSON::toString(juce::var(state.release()), true);
}

void DariusMrt3UI::restoreState(const juce::String& json)
{
    const auto state = juce::JSON::parse(json);
    if (!state.isObject())
        return;
    if (const auto role = roleIds.indexOf(state.getProperty("role", {}).toString()); role >= 0)
        roleBox.setSelectedId(role + 1, juce::dontSendNotification);
    if (state.hasProperty("primingBars"))
    {
        const int bars = static_cast<int>(state.getProperty("primingBars", 2));
        for (int i = 0; i < 4; ++i)
            if (primeChoices[i] == bars)
                primingBox.setSelectedId(i + 1, juce::dontSendNotification);
    }
    if (const auto* styles = state.getProperty("styles", {}).getArray(); styles != nullptr && !styles->isEmpty())
    {
        styleRows.clear();
        for (const auto& style : *styles)
            addStyleRow(style.getProperty("text", {}).toString(), static_cast<double>(style.getProperty("weight", 1.0)));
    }
    // setValue clamps to each slider's range and snaps to its step.
    const auto restore = [&state](CustomSlider& slider, const char* key)
    {
        if (state.hasProperty(key))
            slider.setValue(static_cast<double>(state.getProperty(key, slider.getValue())), juce::dontSendNotification);
    };
    restore(styleGuidanceSlider, "styleGuidance");
    restore(audioGuidanceSlider, "audioGuidance");
    restore(roleGuidanceSlider, "roleGuidance");
    restore(temperatureSlider, "temperature");
    restore(topKSlider, "topK");
    seedEditor.setText(state.getProperty("seed", {}).toString().retainCharacters("0123456789").substring(0, 10),
                       juce::dontSendNotification);
    useSeedToggle.setToggleState(static_cast<bool>(state.getProperty("useSeed", false)), juce::dontSendNotification);
    updateSeedEditor();
    updateEnablement();
    setAdvancedOpen(static_cast<bool>(state.getProperty("advancedOpen", false)));
}

void DariusMrt3UI::drawDice(juce::Graphics& g, juce::Rectangle<float> bounds, bool hovered, bool pressed)
{
    const auto background = pressed ? Theme::Colors::Darius
                          : hovered ? Theme::Colors::Darius.brighter(0.3f)
                                    : Theme::Colors::Darius.withAlpha(0.8f);
    g.setColour(background);
    g.fillRoundedRectangle(bounds, 2.0f);
    g.setColour(pressed ? Theme::Colors::Background : juce::Colours::white);
    const float radius = bounds.getWidth() * 0.12f;
    const float offset = bounds.getWidth() * 0.25f;
    const auto centre = bounds.getCentre();
    for (const auto [dx, dy] : { std::pair { 0.f, 0.f }, { -1.f, -1.f }, { 1.f, -1.f }, { -1.f, 1.f }, { 1.f, 1.f } })
        g.fillEllipse(centre.x + dx * offset - radius, centre.y + dy * offset - radius, radius * 2, radius * 2);
}
