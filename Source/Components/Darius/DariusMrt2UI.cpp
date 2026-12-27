// SPDX-FileCopyrightText: 2025-2026 Kevin Griffing
// SPDX-License-Identifier: AGPL-3.0-only

#include "DariusMrt2UI.h"
#include "../../Utils/ScrollingPanel.h"
#include "../../Utils/Theme.h"

namespace
{
    constexpr int kOuterMargin = 12;
    constexpr int kRowHeight = 24;
    constexpr int kLabelWidth = 70;
    constexpr int kBoxWidth = 130;

    constexpr int countInChoices[] { 0, 1, 2, 4 };
    const juce::StringArray drumIds { "auto", "on", "off" };
    const juce::StringArray sourceIds { "midi", "recording", "output" };
    const juce::StringArray playIds { "both", "melody", "chords" };

    // The server's defaults. Its note guidance is higher than MRT2's own 1, which skips some of the notes.
    constexpr double defaultStyleGuidance = 3.0, defaultNoteGuidance = 5.0, defaultDrumGuidance = 1.0;
    constexpr double defaultTemperature = 1.3, defaultTopK = 40.0;

    template <size_t N>
    int indexOf(const int (&choices)[N], int value, int fallback)
    {
        for (size_t i = 0; i < N; ++i)
            if (choices[i] == value)
                return static_cast<int>(i);
        return fallback;
    }

    int selected(const juce::ComboBox& box) { return juce::jmax(0, box.getSelectedId() - 1); }

    juce::String counted(int count, const char* thing) { return juce::String(count) + " " + thing + (count == 1 ? "" : "s"); }
}

juce::Label& DariusMrt2UI::styleLabel(juce::Label& label, const juce::String& text)
{
    label.setText(text, juce::dontSendNotification);
    label.setFont(juce::FontOptions(12.0f));
    label.setColour(juce::Label::textColourId, Theme::Colors::TextSecondary);
    label.setJustificationType(juce::Justification::centredLeft);
    return label;
}

DariusMrt2UI::DariusMrt2UI()
{
    viewport.setViewedComponent(&content, false);
    viewport.setScrollBarsShown(true, false);
    scrollLookAndFeel.setScrollbarAccentColour(Theme::Colors::Darius);
    viewport.getVerticalScrollBar().setLookAndFeel(&scrollLookAndFeel);
    addAndMakeVisible(viewport);

    titleLabel.setText("darius (MRT2)", juce::dontSendNotification);
    titleLabel.setFont(juce::FontOptions(16.0f, juce::Font::bold));
    titleLabel.setColour(juce::Label::textColourId, Theme::Colors::TextPrimary);
    titleLabel.setJustificationType(juce::Justification::centred);
    addAndMakeVisible(titleLabel);

    addAndMakeVisible(styleLabel(statusLabel, serverProblem));
    statusLabel.setJustificationType(juce::Justification::centred);
    statusLabel.setColour(juce::Label::textColourId, juce::Colours::orange);

    content.addAndMakeVisible(styleLabel(sourceLabel, "notes from"));
    for (auto [button, from, tip] : { std::tuple { &midiButton, Source::Midi, "midi files you choose" },
                                      { &recordingButton, Source::Recording, "the melody and chords of your recording" },
                                      { &outputButton, Source::Output, "the melody and chords of the output" } })
    {
        button->setButtonText(sourceIds[static_cast<int>(from)]);
        button->setTooltip(tip);
        button->setRadioGroupId(0x4d5232);
        button->setColour(juce::ToggleButton::textColourId, juce::Colour(0xffcccccc));
        button->setColour(juce::ToggleButton::tickColourId, Theme::Colors::Darius);
        button->onClick = [this, button = button, from = from]
        {
            if (!button->getToggleState() || source == from) return;
            setSource(from);
            stateChanged();
        };
        content.addAndMakeVisible(*button);
    }
    content.addChildComponent(styleLabel(audioLabel, {}));
    audioLabel.setJustificationType(juce::Justification::topLeft);
    audioLabel.setMinimumHorizontalScale(1.0f);

    for (const auto lane : { Lane::Melody, Lane::Chords })
    {
        auto& slot = laneFor(lane).slot;
        slot.onFile = [this, lane](const juce::File& file) { loadMidi(lane, file); stateChanged(); };
        slot.onClear = [this, lane] { clearMidi(lane); stateChanged(); };
        content.addAndMakeVisible(slot);
    }
    content.addChildComponent(styleLabel(playLabel, "play"));
    setupBox(playBox, { "both together", "melody alone", "chords alone" }, 0,
             "both together is one performance, and mrt2 decides which instrument plays what. render each alone, "
             "with its own styles, for two parts you can mix");

    content.addAndMakeVisible(styleLabel(lengthLabel, {}));
    content.addAndMakeVisible(styleLabel(tempoLabel, {}));
    tempoLabel.setJustificationType(juce::Justification::centredRight);
    bpmControl.setRange(40.0, 240.0, 1.0);
    bpmControl.setValue(120.0, false);
    bpmControl.setAccentColour(Theme::Colors::Darius);
    bpmControl.onValueChange = [this](double bpm)
    {
        updateTempo();
        if (onBpmChanged) onBpmChanged(bpm);
    };
    content.addChildComponent(bpmControl);

    content.addChildComponent(styleLabel(modelLabel, "model"));
    setupBox(modelBox, {}, 0, "base sounds better. small is faster and needs less memory");
    modelBox.setVisible(false);
    modelBox.onChange = [this] { wantedModel = modelIds[selected(modelBox)]; stateChanged(); };

    content.addAndMakeVisible(styleLabel(notesLabel, "notes"));
    setupBox(notesBox, { "only my notes", "mrt2 joins in" }, 0,
             "only my notes silences every other pitch. mrt2 joins in lets it add its own around them");
    content.addAndMakeVisible(styleLabel(drumsLabel, "drums"));
    setupBox(drumsBox, { "up to mrt2", "on", "off" }, 0, "whether there are drums. mrt2 plays its own, not a pattern of yours");
    drumsBox.onChange = [this] { updateEnablement(); stateChanged(); };
    content.addAndMakeVisible(styleLabel(pulseLabel, "pulse"));
    setupBox(pulseBox, { "off", "every beat", "every 2 beats", "every bar" }, 0,
             "strikes held notes again on the beat. busy midi keeps mrt2 in time by itself. try this when long "
             "chords drift off your tempo");
    content.addAndMakeVisible(styleLabel(countInLabel, "count-in"));
    juce::StringArray countIns;
    for (const int bars : countInChoices)
        countIns.add(bars == 0 ? "off" : juce::String(bars) + (bars == 1 ? " bar" : " bars"));
    setupBox(countInBox, countIns, 3, "bars of drums mrt2 hears first, to get the tempo. they aren't in the output. "
             "not used with drums off, since some of their sound can carry over");

    styles.onChange = [this] { updateEnablement(); stateChanged(); };
    styles.enableAutomation();
    styles.onRowsChanged = [this] { resized(); };
    content.addAndMakeVisible(styles);

    advancedButton.setButtonText("advanced");
    advancedButton.setButtonStyle(CustomButton::ButtonStyle::Darius);
    advancedButton.setTooltip("seed, attack, sampling and guidance");
    advancedButton.onClick = [this] { setAdvancedOpen(!advancedOpen); stateChanged(); };
    content.addAndMakeVisible(advancedButton);

    defaultsButton.setButtonText("defaults");
    defaultsButton.setButtonStyle(CustomButton::ButtonStyle::Darius);
    defaultsButton.setTooltip("return attack, sampling and guidance to darius's own values");
    defaultsButton.onClick = [this] { resetSound(); };
    content.addChildComponent(defaultsButton);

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
                          "with the same settings");
    seedEditor.onTextChange = [this] { stateChanged(); };
    content.addChildComponent(seedEditor);
    updateSeedEditor();

    content.addChildComponent(styleLabel(attackLabel, "attack"));
    setupBox(attackBox, { "as written", "mrt2 phrases" }, 0,
             "as written strikes each note where it starts. mrt2 phrases holds the notes and leaves the attacks to it");
    attackBox.setVisible(false);
    setupSoundSlider(styleGuidanceSlider, styleGuidanceLabel, "style guidance", -1.0, 7.0, 0.2, defaultStyleGuidance,
                     "how firmly MRT2 follows the styles");
    setupSoundSlider(noteGuidanceSlider, noteGuidanceLabel, "note guidance", -1.0, 7.0, 0.2, defaultNoteGuidance,
                     "how firmly MRT2 follows the notes. lower leaves some of them out");
    setupSoundSlider(drumGuidanceSlider, drumGuidanceLabel, "drum guidance", -1.0, 7.0, 1.0, defaultDrumGuidance,
                     "how firmly MRT2 follows drums on or off");
    setupSoundSlider(temperatureSlider, temperatureLabel, "temperature", 0.0, 2.0, 0.05, defaultTemperature,
                     "lower is steadier and more repetitive. higher is looser and stranger");
    setupSoundSlider(topKSlider, topKLabel, "top-k", 1.0, 1024.0, 1.0, defaultTopK,
                     "how many candidates MRT2 chooses from at each step");
    topKSlider.setSkewFactorFromMidPoint(100.0);

    generateButton.setButtonText("generate");
    generateButton.setButtonStyle(CustomButton::ButtonStyle::Darius);
    generateButton.onClick = [this] { if (onGenerate) onGenerate(); };
    addAndMakeVisible(generateButton);

    content.addAndMakeVisible(styleLabel(hintLabel, "the output starts on the first beat of a bar."));
    hintLabel.setJustificationType(juce::Justification::centred);
    hintLabel.setMinimumHorizontalScale(0.8f);

    updateTempo();
}

DariusMrt2UI::~DariusMrt2UI()
{
    viewport.getVerticalScrollBar().setLookAndFeel(nullptr);
}

void DariusMrt2UI::setupBox(CustomComboBox& box, const juce::StringArray& items, int selectedIndex, const juce::String& tip)
{
    for (int i = 0; i < items.size(); ++i)
        box.addItem(items[i], i + 1);
    box.setSelectedId(selectedIndex + 1, juce::dontSendNotification);
    box.setTooltip(tip);
    box.onChange = [this] { stateChanged(); };
    content.addAndMakeVisible(box);
}

void DariusMrt2UI::setupSoundSlider(CustomSlider& slider, juce::Label& label, const juce::String& name,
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

void DariusMrt2UI::resized()
{
    auto area = getLocalBounds();
    titleBounds = area.removeFromTop(28).reduced(kOuterMargin, 0);
    titleLabel.setBounds(titleBounds);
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

int DariusMrt2UI::layoutContent(int width)
{
    auto area = juce::Rectangle<int>(0, 0, width, 10000).reduced(kOuterMargin, 0);
    const int top = area.getY();

    auto row = area.removeFromTop(kRowHeight);
    sourceLabel.setBounds(row.removeFromLeft(kLabelWidth));
    midiButton.setBounds(row.removeFromLeft(62));
    recordingButton.setBounds(row.removeFromLeft(94));
    outputButton.setBounds(row.removeFromLeft(80));
    area.removeFromTop(4);

    if (source == Source::Midi)
    {
        constexpr int gap = 8;
        const int slotWidth = (area.getWidth() - gap) / 2;
        row = area.removeFromTop(juce::jmax(melody.slot.heightForWidth(slotWidth), chords.slot.heightForWidth(slotWidth)));
        melody.slot.setBounds(row.removeFromLeft(slotWidth));
        row.removeFromLeft(gap);
        chords.slot.setBounds(row);
    }
    else
        audioLabel.setBounds(area.removeFromTop(34));
    area.removeFromTop(8);

    if (playBox.isVisible())
    {
        row = area.removeFromTop(kRowHeight);
        playLabel.setBounds(row.removeFromLeft(kLabelWidth));
        playBox.setBounds(row.removeFromLeft(kBoxWidth));
        area.removeFromTop(6);
    }

    row = area.removeFromTop(kRowHeight);
    bpmControl.setBounds(row.withTrimmedLeft(row.getWidth() - 76).reduced(0, 2));
    lengthLabel.setBounds(row.removeFromLeft(row.getWidth() / 2));
    tempoLabel.setBounds(row);
    area.removeFromTop(6);

    if (modelBox.isVisible())
    {
        row = area.removeFromTop(kRowHeight);
        modelLabel.setBounds(row.removeFromLeft(kLabelWidth));
        modelBox.setBounds(row.removeFromLeft(kBoxWidth));
        area.removeFromTop(6);
    }

    // Two short settings to a row, so the styles stay in view.
    const auto pair = [&](juce::Label& leftLabel, juce::Component& left, juce::Label& rightLabel, juce::Component& right)
    {
        row = area.removeFromTop(kRowHeight);
        auto half = row.removeFromLeft((row.getWidth() + kLabelWidth - 50) / 2);
        leftLabel.setBounds(half.removeFromLeft(kLabelWidth));
        left.setBounds(half);
        row.removeFromLeft(8);
        rightLabel.setBounds(row.removeFromLeft(52));
        right.setBounds(row);
        area.removeFromTop(6);
    };
    pair(notesLabel, notesBox, drumsLabel, drumsBox);
    pair(pulseLabel, pulseBox, countInLabel, countInBox);
    area.removeFromTop(4);

    styles.setBounds(area.removeFromTop(styles.getPreferredHeight()));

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

        row = area.removeFromTop(kRowHeight);
        attackLabel.setBounds(row.removeFromLeft(100));
        attackBox.setBounds(row.removeFromLeft(kBoxWidth));
        area.removeFromTop(6);

        for (auto [slider, label] : { std::pair { &styleGuidanceSlider, &styleGuidanceLabel },
                                      { &noteGuidanceSlider, &noteGuidanceLabel },
                                      { &drumGuidanceSlider, &drumGuidanceLabel },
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

void DariusMrt2UI::loadMidi(Lane lane, const juce::File& file)
{
    laneFor(lane).file = file;
    laneFor(lane).midi = yueymidi::readInputFile(file, yueymidi::ReadFor::Notes);
    updateMidiSlots();
}

void DariusMrt2UI::clearMidi(Lane lane)
{
    laneFor(lane).file = juce::File();
    laneFor(lane).midi = {};
    updateMidiSlots();
}

bool DariusMrt2UI::plays(const MidiLane& lane) const
{
    if (!lane.midi.ok) return false;
    if (!melody.midi.ok || !chords.midi.ok || selected(playBox) == 0) return true;
    return &lane == (selected(playBox) == 1 ? &melody : &chords);
}

int DariusMrt2UI::midiBars() const
{
    int bars = 1;
    for (const auto* lane : { &melody, &chords })
        if (lane->midi.ok)
            bars = juce::jmax(bars, DariusRender::barsFor(lane->midi.clip, meter));
    return bars;
}

void DariusMrt2UI::updateMidiSlots()
{
    for (auto* lane : { &melody, &chords })
    {
        if (lane->file == juce::File())
            lane->slot.showEmpty();
        else if (!lane->midi.ok)
            lane->slot.showInvalid(lane->file, lane->midi.error);
        else
        {
            auto summary = counted(static_cast<int>(lane->midi.clip.notes.size()), "note");
            if (meter.known())
                summary << ", " << counted(DariusRender::barsFor(lane->midi.clip, meter), "bar");
            if (lane->midi.drumNotes > 0)
                summary << ". the drum notes were left out: mrt2 plays its own drums";
            lane->slot.showLoaded(lane->file, summary);
        }
    }
    updateSource();
}

void DariusMrt2UI::setSource(Source next)
{
    source = next;
    updateSource();
}

void DariusMrt2UI::updateSource()
{
    const bool midi = source == Source::Midi;
    midiButton.setToggleState(midi, juce::dontSendNotification);
    recordingButton.setToggleState(source == Source::Recording, juce::dontSendNotification);
    outputButton.setToggleState(source == Source::Output, juce::dontSendNotification);
    melody.slot.setVisible(midi);
    chords.slot.setVisible(midi);
    audioLabel.setVisible(!midi);
    // A problem with the server is on the status line already.
    const bool problem = serverProblem.isEmpty() && audioProblem.isNotEmpty();
    audioLabel.setText(problem ? audioProblem
                       : "darius writes out the melody and chords of your " + sourceIds[static_cast<int>(source)]
                         + ", and mrt2 plays those. set your project to its tempo", juce::dontSendNotification);
    audioLabel.setColour(juce::Label::textColourId, problem ? juce::Colours::orange : Theme::Colors::TextSecondary);

    const bool both = !midi || (melody.midi.ok && chords.midi.ok);
    playLabel.setVisible(both);
    playBox.setVisible(both);
    juce::String length;
    if (!midi)
        length = audioSeconds() > 0.0 ? "makes " + juce::String(audioSeconds(), 1) + " seconds, like your " + sourceIds[static_cast<int>(source)]
                                      : juce::String();
    else if (!melody.midi.ok && !chords.midi.ok)
        length = "the midi sets the length";
    else if (meter.known())
        length = "makes " + counted(midiBars(), "bar");
    lengthLabel.setText(length, juce::dontSendNotification);
    hintLabel.setText(midi ? "the output starts on the first beat of a bar."
                           : "the output starts where your " + sourceIds[static_cast<int>(source)] + " does.", juce::dontSendNotification);
    updateEnablement();
    resized();
}

void DariusMrt2UI::setAudioProblem(const juce::String& problem)
{
    if (audioProblem == problem)
        return;
    audioProblem = problem;
    updateSource();
}

void DariusMrt2UI::setAudioSources(double recording, double output)
{
    if (recordingSeconds == recording && outputSeconds == output)
        return;
    recordingSeconds = recording;
    outputSeconds = output;
    updateSource();
}

void DariusMrt2UI::setServerLimits(int newMaxAudioSeconds, bool takesCurves)
{
    maxAudioSeconds = newMaxAudioSeconds;
    serverTakesCurves = takesCurves;
    updateEnablement();
}

double DariusMrt2UI::getRangeSeconds() const
{
    if (source != Source::Midi)
        return juce::jmin(audioSeconds(), static_cast<double>(maxAudioSeconds));
    if (!meter.known() || (!melody.midi.ok && !chords.midi.ok))
        return 0.0;
    return midiBars() * meter.beatsPerBar * 60.0 / meter.bpm;
}

void DariusMrt2UI::setServerStatus(const juce::String& problem, const juce::String& location)
{
    if (serverProblem == problem && serverLocation == location)
        return;
    serverProblem = problem;
    serverLocation = location;
    const auto text = problem.isNotEmpty() ? problem
                    : location.isNotEmpty() ? "ready on " + location : juce::String();
    statusLabel.setText(text, juce::dontSendNotification);
    statusLabel.setColour(juce::Label::textColourId, problem.isNotEmpty() ? juce::Colours::orange : juce::Colours::green);
    if (statusLabel.isVisible() != text.isNotEmpty())
    {
        statusLabel.setVisible(text.isNotEmpty());
        resized();
    }
    updateSource();
}

void DariusMrt2UI::setModels(const juce::var& models)
{
    juce::StringArray ids, labels;
    if (const auto* list = models.getArray())
        for (const auto& model : *list)
            if (const auto id = model.getProperty("id", {}).toString(); id.isNotEmpty())
            {
                ids.add(id);
                labels.add(model.getProperty("label", id).toString());
            }
    if (ids == modelIds)
        return;
    modelIds = ids;
    modelBox.clear(juce::dontSendNotification);
    for (int i = 0; i < ids.size(); ++i)
        modelBox.addItem(labels[i], i + 1);
    // The server lists the best first.
    modelBox.setSelectedId(juce::jmax(0, ids.indexOf(wantedModel)) + 1, juce::dontSendNotification);
    modelLabel.setVisible(ids.size() > 1);
    modelBox.setVisible(ids.size() > 1);
    resized();
}

void DariusMrt2UI::setHostTempo(double quarterBpm, double beatBpm, int beatsPerBar)
{
    if (standalone)
        return;
    const auto next = DariusRender::meterFor(quarterBpm, beatBpm, beatsPerBar);
    const auto text = next.known()
        ? juce::String(quarterBpm, 1) + " bpm, " + juce::String(beatsPerBar) + "/" + juce::String(juce::roundToInt(4.0 * beatBpm / quarterBpm))
        : juce::String("needs tempo from your DAW");
    if (text == tempoLabel.getText() && next.bpm == meter.bpm)
        return;
    meter = next;
    tempoLabel.setText(text, juce::dontSendNotification);
    updateMidiSlots();
}

void DariusMrt2UI::setStandalone(bool isStandalone)
{
    standalone = isStandalone;
    bpmControl.setVisible(standalone);
    tempoLabel.setVisible(!standalone);
    updateTempo();
}

void DariusMrt2UI::setStandaloneBpm(double bpm)
{
    bpmControl.setValue(bpm, false);
    updateTempo();
}

void DariusMrt2UI::updateTempo()
{
    if (standalone)
        meter = DariusRender::meterFor(bpmControl.getValue(), bpmControl.getValue(), 4);
    else if (!meter.known())
        tempoLabel.setText("needs tempo from your DAW", juce::dontSendNotification);
    updateMidiSlots();
}

void DariusMrt2UI::setGenerating(bool isGenerating)
{
    generating = isGenerating;
    generateButton.setButtonText(generating ? "generating..." : "generate");
    updateEnablement();
}

void DariusMrt2UI::setVisibleForTab(bool visible)
{
    setVisible(visible);
    if (visible) toFront(false);
}

void DariusMrt2UI::setAdvancedOpen(bool open)
{
    advancedOpen = open;
    for (auto* component : std::initializer_list<juce::Component*> {
             &defaultsButton, &seedLabel, &seedEditor, &useSeedToggle, &attackLabel, &attackBox,
             &styleGuidanceLabel, &styleGuidanceSlider, &noteGuidanceLabel, &noteGuidanceSlider,
             &drumGuidanceLabel, &drumGuidanceSlider, &temperatureLabel, &temperatureSlider,
             &topKLabel, &topKSlider })
        component->setVisible(open);
    resized();
}

void DariusMrt2UI::resetSound()
{
    attackBox.setSelectedId(1, juce::dontSendNotification);
    styleGuidanceSlider.setValue(defaultStyleGuidance, juce::dontSendNotification);
    noteGuidanceSlider.setValue(defaultNoteGuidance, juce::dontSendNotification);
    drumGuidanceSlider.setValue(defaultDrumGuidance, juce::dontSendNotification);
    temperatureSlider.setValue(defaultTemperature, juce::dontSendNotification);
    topKSlider.setValue(defaultTopK, juce::dontSendNotification);
    stateChanged();
}

void DariusMrt2UI::updateSeedEditor()
{
    const bool on = useSeedToggle.getToggleState();
    seedEditor.setEnabled(on);
    seedEditor.setAlpha(on ? 1.0f : 0.45f);
}

juce::String DariusMrt2UI::blocker() const
{
    if (generating) return "darius is already generating";
    if (serverProblem.isNotEmpty()) return serverProblem;
    if (!meter.known()) return "darius needs the tempo from your DAW";
    if (styles.isAutomated() && !serverTakesCurves)
        return "style automation needs a newer darius - update gary4local, or close automation";
    if (source != Source::Midi)
        return audioProblem.isNotEmpty() ? audioProblem
             : audioSeconds() > 0.0 ? juce::String()
             : juce::String(source == Source::Recording ? "record something first" : "no output yet");
    if (melody.refused() || chords.refused()) return "remove the midi file it can't use, or choose another";
    if (!melody.midi.ok && !chords.midi.ok) return "add some midi first";
    return {};
}

bool DariusMrt2UI::drumsOff() const { return drumIds[selected(drumsBox)] == "off"; }

void DariusMrt2UI::updateEnablement()
{
    countInBox.setEnabled(!drumsOff());
    countInBox.setAlpha(drumsOff() ? 0.45f : 1.0f);
    const auto reason = blocker();
    generateButton.setEnabled(reason.isEmpty());
    generateButton.setTooltip(reason);
}

void DariusMrt2UI::stateChanged()
{
    if (onStateChanged) onStateChanged();
}

juce::var DariusMrt2UI::makeRequest()
{
    auto seed = static_cast<juce::uint32>(juce::jlimit<juce::int64>(0, 0xffffffffLL, seedEditor.getText().getLargeIntValue()));
    if (!useSeedToggle.getToggleState() || seedEditor.isEmpty())
    {
        seed = static_cast<juce::uint32>(juce::Random::getSystemRandom().nextInt());
        seedEditor.setText(juce::String(static_cast<juce::int64>(seed)), juce::dontSendNotification);
        stateChanged();
    }

    auto request = std::make_unique<juce::DynamicObject>();
    if (modelIds.size() > 0)
        request->setProperty("model", modelIds[selected(modelBox)]);
    request->setProperty("bpm", meter.bpm);
    request->setProperty("beatsPerBar", meter.beatsPerBar);
    if (source == Source::Midi)
    {
        request->setProperty("bars", midiBars());
        juce::Array<juce::var> notes;
        for (const auto* lane : { &melody, &chords })
            if (plays(*lane))
                DariusRender::addNotes(notes, lane->midi.clip, meter);
        request->setProperty("notes", notes);
    }
    else
    {
        // These two are for DariusRender::addHeard and the saved settings. /generate ignores them.
        request->setProperty("notesFrom", sourceIds[static_cast<int>(source)]);
        request->setProperty("parts", playIds[juce::jmin(2, selected(playBox))]);
    }
    request->setProperty("notesOnly", selected(notesBox) == 0);
    request->setProperty("strike", selected(attackBox) == 0);
    const int pulses[] { 0, 1, 2, meter.beatsPerBar };
    request->setProperty("pulse", pulses[juce::jmin(3, selected(pulseBox))]);
    request->setProperty("noteGuidance", noteGuidanceSlider.getValue());
    request->setProperty("countIn", drumsOff() ? 0 : countInChoices[juce::jmin(3, selected(countInBox))]);
    request->setProperty("drums", drumIds[juce::jmin(2, selected(drumsBox))]);
    if (const auto wanted = styles.getStyles(getRangeSeconds() * meter.bpm / 60.0); !wanted.isEmpty())
        request->setProperty("styles", wanted);
    request->setProperty("seed", static_cast<juce::int64>(seed));
    request->setProperty("temperature", temperatureSlider.getValue());
    request->setProperty("topK", juce::roundToInt(topKSlider.getValue()));
    request->setProperty("styleGuidance", styleGuidanceSlider.getValue());
    request->setProperty("drumGuidance", drumGuidanceSlider.getValue());
    return juce::var(request.release());
}

juce::String DariusMrt2UI::serializeState() const
{
    auto state = std::make_unique<juce::DynamicObject>();
    state->setProperty("source", sourceIds[static_cast<int>(source)]);
    state->setProperty("melody", melody.file.getFullPathName());
    state->setProperty("chords", chords.file.getFullPathName());
    state->setProperty("play", selected(playBox));
    state->setProperty("model", wantedModel);
    state->setProperty("notes", selected(notesBox));
    state->setProperty("drums", drumIds[juce::jmin(2, selected(drumsBox))]);
    state->setProperty("pulse", selected(pulseBox));
    state->setProperty("countIn", countInChoices[juce::jmin(3, selected(countInBox))]);
    state->setProperty("styles", styles.getState());
    state->setProperty("automationOpen", styles.getLanes().open);
    state->setProperty("automationSnap", static_cast<int>(styles.getLanes().snap));
    state->setProperty("advancedOpen", advancedOpen);
    state->setProperty("seed", seedEditor.getText());
    state->setProperty("useSeed", useSeedToggle.getToggleState());
    state->setProperty("attack", selected(attackBox));
    state->setProperty("styleGuidance", styleGuidanceSlider.getValue());
    state->setProperty("noteGuidance", noteGuidanceSlider.getValue());
    state->setProperty("drumGuidance", drumGuidanceSlider.getValue());
    state->setProperty("temperature", temperatureSlider.getValue());
    state->setProperty("topK", topKSlider.getValue());
    return juce::JSON::toString(juce::var(state.release()), true);
}

void DariusMrt2UI::restoreState(const juce::String& json)
{
    const auto state = juce::JSON::parse(json);
    if (!state.isObject())
        return;
    const auto choose = [&state](CustomComboBox& box, const char* key)
    {
        const int index = static_cast<int>(state.getProperty(key, selected(box)));
        if (juce::isPositiveAndBelow(index, box.getNumItems()))
            box.setSelectedId(index + 1, juce::dontSendNotification);
    };
    for (auto [lane, key] : { std::pair { Lane::Melody, "melody" }, { Lane::Chords, "chords" } })
    {
        const auto path = state.getProperty(key, {}).toString();
        // A file dragged out of a DAW is often a temporary one, gone by the next session.
        if (juce::File::isAbsolutePath(path) && juce::File(path).existsAsFile())
            loadMidi(lane, juce::File(path));
        else
            clearMidi(lane);
    }
    choose(playBox, "play");
    setSource(static_cast<Source>(juce::jmax(0, sourceIds.indexOf(state.getProperty("source", "midi").toString()))));
    wantedModel = state.getProperty("model", {}).toString();
    if (const int model = modelIds.indexOf(wantedModel); model >= 0)
        modelBox.setSelectedId(model + 1, juce::dontSendNotification);
    choose(notesBox, "notes");
    drumsBox.setSelectedId(juce::jmax(0, drumIds.indexOf(state.getProperty("drums", "auto").toString())) + 1, juce::dontSendNotification);
    choose(pulseBox, "pulse");
    countInBox.setSelectedId(indexOf(countInChoices, state.getProperty("countIn", 4), 3) + 1, juce::dontSendNotification);
    styles.setState(state.getProperty("styles", {}));
    styles.getLanes().snap = gary::LaneSnapFromIndex(static_cast<int>(state.getProperty("automationSnap", 0)));
    styles.setAutomationOpen(static_cast<bool>(state.getProperty("automationOpen", false)));
    choose(attackBox, "attack");
    // setValue clamps to each slider's range and snaps to its step.
    const auto restore = [&state](CustomSlider& slider, const char* key)
    {
        if (state.hasProperty(key))
            slider.setValue(static_cast<double>(state.getProperty(key, slider.getValue())), juce::dontSendNotification);
    };
    restore(styleGuidanceSlider, "styleGuidance");
    restore(noteGuidanceSlider, "noteGuidance");
    restore(drumGuidanceSlider, "drumGuidance");
    restore(temperatureSlider, "temperature");
    restore(topKSlider, "topK");
    seedEditor.setText(state.getProperty("seed", {}).toString().retainCharacters("0123456789").substring(0, 10),
                       juce::dontSendNotification);
    useSeedToggle.setToggleState(static_cast<bool>(state.getProperty("useSeed", false)), juce::dontSendNotification);
    updateSeedEditor();
    setAdvancedOpen(static_cast<bool>(state.getProperty("advancedOpen", false)));
    updateEnablement();
}
