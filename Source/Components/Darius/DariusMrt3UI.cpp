// SPDX-FileCopyrightText: 2025-2026 Kevin Griffing
// SPDX-License-Identifier: AGPL-3.0-only

#include "DariusMrt3UI.h"
#include "../../Utils/Theme.h"

namespace
{
    constexpr int kOuterMargin = 12;
    constexpr int kRowHeight = 24;
    constexpr int kFooterHeight = 48;

    // Labels shown, and the role names the Darius server takes.
    const juce::StringArray roleLabels { "bass", "drums", "other", "bass + drums",
                                         "bass + other", "drums + other", "all parts" };
    const juce::StringArray roleIds { "bass", "drums", "other", "bass+drums",
                                      "bass+other", "drums+other", "bass+drums+other" };
    constexpr int primeChoices[] { 0, 1, 2, 4 };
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
    statusLabel.setBounds(area.removeFromTop(18).reduced(kOuterMargin, 0));
    area.removeFromTop(6);

    auto footer = area.removeFromBottom(kFooterHeight);
    generateButton.setBounds(footer.withSizeKeepingCentre(juce::jmin(220, footer.getWidth() - 2 * kOuterMargin), 36));

    viewport.setBounds(area);
    // Leave room for the scrollbar only when the controls don't fit.
    int width = area.getWidth();
    if (layoutContent(width) > area.getHeight())
        width -= viewport.getScrollBarThickness();
    const int height = layoutContent(width);
    content.setSize(width, height);
    if (height <= viewport.getHeight())
        viewport.setViewPosition(0, 0);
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

    area.removeFromTop(2);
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
    row.dice->onClick = [this, editor] { editor->setText(prompts.getNextCyclingStyle(), juce::sendNotification); };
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
    statusLabel.setText(problem.isNotEmpty() ? problem : "ready on " + location, juce::dontSendNotification);
    statusLabel.setColour(juce::Label::textColourId, problem.isNotEmpty() ? juce::Colours::orange : juce::Colours::green);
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
    updateEnablement();
    resized();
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
