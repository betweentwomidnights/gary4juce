// SPDX-FileCopyrightText: 2025-2026 Kevin Griffing
// SPDX-License-Identifier: AGPL-3.0-only

// Drives MRT2 through the real editor: the sub-tab, finding darius's models, and rendering a MIDI
// file. Needs a darius with an MRT2 model on port 8008, and uses its
// own storage. Usage: build.cmd editor_test OUTPUT_FOLDER [HOST]   (HOST is for a darius on another machine)

#define NOMINMAX
#define WIN32_LEAN_AND_MEAN
#include <windows.h>
#include "../../Source/PluginEditor.h"
#include "snapshot.h"

namespace
{
int checks = 0, failures = 0;
void check(bool ok, const juce::String& what)
{
    ++checks;
    if (!ok) { ++failures; std::cout << "FAIL: " << what << "\n"; }
}

// Runs the message loop until `done`, or for `seconds`.
bool pump(double seconds, const std::function<bool()>& done = [] { return false; })
{
    const auto deadline = GetTickCount64() + static_cast<ULONGLONG>(seconds * 1000);
    do
    {
        MSG message;
        while (PeekMessageW(&message, nullptr, 0, 0, PM_REMOVE))
        {
            TranslateMessage(&message);
            DispatchMessageW(&message);
        }
        if (done()) return true;
        Sleep(5);
    } while (GetTickCount64() < deadline);
    return false;
}

struct Host : juce::AudioPlayHead
{
    juce::Optional<PositionInfo> getPosition() const override
    {
        PositionInfo info;
        info.setBpm(84.0);
        info.setTimeSignature(TimeSignature { 4, 4 });
        return info;
    }
};

juce::File writeMidi(const juce::File& file)
{
    juce::MidiMessageSequence track;
    for (int bar = 0; bar < 4; ++bar)
        for (const int pitch : { 57, 60, 64, 67 })
        {
            track.addEvent(juce::MidiMessage::noteOn(1, pitch - (bar % 2) * 4, (juce::uint8) 100), bar * 384);
            track.addEvent(juce::MidiMessage::noteOff(1, pitch - (bar % 2) * 4), bar * 384 + 380);
        }
    juce::MidiFile midi;
    midi.setTicksPerQuarterNote(96);
    midi.addTrack(track);
    file.deleteFile();
    juce::FileOutputStream out(file);
    midi.writeTo(out);
    return file;
}

double seconds(const juce::File& wav)
{
    juce::AudioFormatManager formats;
    formats.registerBasicFormats();
    std::unique_ptr<juce::AudioFormatReader> reader(formats.createReaderFor(wav));
    return reader != nullptr ? reader->lengthInSamples / reader->sampleRate : 0.0;
}
}

struct DariusMrt2EditorTest
{
    using Editor = Gary4juceAudioProcessorEditor;
    static int run(const juce::File& folder, const juce::String& darius)
    {
        folder.createDirectory();
        Host host;
        Gary4juceAudioProcessor processor;
        processor.setPlayHead(&host);
        processor.setUsingLocalhost(true);
        processor.prepareToPlay(48000.0, 512);
        juce::AudioBuffer<float> audio(2, 512);
        audio.clear();
        juce::MidiBuffer events;
        juce::String saved;
        processor.processBlock(audio, events);
        {
            Editor editor(processor);
            processor.setLocalHost(darius);
            check(editor.getGaryDataDirectory().isAChildOf(folder.getParentDirectory()), "the test has its own storage");
            if (failures > 0) return 1;
            for (const auto tab : { Editor::DariusSubTab::MRT3, Editor::DariusSubTab::MRT1, Editor::DariusSubTab::MRT2 })
            {
                editor.switchToTab(Editor::ModelTab::Darius);
                editor.switchDariusSubTab(tab);
                check(editor.dariusMrt3UI->isVisible() == (tab == Editor::DariusSubTab::MRT3)
                      && editor.dariusMrt2UI->isVisible() == (tab == Editor::DariusSubTab::MRT2)
                      && editor.dariusUI->isVisible() == (tab == Editor::DariusSubTab::MRT1), "one sub-tab shows at a time");
            }
            check(pump(15, [&] { return editor.dariusMrt2Models == Editor::DariusMrt2Models::Ready; }), "it finds darius's MRT2 models");
            check(saveSnapshot(editor, folder.getChildFile("editor-ready.png"), editor.getWidth(), editor.getHeight()), "it draws");

            const auto output = editor.getGaryOutputFile();
            const auto render = [&](const juce::String& operation)
            {
                output.deleteFile();
                editor.onClickDariusMrt2Generate();
                check(editor.dariusRendering && editor.isGenerating && !editor.dariusMrt2UI->canGenerate(), operation + ": one render at a time");
                int progress = 0;
                check(pump(50, [&] { progress = juce::jmax(progress, editor.targetProgress); return !editor.dariusRendering; }), operation + " finishes");
                check(!editor.isGenerating && output.existsAsFile(), operation + " is the new output");
                std::cout << operation << ": " << seconds(output) << " s, progress seen " << progress << "%\n";
            };
            editor.dariusMrt2UI->restoreState(R"({"styles":[{"text":"neo-soul band with Rhodes, bass and drums","weight":1.0}],"model":"mrt2-small","seed":"3","useSeed":true})");
            editor.dariusMrt2UI->loadMidi(DariusMrt2UI::Lane::Chords, writeMidi(folder.getChildFile("chords.mid")));
            check(editor.dariusMrt2UI->canGenerate(), "and is ready with the host's tempo and some midi");
            render("generation");
            check(std::abs(seconds(output) - 16 * 60.0 / 84) < 0.001, "it lasts as long as the midi");
            output.copyFileTo(folder.getChildFile("editor-generation.wav"));

            // Style lanes, in the panel SA3 uses.
            {
                auto& styles = editor.dariusMrt2UI->getStyles();
                const auto compact = editor.getWidth();
                check(!editor.lanePanelShown() && !editor.dariusLaneEditor->isVisible(), "the lanes start closed");
                styles.setState(juce::JSON::parse(R"([{"text":"Rhodes electric piano playing long sustained chords","weight":1.0},{"text":"disco funk","weight":0.5}])"));
                styles.setAutomationOpen(true);
                styles.onAutomationToggled();
                check(editor.dariusLanePanelShown() && editor.dariusLaneEditor->isVisible() && !editor.sa3LaneEditor->isVisible()
                      && editor.getWidth() == compact + 480 && editor.dariusLaneEditor->getX() >= compact, "they open beside the plugin");
                auto& lanes = styles.getLanes().lanes;
                lanes[0].points = { { 0.f, 1.f }, { 0.5f, 1.f }, { 0.5f, 0.f }, { 1.f, 0.f } };
                lanes[1].points = { { 0.f, 0.f }, { 0.5f, 0.f }, { 1.f, 1.f } };
                styles.lanesEdited();
                pump(0.2);
                check(saveSnapshot(editor, folder.getChildFile("editor-lanes.png"), editor.getWidth(), editor.getHeight()), "they draw");

                // A real click on the second curve: a point at the pointer.
                auto& laneEditor = *editor.dariusLaneEditor;
                const auto before = lanes[1].points.size();
                const juce::Point<float> at(laneEditor.getWidth() * 0.5f, laneEditor.getHeight() * 0.8f);
                const auto source = juce::Desktop::getInstance().getMainMouseSource();
                const auto now = juce::Time::getCurrentTime();
                const juce::MouseEvent click(source, at, juce::ModifierKeys::leftButtonModifier, 1.f, 0.f, 0.f, 0.f, 0.f,
                                             &laneEditor, &laneEditor, now, at, now, 1, false);
                laneEditor.mouseDown(click);
                laneEditor.mouseUp(click);
                check(lanes[1].points.size() == before + 1, "clicking a curve adds a point");
                check(std::all_of(lanes[1].points.begin(), lanes[1].points.end(), [](const auto& p) { return p.amount >= 0.f && p.amount <= 1.f; }),
                      "within a style's range");

                check(editor.dariusMrt2UI->makeRequest()["styles"][0]["weight"].isArray(), "the request has the curves");
                render("lanes");
                output.copyFileTo(folder.getChildFile("editor-lanes.wav"));

                editor.switchDariusSubTab(Editor::DariusSubTab::MRT3);
                check(!editor.lanePanelShown() && editor.getWidth() == compact, "the panel stays with MRT2");
                editor.switchDariusSubTab(Editor::DariusSubTab::MRT2);
                check(editor.dariusLaneEditor->isVisible() && editor.getWidth() == compact + 480, "and comes back with it");
                editor.switchToTab(Editor::ModelTab::Jerry);
                check(!editor.lanePanelShown() && !editor.dariusLaneEditor->isVisible(), "other tabs don't show it");
                editor.switchToTab(Editor::ModelTab::Darius);
                editor.setEditorLayoutMode(Editor::EditorLayoutMode::Wide);
                check(saveSnapshot(editor, folder.getChildFile("editor-lanes-wide.png"), editor.getWidth(), editor.getHeight()), "wide draws too");
                editor.setEditorLayoutMode(Editor::EditorLayoutMode::Compact);
                styles.setAutomationOpen(false);
                styles.onAutomationToggled();
                check(editor.getWidth() == compact, "closing gives the room back");
            }

            // From the audio it just made, when this darius has the audio tools.
            auto& ui = *editor.dariusMrt2UI;
            const auto midiState = ui.serializeState();
            const auto from = [&](const char* source)
            {
                auto state = juce::JSON::parse(midiState);
                state.getDynamicObject()->setProperty("source", source);
                ui.restoreState(juce::JSON::toString(state));
            };
            from("recording");
            check(!ui.canGenerate(), "there's no recording to use");
            from("output");
            if (ui.canGenerate())
            {
                const auto length = seconds(output);
                const auto made = output.getSiblingFile("made.wav");
                output.copyFileTo(made);
                editor.onClickDariusMrt2Generate();
                check(pump(80, [&] { return !editor.dariusRendering; }), "generation from the output finishes");
                check(!editor.isGenerating && std::abs(seconds(output) - length) < 0.001, "and is as long as the output was");
                check(!output.hasIdenticalContentTo(made), "with new audio");
                check(editor.dariusHeard->notes["chords"].size() > 0 && editor.dariusHeard->key.contains(output.getFullPathName()),
                      "darius's notes are kept for the next try");
                std::cout << "from the output: " << editor.dariusHeard->notes["melody"].size() << " melody and "
                          << editor.dariusHeard->notes["chords"].size() << " chord notes\n";

                // The same audio again: another seed doesn't wait for the notes.
                made.copyFileTo(output);
                const auto version = output.getLastModificationTime();
                editor.dariusHeard->key = output.getFullPathName() + "|" + juce::String(version.toMilliseconds()) + "|"
                    + juce::String(output.getSize()) + "|" + juce::String(84.0, 6) + "|" + juce::String(editor.dariusMaxSeconds);
                editor.dariusHeard->notes = juce::JSON::parse(R"({"seconds":3.0,"melody":[{"beat":0,"beats":4,"pitch":60}],"chords":[]})");
                editor.onClickDariusMrt2Generate();
                check(pump(50, [&] { return !editor.dariusRendering; }) && std::abs(seconds(output) - 3.0) < 0.001, "notes it already has are used");
            }
            else
                std::cout << "this darius has no audio tools: skipped\n";
            ui.restoreState(midiState);

            // The tab and its settings survive the editor closing.
            saved = editor.dariusMrt2UI->serializeState();
            editor.persistEditorState();
        }
        pump(0.2);
        {
            Editor again(processor);
            check(again.dariusSubTab == Editor::DariusSubTab::MRT2 && again.dariusMrt2UI->isVisible(), "the sub-tab comes back");
            check(again.dariusMrt2UI->serializeState() == saved, "with its midi and settings");
            processor.setUsingLocalhost(false);
            again.isUsingLocalhost = false;
            again.updateDariusMrt2Status();
            check(!again.dariusMrt2UI->canGenerate(), "the remote backend can't run it");
        }
        pump(0.2);
        processor.releaseResources();
        processor.setPlayHead(nullptr);
        std::cout << checks - failures << " of " << checks << " checks passed\n";
        return failures == 0 ? 0 : 1;
    }
};

int main(int argc, char** argv)
{
    // Without its own folder this would run against the user's data.
    if (argc < 2 || juce::String(argv[1]).trim().isEmpty() || GetEnvironmentVariableA("GARY4JUCE_STORAGE_TEST_DIRECTORY", nullptr, 0) == 0)
        return 2;
    juce::ScopedJuceInitialiser_GUI gui;
    return DariusMrt2EditorTest::run(juce::File::getCurrentWorkingDirectory().getChildFile(argv[1]), argc > 2 ? argv[2] : "");
}
