// SPDX-FileCopyrightText: 2025-2026 Kevin Griffing
// SPDX-License-Identifier: AGPL-3.0-only

// Draws the yuey tab, and the ACE Music tab made from it, to PNGs, offscreen, in the states the MIDI import adds. A look at the layout
// without opening the plugin: the two audio-source states must look as they always did, and the
// midi states are where the new slots appear. Usage: ui_snapshot.exe OUTPUT_FOLDER

#include "../../Source/Components/Yuey/YueyUI.h"
#include "../../Source/Components/Yuey/YueyStylePrompts.h"

#include <cmath>
#include <iostream>

namespace
{
void snapshot(YueyUI&, const juce::File&, const juce::String&, int, int);
int failures = 0, checks = 0;
void check(bool condition, const char* message)
{
    ++checks;
    if (!condition) { ++failures; std::cout << "FAIL: " << message << "\n"; }
}

// A style's dice roll its style alone: the trigger, and the boilerplate
// styles before v0.3.6 trained with, come off the front of each caption.
void diceCases()
{
    check(yueyStyleDicePrompt("billie. lo-fi hip hop.", "billie") == "lo-fi hip hop.", "trigger dropped");
    check(yueyStyleDicePrompt("Billie. lo-fi hip hop.", "billie") == "lo-fi hip hop.", "trigger dropped whatever its case");
    check(yueyStyleDicePrompt("kev. Instrumental music. Breakbeat.", "kev") == "Breakbeat.", "old boilerplate dropped");
    check(yueyStyleDicePrompt("kevlar tones, acid house.", "kev") == "kevlar tones, acid house.", "a longer word is not the trigger");
    check(yueyStyleDicePrompt("keygen chiptune, 8-bit", "") == "keygen chiptune, 8-bit", "no trigger leaves imports alone");
    check(yueyStyleDicePrompt("  billie.  ", "billie").isEmpty(), "a caption of only the trigger rolls nothing");
    check(yueyStyleDicePrompt("billie", "billie").isEmpty(), "the bare trigger rolls nothing");
}

// Advanced sampling: profiles set every slider, a moved slider makes the
// profile custom, and the score planner's rows show only while yuey writes
// the score.
void samplingCases(const juce::File& folder)
{
    YueyUI ui;
    ui.setIsStandalone(true);
    ui.setAudioSourceAvailability(true, true);
    ui.setCreatePrompt("dark pop, close vocal");
    std::function<juce::Component*(juce::Component&, const juce::String&)> find =
        [&](juce::Component& parent, const juce::String& id) -> juce::Component*
    {
        for (auto* child : parent.getChildren())
        {
            if (child->getComponentID() == id) return child;
            if (auto* found = find(*child, id)) return found;
        }
        return nullptr;
    };
    auto* profile = dynamic_cast<juce::ComboBox*>(find(ui, "yuey-sampling-profile"));
    auto* temperature = dynamic_cast<juce::Slider*>(find(ui, "yuey-temperature"));
    auto* steps = dynamic_cast<juce::Slider*>(find(ui, "yuey-ode-steps"));
    auto* scoreLabel = find(ui, "yuey-score-planning");
    auto* scoreTopK = dynamic_cast<juce::Slider*>(find(ui, "yuey-score-top-k"));
    check(profile && temperature && steps && scoreLabel && scoreTopK, "the sampling controls exist");
    if (!profile || !temperature || !steps || !scoreLabel || !scoreTopK) return;
    int notified = 0;
    ui.onSamplingChanged = [&] { ++notified; };

    check(ui.getSamplingProfile() == "default", "the profile starts on yuey's defaults");
    check(YueyUI::sameSampling(ui.getSampling(), YueyUI::Sampling{}), "the sliders start on the server's defaults");
    check(!ui.getAdvancedOpen() && !temperature->isVisible() && !profile->isVisible(), "advanced starts folded away");

    ui.setAdvancedOpen(true);
    check(temperature->isVisible() && profile->isVisible(), "opening advanced shows the sampling rows");
    ui.setCurrentSubTab(YueyUI::SubTab::Create);
    ui.setCreateLetYueyPlan(false);
    check(!ui.scorePlanningApplies() && !scoreLabel->isVisible(), "no score planning while we write the score");
    ui.setCreateLetYueyPlan(true);
    check(ui.scorePlanningApplies() && scoreLabel->isVisible() && scoreTopK->isVisible(),
          "letting yuey plan shows the score planner's rows");
    snapshot(ui, folder, "sampling-1-create-plan", 400, 900);
    ui.setCurrentSubTab(YueyUI::SubTab::Remix);
    check(!ui.scorePlanningApplies() && !scoreLabel->isVisible(), "remix renders a transcribed score, so no planning");
    ui.setCurrentSubTab(YueyUI::SubTab::Continue);
    ui.setContinuationMethod(YueyUI::ContinuationMethod::Score);
    check(ui.scorePlanningApplies() && scoreLabel->isVisible(), "score continuation plans its new bars");
    ui.setContinuationMethod(YueyUI::ContinuationMethod::Audio);
    check(!ui.scorePlanningApplies(), "audio continuation has no score planning rows");
    ui.setCurrentSubTab(YueyUI::SubTab::Create);

    profile->setSelectedId(2, juce::sendNotificationSync);
    const auto balanced = ui.getSampling();
    check(ui.getSamplingProfile() == "balanced" && notified > 0, "choosing a profile reports it");
    check(std::abs(balanced.temperature - 0.88) < 1e-6 && std::abs(balanced.topP - 0.96) < 1e-6
          && balanced.topK == 115 && std::abs(balanced.repetitionPenalty - 1.2) < 1e-6,
          "balanced is the card's 0.88 / 0.96 / 115 / 1.20");
    check(balanced.odeSteps == 100 && std::abs(balanced.scoreTemperature - 0.8) < 1e-6
          && std::abs(balanced.scoreTopP - 0.925) < 1e-6 && balanced.scoreTopK == 40,
          "the tested profiles use 100 decoder steps and score sampling 0.8 / 0.925 / 40");
    const auto exploratory = YueyUI::samplingPreset("exploratory");
    check(std::abs(exploratory.topP - 0.975) < 1e-6 && exploratory.topK == 130,
          "exploratory's 0.975 and 130 land on the sliders' steps");

    temperature->setValue(0.9, juce::sendNotificationSync);
    check(ui.getSamplingProfile() == "custom", "moving a slider makes the profile custom");
    temperature->setValue(0.88, juce::sendNotificationSync);
    check(ui.getSamplingProfile() == "balanced", "moving it back finds the profile again");

    ui.setSampling(YueyUI::samplingPreset("focused"), "focused");
    check(ui.getSamplingProfile() == "focused" && std::abs(temperature->getValue() - 0.82) < 1e-6,
          "a restored profile and its values show as they were saved");
    ui.setAdvancedOpen(false);
    check(!temperature->isVisible() && !scoreLabel->isVisible(), "folding advanced hides every row");
}

void tempoCases(YueyUI& ui, const juce::File& folder)
{
    auto* wheel = dynamic_cast<BpmControl*>(ui.findChildWithID("yuey-bpm-control"));
    auto* display = dynamic_cast<juce::Label*>(ui.findChildWithID("yuey-host-bpm"));
    check(wheel != nullptr && display != nullptr, "tempo components exist");
    if (wheel == nullptr || display == nullptr) return;
    int changes = 0;
    ui.onPlanningChanged = [&] { ++changes; };
    const YueyUI::SubTab tabs[] = { YueyUI::SubTab::Create, YueyUI::SubTab::Remix, YueyUI::SubTab::Continue };
    ui.setIsStandalone(true);
    ui.setContinuationMethod(YueyUI::ContinuationMethod::Score);
    ui.setBpm(120);
    for (int i = 0; i < 3; ++i)
    {
        ui.setCurrentSubTab(tabs[i]);
        check(wheel->isVisible() && wheel->isEnabled() && !display->isVisible(), "standalone tabs show editable tempo");
        wheel->setValue(121 + i);
        check(ui.getBpm() == 121 + i, "standalone wheel updates the render tempo");
    }
    check(changes == 3, "standalone tempo changes notify planning once each");
    ui.setCurrentSubTab(YueyUI::SubTab::Create);
    snapshot(ui, folder, "9-create-standalone", 400, 560);
    ui.setIsStandalone(false);
    ui.setBpm(123.45);
    for (int i = 0; i < 3; ++i)
    {
        ui.setCurrentSubTab(tabs[i]);
        check(!wheel->isVisible() && display->isVisible() && !display->isEditable(), "hosted tabs show read-only project tempo");
        check(juce::approximatelyEqual(ui.getBpm(), 123.45) && display->getText() == "123.45 bpm",
              "fractional project tempo is displayed and retained");
        snapshot(ui, folder, "host-" + juce::String(i), 400, 560);
    }
    check(changes == 3, "host synchronization does not send standalone edit callbacks");
    ui.setBpm(320);
    check(ui.getBpm() == 320 && display->getText() == "320 bpm", "host tempo is not clamped to the wheel range");
    ui.setIsStandalone(true);
    ui.setBpm(120);
    ui.setContinuationMethod(YueyUI::ContinuationMethod::Audio);
    check(wheel->isVisible() && !wheel->isEnabled(), "audio continuation shows source-owned tempo");
    ui.setMidiSourceSelected(true);
    check(wheel->isEnabled(), "MIDI continuation restores editable tempo even with stored audio method");
    ui.onPlanningChanged = nullptr;
    ui.setMidiSourceSelected(false);
    ui.setContinuationMethod(YueyUI::ContinuationMethod::Score);
}

void snapshot(YueyUI& ui, const juce::File& folder, const juce::String& name, int width, int height)
{
    ui.setBounds(0, 0, width, height);
    ui.setVisible(true);
    ui.resized();
    juce::Image image(juce::Image::ARGB, width, height, true);
    {
        juce::Graphics graphics(image);
        graphics.fillAll(juce::Colour(0xff151515));  // the editor's model panel
        ui.paintEntireComponent(graphics, true);
    }
    const auto file = folder.getChildFile(name + ".png");
    file.deleteFile();
    juce::FileOutputStream out(file);
    juce::PNGImageFormat().writeImageToStream(image, out);
    std::cout << "wrote " << file.getFullPathName().toStdString() << "\n";
}

// The trained-style row: shared by the three sub-tabs, instrumental while it applies, and unable to
// apply to audio continuation, which the backend refuses a style for.
void loraCases(const juce::File& folder)
{
    YueyUI ui;
    ui.setIsStandalone(true);
    ui.setAudioSourceAvailability(true, true);
    ui.setCreatePrompt("koan_palette, dusty tape keys");
    ui.setCreateInstrumental(false);
    ui.setRemixInstrumental(false);
    int notified = 0;
    ui.onLoraChanged = [&] { ++notified; };
    // The dropdown lives in the scrolling content, so look for it below the top level.
    std::function<juce::Component*(juce::Component&)> findCombo = [&](juce::Component& parent) -> juce::Component*
    {
        for (auto* child : parent.getChildren())
        {
            if (child->getComponentID() == "yuey-lora-combo") return child;
            if (auto* found = findCombo(*child)) return found;
        }
        return nullptr;
    };
    auto* combo = findCombo(ui);
    check(combo != nullptr, "the lora dropdown exists");
    const auto comboShown = [&] { return combo != nullptr && combo->isVisible(); };

    ui.setUseLora(true);
    check(!ui.getUseLora() && !ui.loraApplies(), "use lora does not stick over an empty backend");
    check(!comboShown(), "no dropdown over an empty backend");
    snapshot(ui, folder, "lora-1-none", 400, 560);

    ui.setAvailableLoras({ "koan-v1-F32", "dusty-keys-F32" }, { "koan v1", "" });
    ui.setSelectedLora("dusty-keys-F32");
    ui.setUseLora(false);
    check(!comboShown(), "as in carey, the dropdown waits for use lora");
    snapshot(ui, folder, "lora-1b-listed-off", 400, 560);
    ui.setUseLora(true);
    check(comboShown(), "ticking use lora reveals the dropdown");
    check(ui.getUseLora() && ui.getSelectedLora() == "dusty-keys-F32", "a listed style can be chosen and turned on");
    check(ui.loraApplies(), "a style applies to create");
    check(!ui.getCreateInstrumental(), "the user's own instrumental choice is kept underneath the style");
    snapshot(ui, folder, "lora-2-create", 400, 600);

    // A style trained without the instrumental companion leaves the toggle
    // to the user; one trained on it (or listed without saying) locks it on.
    ui.setAvailableLoras({ "kev-F32", "kev-nocompanion-F32" }, { "kev", "kev-nocompanion" }, { true, false });
    ui.setSelectedLora("kev-nocompanion-F32");
    ui.setUseLora(true);
    check(ui.loraApplies() && !ui.loraForcesInstrumental(), "a style without the companion does not force instrumental");
    ui.setSelectedLora("kev-F32");
    ui.setUseLora(true);
    check(ui.loraForcesInstrumental(), "a style trained on the companion forces instrumental");
    ui.setAvailableLoras({ "kev-F32" }, { "kev" });
    check(ui.loraForcesInstrumental(), "a style listed without the flag forces instrumental");

    ui.setAvailableLoras({ "koan-v1-F32" }, { "koan v1" });
    check(ui.getSelectedLora() == "koan-v1-F32", "a style the backend dropped falls back to one it lists");
    check(ui.getUseLora(), "refreshing the list keeps use lora on");

    ui.setCurrentSubTab(YueyUI::SubTab::Continue);
    ui.setContinuationMethod(YueyUI::ContinuationMethod::Score);
    check(ui.loraApplies(), "a style applies to score continuation");
    ui.setContinuationMethod(YueyUI::ContinuationMethod::Audio);
    check(!ui.loraApplies() && ui.getUseLora(), "audio continuation cannot take a style, but the choice survives");
    check(!comboShown(), "audio continuation hides the dropdown");
    snapshot(ui, folder, "lora-3-continue-audio", 400, 600);
    ui.setMidiSourceSelected(true);
    check(ui.loraApplies(), "a midi continuation is a score continuation, so a style applies");
    ui.setMidiSourceSelected(false);
    ui.setContinuationMethod(YueyUI::ContinuationMethod::Score);

    ui.setLoraStrength(1.7);
    check(juce::approximatelyEqual(ui.getLoraStrength(), 1.0), "strength is held to 0-1");
    check(notified == 0, "setters do not report a user change");
    ui.setUseLora(false);
    check(!ui.loraApplies(), "turning use lora off removes the style");
}

void layoutCases(const juce::File& folder)
{
    YueyUI ui;
    ui.setIsStandalone(true);
    ui.setVisible(true);
    const int width = 650;
    int changes = 0;
    ui.onLayoutHeightChanged = [&]
    {
        ++changes;
        ui.setSize(width, ui.getPreferredHeight(width));
    };
    ui.setSize(width, ui.getPreferredHeight(width));
    juce::Viewport* viewport = nullptr;
    for (auto* child : ui.getChildren())
        if (auto* candidate = dynamic_cast<juce::Viewport*>(child)) viewport = candidate;
    check(viewport != nullptr, "Yuey viewport exists");
    if (viewport == nullptr) return;
    const auto fits = [&]
    {
        check(!viewport->getVerticalScrollBar().isVisible(), "wide preferred height fits every visible row");
        check(viewport->getViewPositionY() == 0, "fitting content starts at the prompt");
        check(viewport->getViewedComponent()->getWidth() == viewport->getWidth(),
              "fitting content uses full width without a scrollbar gutter");
    };
    ui.setCurrentSubTab(YueyUI::SubTab::Continue);
    ui.setRemixInstrumental(false);
    fits();
    snapshot(ui, folder, "wide-continue-score", width, ui.getHeight());
    ui.setRemixInstrumental(true);
    fits();
    ui.setContinuationMethod(YueyUI::ContinuationMethod::Audio);
    fits();
    ui.setMidiSourceSelected(true);
    fits();
    snapshot(ui, folder, "wide-continue-midi-empty", width, ui.getHeight());
    const int emptyHeight = ui.getHeight();
    ui.showMidiLoaded(YueyUI::MidiLane::Melody, juce::File("C:/Music/melody.alc"), "10 bars, 20s at 120 BPM");
    fits();
    check(ui.getHeight() > emptyHeight, "loading a MIDI summary grows the wide panel");
    ui.showMidiInvalid(YueyUI::MidiLane::Chords, juce::File("C:/Music/chords.mid"),
                       "this file has pitch bends, which can't be written into the score; remove them and export again");
    ui.setMidiNote("the melody and chords have different lengths; crop them to the same length in your DAW");
    fits();
    snapshot(ui, folder, "wide-continue-midi-error", width, ui.getHeight());
    check(changes > 5, "layout changes notify the editor as visible rows change");
    ui.onLayoutHeightChanged = nullptr;
    ui.setSize(400, 330);
    check(viewport->getVerticalScrollBar().isVisible(), "short compact panels retain scrolling when needed");
    viewport->setViewPosition(0, 100);
    ui.setSize(width, ui.getPreferredHeight(width));
    fits();
    // Yuey must leave the shared panel colour intact, including its viewport.
    juce::Image image(juce::Image::ARGB, width, ui.getHeight(), true);
    const juce::Colour panel(0xff151515);
    {
        juce::Graphics graphics(image);
        graphics.fillAll(panel);
        ui.paintEntireComponent(graphics, true);
    }
    check(image.getPixelAt(1, 1) == panel, "Yuey chrome preserves the shared grey background");
    check(image.getPixelAt(viewport->getX() + 1, viewport->getY() + 1) == panel,
          "Yuey viewport preserves the shared grey background");
    const auto file = folder.getChildFile("wide-panel-background.png");
    file.deleteFile();
    juce::FileOutputStream out(file);
    juce::PNGImageFormat().writeImageToStream(image, out);
}

// ACE Music is the same component under another model: every row yuey has except the ones only yuey
// can use, and a length choice wherever nothing we write holds the bar count.
void aceMusicCases(const juce::File& folder)
{
    YueyUI ui(YueyUI::Model::AceMusic), yuey;
    for (auto* each : { &ui, &yuey })
    {
        each->setIsStandalone(true);
        each->setAudioSourceAvailability(true, true);
        each->setCreatePrompt("late-night jazz trio");
        each->setCurrentSubTab(YueyUI::SubTab::Create);
        each->setGenerateButtonEnabled(true, true, true, false);
    }
    std::function<juce::Component*(juce::Component&, const juce::String&)> findText =
        [&](juce::Component& parent, const juce::String& text) -> juce::Component*
    {
        for (auto* child : parent.getChildren())
        {
            auto* button = dynamic_cast<juce::Button*>(child);
            auto* label = dynamic_cast<juce::Label*>(child);
            if (child->isVisible() && ((button && button->getButtonText() == text) || (label && label->getText() == text)))
                return child;
            if (auto* found = findText(*child, text)) return found;
        }
        return nullptr;
    };
    const auto shows = [&](const char* text) { return findText(ui, text) != nullptr; };
    const auto sameTop = [&](const char* text)
    {
        auto* a = findText(ui, text);
        auto* b = findText(yuey, text);
        return a && b && a->getX() == b->getX() && a->getY() == b->getY();
    };
    check(!shows("yuey (YuE2)"), "ACE Music's sub-tab names it, so it has no title");
    check(!shows("use lora") && !shows(juce::String::fromUTF8("advanced \xe2\x96\xb6").toRawUTF8()),
          "ACE Music has no styles or sampling rows");
    check(shows("create with ACE Music") && shows("let ACE Music plan") && shows("use seed"), "create names the model");
    check(!ui.createsNaturalLength() && !shows("choose bars"), "a score we write has a bar count");
    snapshot(ui, folder, "ace-1-create", 400, 560);
    ui.setKey("none");
    check(ui.createsNaturalLength() && shows("choose bars"), "with no key ACE Music may choose the length");
    check(shows("with no key and no plan, ACE Music writes freely from the prompt"), "the hint follows the key");
    snapshot(ui, folder, "ace-2-create-no-key", 400, 560);
    ui.setKey("C major");
    ui.setCreateLetYueyPlan(true);
    check(ui.createsNaturalLength(), "a planned song has a natural length");
    ui.setCreateLength(true, 16);
    check(!ui.createsNaturalLength(), "choosing bars holds a planned song to them");
    snapshot(ui, folder, "ace-3-create-plan", 400, 560);

    for (auto* each : { &ui, &yuey })
    {
        each->setBounds(0, 0, 400, 560);
        each->setCurrentSubTab(YueyUI::SubTab::Continue);
    }
    check(sameTop("source") && sameTop("recording") && sameTop("midi") && sameTop("continuation method")
          && sameTop("score continuation") && sameTop("audio continuation") && sameTop("continuation length"),
          "continue lays its source, method and length out where yuey does");
    snapshot(ui, folder, "ace-4-continue-score", 400, 560);
    auto* wheel = dynamic_cast<BpmControl*>(ui.findChildWithID("yuey-bpm-control"));
    ui.setContinuationMethod(YueyUI::ContinuationMethod::Audio);
    check(wheel && !wheel->isEnabled(), "a natural audio continuation follows the source's tempo");
    ui.setContinueLength(true, 64);
    ui.resized();
    // The popup layout test checks this row's words fit inside the real editor.
    snapshot(ui, folder, "ace-5b-compact-64-bars", 360, 330);
    ui.setSize(400, 560);
    ui.setContinueLength(true, 8);
    ui.resized();
    check(wheel && wheel->isEnabled(), "bars added to audio need a tempo to last");
    snapshot(ui, folder, "ace-5-continue-audio-bars", 400, 560);
    ui.setCurrentSubTab(YueyUI::SubTab::Remix);
    ui.setRemixInstrumental(false);
    check(!shows("transcription"), "ACE Music transcribes the whole score, so it offers no mode");
    ui.setMidiSourceSelected(true);
    ui.showMidiLoaded(YueyUI::MidiLane::Melody, juce::File("C:/Music/melody.alc"), "10 bars, 20s at 120 BPM");
    check(shows("remix from midi"), "midi is a source here as on the yuey tab");
    snapshot(ui, folder, "ace-6-remix-midi", 400, 560);
    ui.setSize(650, ui.getPreferredHeight(650));
    for (auto* child : ui.getChildren())
        if (auto* viewport = dynamic_cast<juce::Viewport*>(child))
            check(!viewport->getVerticalScrollBar().isVisible(), "the wide preferred height fits every row");
}
}  // namespace

int main(int argc, char** argv)
{
    juce::ScopedJuceInitialiser_GUI gui;
    const juce::File folder = argc > 1 ? juce::File(argv[1])
                                       : juce::File::getSpecialLocation(juce::File::tempDirectory).getChildFile("yuey-snapshots");
    folder.createDirectory();

    const int width = 400, height = 560;  // the compact editor's width; the tab scrolls past this
    YueyUI ui;
    ui.setIsStandalone(true);
    ui.setAudioSourceAvailability(true, true);
    ui.setRemixInstrumental(true);
    ui.setRemixPrompt("warm lofi piano, brushed drums");

    // Exercise the same file-drop callbacks used by OS drags, including .alc.
    YueyMidiSlot slot("melody");
    int drops = 0;
    slot.onFile = [&](const juce::File& file) { if (file.getFileName() == "test.ALC") ++drops; };
    check(slot.isInterestedInFileDrag({ "C:/Music/test.ALC" }), "slot accepts case-insensitive Live Clip extension");
    check(slot.isInterestedInFileDrag({ "C:/Music/test.mid" })
          && slot.isInterestedInFileDrag({ "C:/Music/test.midi" }), "standard MIDI drops remain accepted");
    check(!slot.isInterestedInFileDrag({ "C:/Music/test.wav" })
          && !slot.isInterestedInFileDrag({ "C:/Music/a.alc", "C:/Music/b.mid" }), "unsupported and multiple-file drops are refused");
    slot.filesDropped({ "C:/Music/test.ALC" }, 0, 0);
    slot.filesDropped({ "C:/Music/test.wav" }, 0, 0);
    check(drops == 1, "accepted Live Clip drop reaches the import callback exactly once");

    // The audio sources, which must look as they did before MIDI existed.
    ui.setCurrentSubTab(YueyUI::SubTab::Remix);
    snapshot(ui, folder, "1-remix-audio", width, height);
    ui.setCurrentSubTab(YueyUI::SubTab::Continue);
    snapshot(ui, folder, "2-continue-audio", width, height);

    // MIDI, remix: nothing loaded, then one file, then a file the importer refused plus a note.
    ui.setCurrentSubTab(YueyUI::SubTab::Remix);
    ui.setMidiSourceSelected(true);
    snapshot(ui, folder, "3-remix-midi-empty", width, height);

    ui.showMidiLoaded(YueyUI::MidiLane::Melody, juce::File("C:/Users/me/Music/melody_test_short.mid"), juce::String::fromUTF8("10 bars \xc2\xb7 20s at 120 BPM"));
    snapshot(ui, folder, "4-remix-midi-melody", width, height);

    ui.showMidiInvalid(YueyUI::MidiLane::Chords, juce::File("C:/Users/me/Music/pads_with_bends.mid"),
                       "this file has pitch bends, which can't be written into the score; remove them and export again");
    snapshot(ui, folder, "5-remix-midi-error", width, height);

    ui.showMidiLoaded(YueyUI::MidiLane::Chords, juce::File("C:/Users/me/Music/chords_test_short.mid"), juce::String::fromUTF8("8 bars \xc2\xb7 16s at 120 BPM"));
    ui.setMidiNote("the melody is 10 bars and the chords are 8. trim them to the same length in your DAW and export again");
    snapshot(ui, folder, "6-remix-midi-mismatch", width, height);

    // MIDI, continue: no method row, the length choice stays.
    ui.setMidiNote(juce::String());
    ui.showMidiLoaded(YueyUI::MidiLane::Chords, juce::File("C:/Users/me/Music/chords_test_short.mid"), juce::String::fromUTF8("10 bars \xc2\xb7 20s at 120 BPM"));
    ui.setCurrentSubTab(YueyUI::SubTab::Continue);
    snapshot(ui, folder, "7-continue-midi", width, height);

    // Back to an audio source: everything returns, and the midi files stay put underneath.
    ui.setMidiSourceSelected(false);
    snapshot(ui, folder, "8-continue-audio-again", width, height);
    ui.setCurrentSubTab(YueyUI::SubTab::Remix);
    ui.setMidiSourceSelected(true);
    ui.showMidiLoaded(YueyUI::MidiLane::Melody, juce::File("C:/Music/Instrument Melody.alc"),
                      juce::String::fromUTF8("10 bars \xc2\xb7 20s at 120 BPM"));
    snapshot(ui, folder, "alc-loaded", width, height);
    ui.setMidiSourceSelected(false);
    tempoCases(ui, folder);
    layoutCases(folder);
    loraCases(folder);
    diceCases();
    samplingCases(folder);
    aceMusicCases(folder);
    std::cout << checks << " UI checks, " << failures << " failed\n";
    return failures == 0 ? 0 : 1;
}
