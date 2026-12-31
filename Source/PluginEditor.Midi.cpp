// SPDX-FileCopyrightText: 2025-2026 Kevin Griffing
// SPDX-License-Identifier: AGPL-3.0-only

// The "midi" handles: dettato's transcription of the output, the recording buffer or a stem, and the
// lanes of the score an output was rendered from.

#include "PluginProcessor.h"
#include "PluginEditor.h"
#include "Components/Midi/DettatoSettings.h"
#include "Components/Midi/MidiPartsPanel.h"
#include "Components/Stems/StemsDialog.h"
#include "Dettato/DettatoRuntime.h"
#include "Dettato/MidiTempo.h"
#include "Stems/StemsRuntime.h"

namespace
{
constexpr double kNoProjectBpm = 120.0;
constexpr auto kSetupTip = "click to install dettato and get midi from any audio (also in gary settings > midi transcription...)";
}

dettato::DettatoService& Gary4juceAudioProcessorEditor::getDettatoService()
{
    if (dettatoService == nullptr)
        dettatoService = std::make_shared<dettato::DettatoService>(activeGaryDataDirectory);
    return *dettatoService;
}

void Gary4juceAudioProcessorEditor::showDettatoSettings()
{
    if (!ensureGaryDataDirectoryAvailable(true))
        return;

    getDettatoService();
    juce::DialogWindow::LaunchOptions options;
    options.content.setOwned(new DettatoSettings(dettatoService, getUpdatePreferences()));
    options.dialogTitle = "gary settings > midi transcription";
    options.dialogBackgroundColour = juce::Colour(0x1e, 0x1e, 0x1e);
    options.escapeKeyTriggersCloseButton = true;
    options.useNativeTitleBar = true;
    options.resizable = false;
    trackEditorModalWindow(options.launchAsync());
}

double Gary4juceAudioProcessorEditor::midiProjectTempo() const
{
    const double bpm = audioProcessor.getCurrentBPM();
    return bpm > 0.0 ? bpm : kNoProjectBpm;
}

// The standalone app has no project to follow. An output was mostly asked for at some tempo, and the notes
// say whether it came out that way. A recording has only its notes.
MidiPartsPanel::Tempo Gary4juceAudioProcessorEditor::midiTempoWithoutProject(
    MidiSource source, const std::vector<midi_parts::Part>& parts) const
{
    const bool ofOutput = source == MidiSource::Output
        || (source == MidiSource::Stem && !stemsPanelFromRecordingBuffer);
    const double heard = midi_parts::tempoOf(parts);
    const double requested = ofOutput ? midi_parts::requestedTempo(loadOutputGenerationMetadata()) : 0.0;
    const double bpm = midi_parts::chooseTempo(heard, requested, currentStandaloneBpm);
    return { bpm, requested > 0.0 && bpm == requested ? "what this output was made at"
                : heard > 0.0 ? "heard in the notes" : "too few notes to tell" };
}

bool Gary4juceAudioProcessorEditor::outputHasScoreMidi() const
{
    return hasOutputAudio && hasYueyScore() && !yueyScore.midi.empty();
}

// remix and continue start from SheetSage2's transcription. create writes its own score.
juce::String Gary4juceAudioProcessorEditor::scoreMidiSource() const
{
    return yueyScore.sourceOp == "generate" ? yueyScore.modelName() + "'s score" : juce::String("sheetsage2");
}

// The output's handle is there when a score came with it, as it always was, and otherwise wherever
// dettato can run. Until dettato is installed it is dimmed and a click opens its settings.
void Gary4juceAudioProcessorEditor::updateMidiButtonState()
{
    auto& service = getDettatoService();
    const bool available = service.isAvailableForPlatform();
    const bool installed = available && service.isInstalled();
    const bool haveScore = outputHasScoreMidi();

    const auto apply = [this](juce::DrawableButton& handle, bool visible, bool enabled, bool needsSetup,
                              bool menu, const juce::String& tip)
    {
        auto& properties = handle.getProperties();
        if (handle.isVisible() == visible && handle.isEnabled() == enabled && handle.getTooltip() == tip
            && (bool) properties["needsSetup"] == needsSetup && (bool) properties["menu"] == menu)
            return;
        handle.setVisible(visible);
        handle.setEnabled(enabled);
        handle.setTooltip(tip);
        properties.set("needsSetup", needsSetup);   // drawn dimmed, see paint()
        properties.set("menu", menu);               // drawn with an arrow
        repaint(handle.getBounds());
    };

    const juce::String busy = "wait for the current generation to finish";
    if (haveScore)
        apply(yueyMidiButton, true, true, false, installed,
              installed ? "click to choose " + scoreMidiSource() + " or dettato. drag to take "
                              + scoreMidiSource() + " straight to your daw"
                        : "drag the midi " + yueyScore.modelName() + " rendered into your daw");
    else
        apply(yueyMidiButton, available && hasOutputAudio && outputAudioFile.existsAsFile(),
              !installed || !isGenerating, !installed, false,
              !installed ? juce::String(kSetupTip) : isGenerating ? busy : juce::String("get this output's notes as midi"));
    yueyMidiButton.setMouseCursor(haveScore ? juce::MouseCursor::DraggingHandCursor : juce::MouseCursor::NormalCursor);
    apply(midiInputButton, available && hasSavedRecordingBuffer(), !installed || !isGenerating, !installed, false,
          !installed ? juce::String(kSetupTip) : isGenerating ? busy
                                                 : juce::String("get the saved recording buffer's notes as midi"));

    // Notes of audio that is no longer there would line up with nothing.
    if (midiPanel != nullptr && midiPanelSource != MidiSource::Stem
        && (midiPanelAudioKey != dettato::DettatoService::keyFor(midiAudioFile(midiPanelSource),
                                                                 dettato::Listen::Everything)
            || (midiPanelShowsScore && !haveScore)))
        closeMidiPanel();
}

juce::File Gary4juceAudioProcessorEditor::midiAudioFile(MidiSource source) const
{
    return source == MidiSource::Recording ? getGaryBufferFile() : outputAudioFile;
}

void Gary4juceAudioProcessorEditor::midiHandleClicked(bool fromRecordingBuffer)
{
    const auto source = fromRecordingBuffer ? MidiSource::Recording : MidiSource::Output;
    auto& handle = fromRecordingBuffer ? midiInputButton : yueyMidiButton;
    const bool installed = getDettatoService().isInstalled();

    // A second click on the handle puts its panel away.
    if (midiPanel != nullptr && midiPanelSource == source)
        return closeMidiPanel();

    if (!fromRecordingBuffer && outputHasScoreMidi())
    {
        if (!installed)
            return showStatusMessage("drag midi into your daw to drop every lane", 3000);

        juce::PopupMenu menu;
        menu.setLookAndFeel(&CustomLookAndFeel::popupLookAndFeel());
        menu.addItem(1, scoreMidiSource());
        menu.addItem(2, "dettato", !isGenerating);
        juce::Component::SafePointer<Gary4juceAudioProcessorEditor> safeThis(this);
        menu.showMenuAsync(juce::PopupMenu::Options().withTargetComponent(&handle).withMinimumWidth(130),
                           [safeThis](int choice)
        {
            if (safeThis == nullptr || choice == 0)
                return;
            if (choice == 1)
                safeThis->showScoreMidi();
            else
                safeThis->transcribeToMidi(MidiSource::Output, safeThis->outputAudioFile, dettato::Listen::Everything,
                                           {}, &safeThis->yueyMidiButton);
        });
        return;
    }
    if (!installed)
        return showDettatoSettings();
    transcribeToMidi(source, midiAudioFile(source), dettato::Listen::Everything, {}, &handle);
}

MidiPartsPanel::Host Gary4juceAudioProcessorEditor::midiPanelHost(MidiSource source, const juce::String& key)
{
    juce::Component::SafePointer<Gary4juceAudioProcessorEditor> safeThis(this);
    MidiPartsPanel::Host host;
    host.drag = [this](const std::vector<midi_parts::Part>& parts, double seconds, double bpm, juce::Component* from)
    {
        dragMidiParts(parts, seconds, bpm, from);
    };
    host.projectTempo = [this] { return midiProjectTempo(); };
    if (juce::JUCEApplicationBase::isStandaloneApp())
    {
        host.suggestTempo = [this, source, key](const std::vector<midi_parts::Part>& parts)
        {
            const auto chosen = midiTempos.find(key);
            return chosen != midiTempos.end() ? MidiPartsPanel::Tempo { chosen->second, {} }
                                              : midiTempoWithoutProject(source, parts);
        };
        host.tempoChosen = [this, key](double bpm) { midiTempos[key] = bpm; };
    }
    host.close = [safeThis]
    {
        if (safeThis != nullptr)
            safeThis->closeMidiPanel();
    };
    return host;
}

void Gary4juceAudioProcessorEditor::showScoreMidi()
{
    if (!outputHasScoreMidi())
        return;
    std::vector<midi_parts::Part> parts;
    for (const auto& [name, bytes] : yueyDragLanes())
        parts.push_back(midi_parts::readFile(name, bytes));
    const double seconds = currentAudioSampleRate > 0.0
        ? (double) outputAudioBuffer.getNumSamples() / currentAudioSampleRate : 0.0;
    openMidiPanel(std::make_unique<MidiPartsPanel>(scoreMidiSource() + " midi", std::move(parts), seconds,
                      "the melody and chords of the score this was rendered from, on its grid.",
                      midiPanelHost(MidiSource::Output, {})),
                  MidiSource::Output, &yueyMidiButton);
    midiPanelShowsScore = true;
}

void Gary4juceAudioProcessorEditor::transcribeToMidi(MidiSource source, const juce::File& audio, dettato::Listen listen,
                                                     const juce::String& stemName, juce::Component* handle)
{
    auto& service = getDettatoService();
    closeMidiPanel();
    const auto key = dettato::DettatoService::keyFor(audio, listen);
    if (service.find(key) == nullptr)
    {
        if (isGenerating)
            return showStatusMessage("wait for the current generation to finish", 2500);
        if (stemsService != nullptr && stemsService->getJob().running)
            return showStatusMessage("wait for the stem separator to finish", 2500);
        if (!audio.existsAsFile())
            return showStatusMessage("no audio to transcribe", 2500);
        if (!ensureGaryDataDirectoryAvailable(true))
            return;
        if (!service.startTranscription(audio, listen, stemName,
                                        getUpdatePreferences().getBoolValue(DettatoSettings::kUseGpuPreference, true)))
            return showStatusMessage("dettato is still finishing its last job. try again in a moment", 3000);
    }
    const auto title = source == MidiSource::Recording ? juce::String("recording")
                     : source == MidiSource::Output ? juce::String("output") : stemName;
    openMidiPanel(std::make_unique<MidiPartsPanel>(title + " midi", dettatoService, key,
                                                   midiPanelHost(source, key)),
                  source, handle);
}

void Gary4juceAudioProcessorEditor::openMidiPanel(std::unique_ptr<MidiPartsPanel> panel, MidiSource source,
                                                  juce::Component* handle)
{
    closeMidiPanel();
    midiPanel = std::move(panel);
    midiPanelSource = source;
    midiPanelShowsScore = false;
    midiPanelHandle = handle;
    midiPanelAudioKey = source == MidiSource::Stem ? juce::String()
        : dettato::DettatoService::keyFor(midiAudioFile(source), dettato::Listen::Everything);
    midiPanel->onHeightChanged = [this] { positionMidiPanel(); };
    midiPanel->setAlwaysOnTop(true);
    addAndMakeVisible(*midiPanel);
    positionMidiPanel();
    midiPanel->toFront(true);
}

// Under its handle, or over it when there is no room below, and always inside the window.
void Gary4juceAudioProcessorEditor::positionMidiPanel()
{
    if (midiPanel == nullptr)
        return;
    const auto window = getLocalBounds().reduced(6);
    const int width = MidiPartsPanel::kWidth, height = juce::jmin(midiPanel->preferredHeight(), window.getHeight());
    auto place = midiPanel->getPosition();
    if (midiPanelHandle != nullptr && isParentOf(midiPanelHandle))
    {
        const auto handle = getLocalArea(midiPanelHandle, midiPanelHandle->getLocalBounds());
        const bool below = handle.getBottom() + 4 + height <= window.getBottom();
        place = { handle.getX(), below ? handle.getBottom() + 4 : handle.getY() - 4 - height };
    }
    midiPanel->setBounds(juce::Rectangle<int>(place.x, place.y, width, height).constrainedWithin(window));
}

void Gary4juceAudioProcessorEditor::closeMidiPanel()
{
    midiPanel.reset();   // a transcription it was waiting for is cancelled
    midiPanelHandle = nullptr;
}

// --- a stem's midi, from the stems panel ---------------------------------------------------------

StemsDialog::MidiState Gary4juceAudioProcessorEditor::stemMidiState()
{
    auto& service = getDettatoService();
    const bool installed = service.isInstalled();
    return { service.isAvailableForPlatform(), !installed || !isGenerating,
             installed ? juce::String() : juce::String(kSetupTip) };
}

void Gary4juceAudioProcessorEditor::stemMidiClicked(const juce::File& stem, const juce::String& model,
                                                    const juce::String& name, juce::Component* handle)
{
    if (!getDettatoService().isInstalled())
        return showDettatoSettings();
    if (midiPanel != nullptr && midiPanelSource == MidiSource::Stem && midiPanelHandle == handle)
        return closeMidiPanel();
    transcribeToMidi(MidiSource::Stem, stem, dettato::listenForStem(model, name), name, handle);
}

// --- drag midi into the DAW ----------------------------------------------------------------------

void Gary4juceAudioProcessorEditor::dragMidiParts(const std::vector<midi_parts::Part>& parts, double seconds,
                                                  double bpm, juce::Component* from)
{
    const bool score = midiPanelShowsScore;
    std::vector<std::pair<juce::String, juce::MemoryBlock>> files;
    for (const auto& part : parts)
        files.emplace_back(score ? (yueyScore.aceMusic ? "acemusic_" : "yuey_") + part.name
                                 : "gary4juce_" + part.name.replaceCharacter(' ', '_'),
                           part.file.isEmpty() ? midi_parts::writeFile(part, bpm, seconds, parts.size() > 1)
                                               : part.file);
    dragMidiFiles(files, from);
}

bool Gary4juceAudioProcessorEditor::dragMidiFiles(
    const std::vector<std::pair<juce::String, juce::MemoryBlock>>& contents, juce::Component* from)
{
    if (!ensureGaryDataDirectoryAvailable())
        return false;
    auto directory = getGaryDraggedMidiDirectory();
    if (!directory.createDirectory().wasOk())
    {
        showStatusMessage("midi drag failed - could not create folder", 3000);
        return false;
    }

    // A fresh name per drag: the DAW may keep the files, and a part's name on its
    // own would collide with every previous one. Two parts can share a name too.
    const auto stamp = juce::String(juce::Time::getCurrentTime().toMilliseconds());
    juce::StringArray files;
    const auto discard = [&files]
    {
        for (const auto& written : files)
            juce::File(written).deleteFile();
    };
    for (const auto& [name, bytes] : contents)
    {
        const auto base = juce::File::createLegalFileName(name) + "_" + stamp;
        auto file = directory.getChildFile(base + ".mid");
        for (int copy = 2; files.contains(file.getFullPathName()); ++copy)
            file = directory.getChildFile(base + "_" + juce::String(copy) + ".mid");
        if (!writeDataToFileSafely(file, bytes.getData(), bytes.getSize())
            || !file.existsAsFile() || file.getSize() <= 0)
        {
            discard();
            showStatusMessage("midi drag failed - could not write the file", 3000);
            return false;
        }
        files.add(file.getFullPathName());
    }

    juce::Component::SafePointer<Gary4juceAudioProcessorEditor> safeThis = this;
    const int count = files.size();
    const bool started = juce::DragAndDropContainer::performExternalDragDropOfFiles(
        files, true, from,
        [safeThis, count]()
        {
            juce::MessageManager::callAsync([safeThis, count]()
            {
                if (auto* editor = safeThis.getComponent())
                    editor->showStatusMessage(
                        count == 1 ? juce::String("midi dragged!")
                                   : juce::String(count) + " midi files dragged!", 2500);
            });
        });
    if (!started)
    {
        discard();
        showStatusMessage("midi drag failed - try again", 2500);
    }
    return started;
}
