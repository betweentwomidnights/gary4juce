// SPDX-License-Identifier: AGPL-3.0-only
// Audio to MIDI: the files that are dragged out, dettato's installer and transcriptions, and the "midi"
// handles in the editor. Isolated storage only. See build-midi-parts-test.cmd.
#define NOMINMAX
#define WIN32_LEAN_AND_MEAN
#include <windows.h>
#include <JuceHeader.h>
#include "../../Source/PluginEditor.h"
#include "../../Source/Components/Midi/DettatoSettings.h"
#include "../../Source/Dettato/MidiTempo.h"
#include "../../Source/Stems/StemsRuntime.h"
#include <iostream>

namespace {
int checks = 0, failures = 0;
bool check(bool ok, const juce::String& message)
{
    ++checks;
    if (!ok) { ++failures; std::cout << "FAIL: " << message << std::endl; }
    return ok;
}
void snapshot(juce::Component& component, const juce::File& file)
{
    juce::Image image(juce::Image::ARGB, component.getWidth(), component.getHeight(), true, juce::SoftwareImageType());
    { juce::Graphics g(image); component.paintEntireComponent(g, true); }
    file.deleteFile();
    juce::FileOutputStream stream(file);
    juce::PNGImageFormat().writeImageToStream(image, stream);
}
void dispatch(int ms = 30)
{
    const auto deadline = GetTickCount64() + (ULONGLONG) ms;
    do
    {
        MSG message;
        while (PeekMessageW(&message, nullptr, 0, 0, PM_REMOVE)) { TranslateMessage(&message); DispatchMessageW(&message); }
        Sleep(1);
    } while (GetTickCount64() < deadline);
}
template <typename Service> auto finish(Service& service)
{
    const auto start = GetTickCount64();
    while (service.getJob().running && GetTickCount64() - start < 180000) Sleep(10);
    return service.getJob();
}
int count(const dettato::Transcription& t, bool drums)
{
    int n = 0;
    for (const auto& part : t.parts) if (part.isDrum == drums) n += (int) part.notes.size();
    return n;
}
bool writeWav(const juce::File& file, const juce::AudioBuffer<float>& audio, double rate)
{
    file.deleteFile();
    juce::WavAudioFormat wav;
    auto stream = std::make_unique<juce::FileOutputStream>(file);
    std::unique_ptr<juce::AudioFormatWriter> writer(wav.createWriterFor(stream.get(), rate, (unsigned) audio.getNumChannels(), 24, {}, 0));
    if (writer == nullptr) return false;
    stream.release();
    return writer->writeFromAudioSampleBuffer(audio, 0, audio.getNumSamples());
}
}

struct MidiPartsTest
{
    static void files();
    static void tempo();
    static void service(const juce::File& root, const juce::File& packages, const juce::File& song);
    static void show(const juce::File& song);
    static void editor(const juce::File& root, const juce::File& song, const juce::File& stemsModels);
};

void MidiPartsTest::files()
{
    midi_parts::Part part { "electric bass", false,
        { { 0.5, 1.0, 40, 90 }, { 1.0, 1.7, 43, 80 }, { 1.5, 2.0, 43, 70 }, { 1.5, 1.9, 43, 60 }, { 2.25, 2.25, 45, 0 } }, {} };
    for (const double bpm : { 90.0, 120.0, 173.5 })
    {
        const auto bytes = midi_parts::writeFile(part, bpm, 4.0);
        juce::MemoryInputStream in(bytes, false);
        juce::MidiFile file;
        check(file.readFrom(in) && file.getNumTracks() == 1 && file.getTimeFormat() == 960, "one track of 960 ticks");
        const auto& track = *file.getTrack(0);
        double tempo = 0.0;
        for (const auto* e : track) if (e->message.isTempoMetaEvent()) tempo = 60.0 / e->message.getTempoSecondsPerQuarterNote();
        check(std::abs(tempo - bpm) < 0.01, "the project's tempo");
        check(std::abs(track.getEndTime() - 4.0 * 960.0 * bpm / 60.0) <= 1.0, "the clip is as long as the audio");
        const auto back = midi_parts::readFile("back", bytes);
        check(back.notes.size() == 4, "a note doubled at the same instant is written once: " + juce::String((int) back.notes.size()));
        if (back.notes.size() == 4)
        {
            check(std::abs(back.notes[0].onset - 0.5) < 0.002 && std::abs(back.notes[0].offset - 1.0) < 0.002
                  && back.notes[0].pitch == 40 && back.notes[0].velocity == 90, "notes stay where they were played");
            check(std::abs(back.notes[1].offset - 1.5) < 0.002, "a held key comes up before it is struck again");
            check(back.notes[3].offset > back.notes[3].onset && back.notes[3].velocity == 1, "no silent or empty notes");
        }
        check(juce::MemoryBlock(back.file) == bytes, "a file read as a part is dragged as it was");

        // Dropped along with others: the notes in a second track, after one with only the tempo.
        const auto apart = midi_parts::writeFile(part, bpm, 4.0, true);
        check(static_cast<const char*>(apart.getData())[9] == 1, "a type 1 file");
        juce::MemoryInputStream apartIn(apart, false);
        juce::MidiFile two;
        check(two.readFrom(apartIn) && two.getNumTracks() == 2, "the tempo and the notes in tracks of their own");
        if (two.getNumTracks() == 2)
        {
            int tempos[2] = {}, notes[2] = {};
            juce::String names[2];
            for (int t = 0; t < 2; ++t)
                for (const auto* e : *two.getTrack(t))
                {
                    tempos[t] += e->message.isTempoMetaEvent();
                    notes[t] += e->message.isNoteOn();
                    if (e->message.isTrackNameEvent()) names[t] = e->message.getTextFromTextMetaEvent();
                }
            check(tempos[0] == 1 && notes[0] == 0 && tempos[1] == 0 && notes[1] == 4, "nothing written twice");
            check(names[0] == part.name && names[1] == part.name, "both named after the part, as a DAW may use either");
            check(two.getTrack(1)->getEndTime() == track.getEndTime(), "as long as the audio too");
        }
        const auto same = midi_parts::readFile("back", apart);
        bool equal = same.notes.size() == back.notes.size();
        for (size_t i = 0; equal && i < same.notes.size(); ++i)
            equal = same.notes[i].pitch == back.notes[i].pitch && same.notes[i].velocity == back.notes[i].velocity
                 && std::abs(same.notes[i].onset - back.notes[i].onset) < 1e-6
                 && std::abs(same.notes[i].offset - back.notes[i].offset) < 1e-6;
        check(equal, "the same notes at the same times");
    }
    part.isDrum = true;
    juce::MidiFile drums;
    const auto bytes = midi_parts::writeFile(part, 120.0, 4.0);
    juce::MemoryInputStream in(bytes, false);
    drums.readFrom(in);
    bool ten = true;
    for (const auto* e : *drums.getTrack(0)) if (e->message.isNoteOnOrOff()) ten &= e->message.getChannel() == 10;
    check(ten, "drums are on channel 10");
    check(midi_parts::readFile("x", juce::MemoryBlock("nonsense", 8)).notes.empty(), "a damaged file has no notes");
    using dettato::Listen;
    check(dettato::listenForStem("htdemucs", "bass") == Listen::BassLine
          && dettato::listenForStem("htdemucs", "drums") == Listen::Drums
          && dettato::listenForStem("mdx23c_drumsep", "kick") == Listen::Drums
          && dettato::listenForStem("htdemucs", "vocals") == Listen::OneInstrument
          && dettato::listenForStem("htdemucs", "other") == Listen::Pitched
          && dettato::listenForStem("mel_band_roformer_kim", "instrumental") == Listen::Everything, "what each stem is");
}

void MidiPartsTest::tempo()
{
    using namespace midi_parts;
    juce::Random random(7);
    const auto played = [&random](double bpm, int beats, double start, bool withDrums)
    {
        const auto at = [&](double beat) { return start + beat * 60.0 / bpm + (random.nextDouble() - 0.5) * 0.016; };
        Part bass { "electric bass", false, {}, {} }, drums { "drums", true, {}, {} };
        for (int beat = 0; beat < beats; ++beat)
        {
            for (const double half : { 0.0, 0.5 })
            {
                if (half == 0.0 || random.nextInt(3) > 0)
                    bass.notes.push_back({ at(beat + half), at(beat + half + 0.4), 36 + random.nextInt(12), 90 });
                drums.notes.push_back({ at(beat + half), at(beat + half) + 0.1, 42, 80 });
            }
            drums.notes.push_back({ at(beat), at(beat) + 0.1, beat % 2 == 0 ? 36 : 38, 100 });
        }
        return withDrums ? std::vector<Part> { bass, drums } : std::vector<Part> { bass };
    };
    for (const double bpm : { 84.0, 97.0, 104.5, 120.0, 128.0, 140.0 })
        for (const int beats : { 16, 64, 480 })
        {
            const double heard = tempoOf(played(bpm, beats, 0.37, true));
            check(std::abs(heard / bpm - 1.0) < (beats == 16 ? 0.006 : 0.0015),
                  juce::String(beats) + " beats at " + juce::String(bpm) + " bpm: " + juce::String(heard));
        }
    // Slower than that, plain eighth notes are as likely the beats of double the tempo. The panel has a 1/2 for it.
    const double slow = tempoOf(played(72.0, 64, 0.37, true));
    check(slow == 72.0 || slow == 144.0, "72 bpm, or double: " + juce::String(slow));
    check(tempoOf(played(120.0, 64, 0.0, false)) == 120.0, "a bass on its own");
    check(tempoOf({}) == 0.0 && tempoOf({ { "x", false, { { 0.0, 1.0, 60, 90 }, { 1.0, 2.0, 60, 90 } }, {} } }) == 0.0,
          "two notes have no tempo");

    const auto asked = [](const char* parameters)
    {
        return requestedTempo(juce::JSON::parse("{\"parameters\":" + juce::String(parameters) + "}"));
    };
    check(asked("{\"bpm\":172}") == 172.0 && asked("{\"host_bpm\":98.5}") == 98.5 && asked("{\"planning\":{\"bpm\":95}}") == 95.0,
          "a tempo sent as a number");
    check(asked("{\"abc\":\"X:1\\nM:4/4\\nQ:1/4=91.5\\nK:Am\\n\"}") == 91.5, "in a score");
    check(asked("{\"prompt\":\"140 bpm drums, slower 87bpm\"}") == 87.0 && asked("{\"prompt\":\"warm pads, 120 bpm, C minor\"}") == 120.0,
          "and in a prompt, where gary's comes last");
    check(asked("{\"prompt\":\"808 drums\",\"bpm\":0}") == 0.0 && requestedTempo({}) == 0.0, "none asked for");

    check(chooseTempo(118.4, 120.0, 100.0) == 120.0 && chooseTempo(182.0, 91.0, 100.0) == 91.0
          && chooseTempo(63.0, 126.0, 100.0) == 126.0, "what was asked for settles rounding and octaves");
    check(chooseTempo(84.0, 120.0, 100.0) == 84.0, "but not for audio that is at another tempo");
    check(chooseTempo(97.0, 0.0, 100.0) == 97.0 && chooseTempo(0.0, 120.0, 100.0) == 120.0
          && chooseTempo(0.0, 0.0, 100.0) == 100.0, "with only one to go by, that one");

    BpmControl control;
    control.setRange(20.0, 400.0, 0.1);
    control.setStep(1.0);
    juce::MouseWheelDetails wheel {};
    const auto source = juce::Desktop::getInstance().getMainMouseSource();
    const juce::MouseEvent event(source, {}, {}, 0, 0, 0, 0, 0, &control, &control, {}, {}, {}, 1, false);
    control.setValue(118.4);
    wheel.deltaY = 1.0f;
    control.mouseWheelMove(event, wheel);
    check(control.getValue() == 119.0, "the wheel goes to the next whole bpm");
    control.mouseWheelMove(event, wheel);
    check(control.getValue() == 120.0, "and on to the one after");
    control.setValue(118.4);
    wheel.deltaY = -1.0f;
    control.mouseWheelMove(event, wheel);
    check(std::abs(control.getValue() - 118.0) < 1e-9, "and down");
    BpmControl plain;
    plain.setValue(120.0);
    plain.mouseWheelMove(event, wheel);
    check(plain.getValue() == 119.0, "other bpm wheels turn as before");
}

void MidiPartsTest::service(const juce::File& root, const juce::File& packages, const juce::File& song)
{
    using namespace dettato;
    // A corrupt package first: only its SHA-256 is wrong.
    const auto bad = root.getChildFile("bad-packages");
    bad.createDirectory();
    juce::String sums;
    for (const auto& package : pinnedRuntime().packages)
    {
        bad.getChildFile(package.fileName).replaceWithText("not what was published");
        sums << package.sha256 << "  " << package.fileName << "\n";
    }
    bad.getChildFile("SHA256SUMS").replaceWithText(sums);
    SetEnvironmentVariableW(L"GARY4JUCE_DETTATO_PACKAGE_DIR", bad.getFullPathName().toWideCharPointer());
    _wputenv_s(L"GARY4JUCE_DETTATO_PACKAGE_DIR", bad.getFullPathName().toWideCharPointer());
    auto s = std::make_shared<DettatoService>(root);
    check(!s->isInstalled() && s->downloadBytes() > 90000000, "nothing installed at first");
    check(s->startInstall() && !s->startInstall(), "one job at a time");
    auto job = finish(*s);
    check(!job.succeeded && job.error.contains("SHA-256") && !s->isInstalled(), "a corrupt package is refused: " + job.error);
    check(s->startTranscription(song, Listen::Everything, {}, true), "transcribe");
    job = finish(*s);
    check(!job.succeeded && job.error.contains("install dettato"), "and says to install first: " + job.error);
    // Without a folder of packages, everything comes from where the plugin gets it: the release and Hugging Face.
    const bool local = packages != juce::File();
    _wputenv_s(L"GARY4JUCE_DETTATO_PACKAGE_DIR", local ? packages.getFullPathName().toWideCharPointer() : L"");
    if (local)
        for (const auto& package : pinnedRuntime().packages)
            check(juce::SHA256(packages.getChildFile(package.fileName)).toHexString() == package.sha256
                  && packages.getChildFile(package.fileName).getSize() == package.sizeBytes, "pinned: " + package.fileName);
    s->startInstall();
    job = finish(*s);
    if (!check(job.succeeded && s->isInstalled() && s->downloadBytes() == 0, "install: " + job.status + job.error)) return;
    std::cout << job.status << (local ? "" : " from the published release") << std::endl;
    check(!root.getChildFile("dettato/downloads").getNumberOfChildFiles(juce::File::findFiles), "no zips left behind");
    for (const bool gpu : { true, false })
    {
        s->startTest(gpu);
        job = finish(*s);
        check(job.succeeded, "test: " + job.error);
        std::cout << job.status << std::endl;
    }

    const auto run = [&](const juce::File& audio, Listen listen, const juce::String& name = {})
    {
        const auto start = GetTickCount64();
        s->startTranscription(audio, listen, name, true);
        job = finish(*s);
        check(job.succeeded, "transcribe " + audio.getFileName() + ": " + job.error);
        auto result = s->find(DettatoService::keyFor(audio, listen));
        check(result != nullptr, "the result is kept");
        std::cout << audio.getFileName() << " mode " << (int) listen << ": " << (GetTickCount64() - start) << " ms";
        if (result != nullptr)
            for (const auto& part : result->parts) std::cout << ", " << part.name << " " << part.notes.size();
        std::cout << std::endl;
        return result;
    };
    const auto full = run(song, Listen::Everything);
    if (full == nullptr) return;
    check(full->parts.size() > 1 && full->parts.back().isDrum, "a song has several parts, and drums last");
    const auto drums = run(song, Listen::Drums);
    check(drums != nullptr && count(*drums, false) == 0 && count(*drums, true) == count(*full, true), "drums alone are the same drums");
    const auto one = run(song, Listen::OneInstrument, "vocals");
    check(one != nullptr && one->parts.size() == 1 && one->parts[0].name == "vocals" && !one->parts[0].isDrum, "one instrument is one part");
    const auto bass = run(song, Listen::BassLine);
    if (bass != nullptr && check(bass->parts.size() == 1, "a bass line is one part"))
        for (size_t i = 1; i < bass->parts[0].notes.size(); ++i)
            if (!check(bass->parts[0].notes[i].onset >= bass->parts[0].notes[i - 1].offset - 0.02, "one note at a time")) break;

    // gary writes 32 kHz audio too, which dettato's drum model refuses as it is.
    juce::AudioFormatManager formats;
    formats.registerBasicFormats();
    std::unique_ptr<juce::AudioFormatReader> reader(formats.createReaderFor(song));
    juce::AudioBuffer<float> audio((int) reader->numChannels, (int) reader->lengthInSamples);
    reader->read(&audio, 0, audio.getNumSamples(), 0, true, true);
    const double ratio = reader->sampleRate / 32000.0;
    juce::AudioBuffer<float> low(1, (int) (audio.getNumSamples() / ratio) - 400);
    juce::WindowedSincInterpolator sinc;
    sinc.process(ratio, audio.getReadPointer(0), low.getWritePointer(0), low.getNumSamples());
    const auto lowFile = root.getChildFile("low.wav");
    check(writeWav(lowFile, low, 32000.0), "write 32 kHz");
    const auto lowResult = run(lowFile, Listen::Everything);
    if (lowResult != nullptr)
    {
        const auto shift = juce::WindowedSincInterpolator::getBaseLatency() / reader->sampleRate;   // of this test's own resampling
        const auto& a = drums->parts[0].notes;
        int matched = 0;
        const auto& b = lowResult->parts.back().notes;
        for (const auto& hit : a)
            matched += std::any_of(b.begin(), b.end(), [&](const auto& h) { return h.pitch == hit.pitch && std::abs(h.onset - shift - hit.onset) < 0.02; });
        std::cout << "32 kHz: " << matched << " of " << a.size() << " drum hits within 20 ms" << std::endl;
        check(matched > (int) a.size() * 8 / 10, "the drums of a 32 kHz file");
        check(std::abs(lowResult->seconds - low.getNumSamples() / 32000.0) < 0.05, "and its length");
    }

    low.applyGain(0.001f);
    check(writeWav(lowFile, low, 32000.0), "write a trace");
    const auto trace = run(lowFile, Listen::OneInstrument, "vocals");
    check(trace != nullptr && trace->nearlySilent && trace->parts.empty(), "a separator's traces are not notes");

    s->startTranscription(song, Listen::Pitched, {}, true);
    s->cancelJob();
    job = finish(*s);
    check(!job.succeeded && job.error == "cancelled" && s->find(DettatoService::keyFor(song, Listen::Pitched)) == nullptr, "cancel: " + job.error);
    const auto text = root.getChildFile("text.wav");
    text.replaceWithText("not audio");
    s->startTranscription(text, Listen::Everything, {}, true);
    check(finish(*s).error.contains("could not read"), "a file that is not audio");
}

void MidiPartsTest::editor(const juce::File& root, const juce::File& song, const juce::File& stemsModels)
{
    using Editor = Gary4juceAudioProcessorEditor;
    Gary4juceAudioProcessor processor;
    processor.prepareToPlay(48000, 512);
    {
        Editor e(processor);
        e.stopTimer();
        e.stopAllBackgroundOperations();
        e.setVisible(true);
        auto& s = e.getDettatoService();
        check(s.isInstalled() && s.getDirectory().isAChildOf(root), "the editor finds what is installed");
        e.updateMidiButtonState();
        check(!e.yueyMidiButton.isVisible() && !e.midiInputButton.isVisible(), "no handles without audio");

        // An output with no score: dettato at once.
        const auto output = e.getGaryOutputFile();
        output.getParentDirectory().createDirectory();
        check(song.copyFileTo(output), "output");
        e.loadOutputAudioFile();
        e.updateMidiButtonState();
        e.updateStemsButtonState();
        check(e.hasOutputAudio && e.yueyMidiButton.isVisible() && e.yueyMidiButton.isEnabled()
              && !(bool) e.yueyMidiButton.getProperties()["menu"], "a handle on any output");
        e.isGenerating = true;
        e.updateMidiButtonState();
        check(!e.yueyMidiButton.isEnabled(), "not during a generation");
        e.isGenerating = false;
        e.updateMidiButtonState();
        e.midiHandleClicked(false);
        if (!check(e.midiPanel != nullptr && e.midiPanel->waiting(), "a click opens the panel and starts dettato")) return;
        dispatch(100);
        snapshot(e, root.getChildFile("midi-waiting.png"));
        for (int i = 0; i < 1500 && e.midiPanel != nullptr && e.midiPanel->waiting(); ++i) dispatch(20);
        check(e.midiPanel != nullptr && e.midiPanel->parts.size() > 1 && e.midiPanel->rows.size() == e.midiPanel->parts.size() + 1,
              "the parts, and everything");
        const auto panelInside = [&e] { return e.midiPanel != nullptr && e.getLocalBounds().contains(e.midiPanel->getBounds()); };
        check(panelInside(), "inside the window");
        const auto gap = [&e](juce::Component& handle)
        {
            const auto h = e.getLocalArea(&handle, handle.getLocalBounds()), p = e.midiPanel->getBounds();
            return juce::jmax(p.getY() - h.getBottom(), h.getY() - p.getBottom());
        };
        check(gap(e.yueyMidiButton) == 4, "next to its handle");
        snapshot(e, root.getChildFile("midi-output-compact.png"));
        e.setEditorLayoutMode(Editor::EditorLayoutMode::Wide);
        check(panelInside() && e.midiPanel->isVisible(), "and in the wide layout");
        snapshot(e, root.getChildFile("midi-output-wide.png"));
        e.midiHandleClicked(false);
        check(e.midiPanel == nullptr, "a second click closes it");
        e.midiHandleClicked(false);
        check(e.midiPanel != nullptr && !e.midiPanel->waiting(), "and a third shows the same notes at once");
        check(!e.midiPanel->bpmControl.isVisible() && e.midiPanel->tempo() == e.midiProjectTempo(), "in a DAW the project sets the tempo");

        // As the standalone app, where nothing gives a tempo. The song passed in is at 84 bpm.
        const auto reopen = [&e]
        {
            e.closeMidiPanel();
            e.midiHandleClicked(false);
            return e.midiPanel != nullptr && !e.midiPanel->waiting();
        };
        juce::JUCEApplicationBase::createInstance = []() -> juce::JUCEApplicationBase* { return nullptr; };
        if (check(reopen() && e.midiPanel->bpmControl.isVisible(), "the standalone app's panel has a bpm"))
        {
            auto* panel = e.midiPanel.get();
            std::cout << "standalone: " << panel->tempo() << " bpm, " << panel->tempoSource.getText() << std::endl;
            check(panel->tempo() == 84.0 && panel->tempoSource.getText() == "heard in the notes", "heard in the notes");
            check(panelInside() && panel->hint.getBottom() <= panel->getHeight() && panel->rowsViewport.getBottom() <= panel->bpmControl.getY()
                  && panel->bpmControl.getBottom() <= panel->hint.getY(), "nothing overlaps");
            snapshot(e, root.getChildFile("midi-standalone.png"));
            panel->doubleButton.onClick();
            check(panel->tempo() == 168.0, "x2");
            panel->halfButton.onClick();
            panel->halfButton.onClick();
            check(panel->tempo() == 42.0, "1/2");
            double dragged = 0.0;
            panel->host.drag = [&dragged](const auto&, double, double bpm, juce::Component*) { dragged = bpm; };
            panel->host.drag(panel->parts, panel->seconds, panel->tempo(), nullptr);
            check(dragged == 42.0, "which the drag uses");
            check(reopen() && e.midiPanel->tempo() == 42.0, "remembered while the audio is the same");
            e.midiTempos.clear();

            e.persistOutputGenerationMetadata(juce::JSON::parse("{\"service\":\"jerry\",\"parameters\":{\"prompt\":\"drums 86bpm\"}}"));
            check(reopen() && e.midiPanel->tempo() == 86.0 && e.midiPanel->tempoSource.getText().contains("made at"), "what the output was made at");
            e.persistOutputGenerationMetadata(juce::JSON::parse("{\"service\":\"carey\",\"parameters\":{\"bpm\":120}}"));
            check(reopen() && e.midiPanel->tempo() == 84.0, "unless it plainly is not");
            output.withFileExtension(".metadata.json").deleteFile();
        }
        juce::JUCEApplicationBase::createInstance = nullptr;
        reopen();

        // Another output takes the panel away.
        output.appendText(" ");
        e.updateMidiButtonState();
        check(e.midiPanel == nullptr, "notes of a replaced output are put away");
        song.copyFileTo(output);

        // With a score: both.
        const auto lane = [](int pitch)
        {
            return juce::Base64::toBase64(midi_parts::writeFile({ "x", false, { { 0.0, 1.0, pitch, 90 }, { 2.0, 3.5, pitch + 5, 90 } }, {} }, 120.0, 8.0).getData(),
                                          midi_parts::writeFile({ "x", false, { { 0.0, 1.0, pitch, 90 }, { 2.0, 3.5, pitch + 5, 90 } }, {} }, 120.0, 8.0).getSize());
        };
        const auto attach = [&](const char* op)
        {
            juce::DynamicObject::Ptr midi = new juce::DynamicObject();
            midi->setProperty("melody_vocal.mid", lane(72));
            midi->setProperty("chords.mid", lane(48));
            midi->setProperty("transcription.mid", lane(48));
            juce::DynamicObject::Ptr response = new juce::DynamicObject();
            response->setProperty("abc", "X:1\nM:4/4\nL:1/16\nQ:1/4=120\nV: Vocal clef=treble\nV: Ins clef=treble\nK:Am\nV: Vocal\nz16|\nV: Ins\nz16|\n");
            response->setProperty("midi_files", juce::var(midi.get()));
            e.attachYueyScore(response.get(), op);
        };
        attach("remix");
        check(e.outputHasScoreMidi() && (bool) e.yueyMidiButton.getProperties()["menu"] && e.scoreMidiSource() == "sheetsage2",
              "a remix offers sheetsage2 or dettato");
        check(e.yueyScoreButton.isVisible() && !e.yueyScoreButton.getBounds().intersects(e.yueyMidiButton.getBounds()), "beside the score handle");
        const auto lanes = e.yueyDragLanes();
        check(lanes.size() == 2 && lanes[0].first == "vocal" && lanes[1].first == "chords", "the score's separate lanes");
        e.showScoreMidi();
        check(e.midiPanel != nullptr && e.midiPanel->parts.size() == 2 && e.midiPanel->parts[0].file == lanes[0].second
              && e.midiPanel->parts[1].notes.size() == 2, "shown, and dragged as they came");
        snapshot(e, root.getChildFile("midi-score-wide.png"));
        e.isGenerating = true;
        e.updateMidiButtonState();
        check(e.yueyMidiButton.isEnabled(), "a score's midi can be taken during a generation");
        e.isGenerating = false;
        e.setEditorLayoutMode(Editor::EditorLayoutMode::Compact);
        e.closeMidiPanel();
        snapshot(e, root.getChildFile("midi-handle-menu.png"));
        attach("generate");
        check(e.scoreMidiSource() == "yuey's score", "a created song's score is not a transcription");
        e.showScoreMidi();
        e.clearYueyScore();
        e.updateMidiButtonState();
        check(e.midiPanel == nullptr && e.yueyMidiButton.isVisible(), "without the score its midi goes, and dettato stays");

        // The recording buffer.
        check(song.copyFileTo(e.getGaryBufferFile()), "buffer");
        e.savedSamples = 48000;
        e.updateMidiButtonState();
        check(e.midiInputButton.isVisible(), "a handle on the saved recording");
        e.midiHandleClicked(true);
        for (int i = 0; i < 1500 && e.midiPanel != nullptr && e.midiPanel->waiting(); ++i) dispatch(20);
        check(e.midiPanel != nullptr && e.midiPanelSource == Editor::MidiSource::Recording && panelInside(), "its panel");
        snapshot(e, root.getChildFile("midi-recording.png"));
        e.closeMidiPanel();

        // Closing while it runs cancels it.
        e.transcribeToMidi(Editor::MidiSource::Output, output, dettato::Listen::Pitched, {}, &e.yueyMidiButton);
        e.closeMidiPanel();
        check(finish(s).error == "cancelled", "closing the panel cancels");

        if (stemsModels.isDirectory())
        {
            auto& stems = e.getStemsService();
            check(stems.startRuntimeInstall(), "install stems.cpp from GitHub");
            const auto job = finish(stems);
            check(job.succeeded && stems.isRuntimeInstalled(), "stems.cpp still installs: " + job.status + job.error);
            const auto* model = stems::findModel("htdemucs");
            stems.getModelsDirectory().createDirectory();
            stemsModels.getChildFile(model->file.fileName).copyFileTo(stems.getModelsDirectory().getChildFile(model->file.fileName));
            e.showStemsDialog(false);
            auto* panel = e.stemsPanel.get();
            if (!check(panel != nullptr, "stems panel")) return;
            panel->separate();
            for (int i = 0; i < 3000 && panel->separating; ++i) dispatch(20);
            check(panel->separations.count("htdemucs") == 1, "the stem separator still separates: " + stems.getJob().error);
            if (panel->separations.count("htdemucs") == 0) return;
            const auto separation = panel->separations["htdemucs"];
            for (int i = 0; i < separation.names.size(); ++i)
            {
                auto* cell = panel->cellsContent.getChildComponent(i);
                juce::Button* midi = nullptr;
                for (auto* child : cell->getChildren())
                    if (auto* button = dynamic_cast<juce::Button*>(child); button != nullptr && button->getButtonText() == "midi") midi = button;
                if (!check(midi != nullptr && midi->isVisible() && midi->getWidth() > 40, "a midi button on every stem")) return;
                midi->onClick();
                for (int k = 0; k < 1500 && e.midiPanel != nullptr && e.midiPanel->waiting(); ++k) dispatch(20);
                if (!check(e.midiPanel != nullptr && panelInside() && gap(*midi) == 4, "a stem's midi panel, by its button")) return;
                juce::AudioFormatManager stemFormats;
                stemFormats.registerBasicFormats();
                std::unique_ptr<juce::AudioFormatReader> stem(stemFormats.createReaderFor(separation.files[i]));
                juce::AudioBuffer<float> samples(2, (int) stem->lengthInSamples);
                stem->read(&samples, 0, samples.getNumSamples(), 0, true, true);
                float loudest = 0.0f;
                for (int at = 0; at + 4410 <= samples.getNumSamples(); at += 4410) loudest = juce::jmax(loudest, samples.getRMSLevel(0, at, 4410));
                std::cout << separation.names[i] << " (" << juce::Decibels::gainToDecibels(loudest) << " dB):";
                for (const auto& part : e.midiPanel->parts) std::cout << " " << part.name << " " << part.notes.size();
                std::cout << (e.midiPanel->message.isNotEmpty() ? " (" + e.midiPanel->message + ")" : juce::String()) << std::endl;
                if (separation.names[i] == "bass" || separation.names[i] == "drums")
                    snapshot(e, root.getChildFile("midi-stem-" + separation.names[i] + ".png"));
            }
            const auto session = panel->session;
            e.setEditorLayoutMode(Editor::EditorLayoutMode::Wide);
            check(e.midiPanel != nullptr && e.midiPanel->isVisible() && panelInside(), "over the wide stems panel");
            snapshot(e, root.getChildFile("midi-stem-wide.png"));
            e.closeStemsPanel();
            check(e.midiPanel == nullptr && !session.exists(), "closing the stems closes their midi and deletes them");
        }

        // Settings, installed and then not.
        {
            DettatoSettings settings(e.dettatoService, e.getUpdatePreferences());
            snapshot(settings, root.getChildFile("midi-settings-installed.png"));
        }
        s.remove();
        check(!s.isInstalled(), "removed, though its library is loaded");
        e.updateMidiButtonState();
        check(e.yueyMidiButton.isVisible() && (bool) e.yueyMidiButton.getProperties()["needsSetup"], "the handle dims");
        attach("remix");
        check(!(bool) e.yueyMidiButton.getProperties()["menu"] && !(bool) e.yueyMidiButton.getProperties()["needsSetup"],
              "a score's handle works as before without dettato");
        DettatoSettings settings(e.dettatoService, e.getUpdatePreferences());
        snapshot(settings, root.getChildFile("midi-settings.png"));
        e.midiHandleClicked(true);
        check(e.midiPanel == nullptr && !e.editorModalWindows.empty(), "and a dimmed handle opens the settings");
    }
    dispatch();
    processor.releaseResources();
}

// The editor in a window of its own, on the isolated storage, to click through by hand: an output with a
// score, and a saved recording. Close the window to end it.
void MidiPartsTest::show(const juce::File& song)
{
    struct Window : juce::DocumentWindow
    {
        Window() : DocumentWindow("gary midi test", juce::Colours::black, closeButton) {}
        void closeButtonPressed() override { open = false; }
        bool open = true;
    };
    Gary4juceAudioProcessor processor;
    processor.prepareToPlay(48000, 512);
    Gary4juceAudioProcessorEditor e(processor);
    e.setEditorLayoutMode(Gary4juceAudioProcessorEditor::EditorLayoutMode::Wide);
    e.getGaryOutputFile().getParentDirectory().createDirectory();
    song.copyFileTo(e.getGaryOutputFile());
    song.copyFileTo(e.getGaryBufferFile());
    processor.setSavedSamples(48000);
    e.savedSamples = 48000;
    e.loadOutputAudioFile();
    const auto lane = midi_parts::writeFile({ "x", false, { { 0.0, 1.0, 60, 90 }, { 2.0, 3.5, 67, 90 } }, {} }, 120.0, 8.0);
    juce::DynamicObject::Ptr midi = new juce::DynamicObject(), response = new juce::DynamicObject();
    for (const auto* name : { "melody_vocal.mid", "chords.mid" })
        midi->setProperty(name, juce::Base64::toBase64(lane.getData(), lane.getSize()));
    response->setProperty("abc", "X:1\nM:4/4\nL:1/16\nQ:1/4=120\nV: Vocal clef=treble\nV: Ins clef=treble\nK:Am\nV: Vocal\nz16|\nV: Ins\nz16|\n");
    response->setProperty("midi_files", juce::var(midi.get()));
    e.attachYueyScore(response.get(), "remix");
    Window window;
    window.setUsingNativeTitleBar(true);
    window.setContentNonOwned(&e, true);
    window.setTopLeftPosition(60, 60);
    window.setVisible(true);
    while (window.open) dispatch();
    window.clearContentComponent();
}

int main(int argc, char** argv)
{
    // An empty folder would match an unset variable, and run this against the user's own data.
    if (argc < 4 || juce::String(argv[1]).trim().isEmpty()) return 2;
    juce::ScopedJuceInitialiser_GUI gui;
    const juce::File root(argv[1]), song(argv[3]);
    const auto packages = juce::String(argv[2]) == "release" ? juce::File() : juce::File(argv[2]);
    if (juce::SystemStats::getEnvironmentVariable("GARY4JUCE_STORAGE_TEST_DIRECTORY", {}) != root.getFullPathName()) return 2;
    root.createDirectory();
    if (argc > 4 && juce::String(argv[4]) == "show") { MidiPartsTest::show(song); return 0; }
    MidiPartsTest::files();
    MidiPartsTest::tempo();
    MidiPartsTest::service(root, packages, song);
    MidiPartsTest::editor(root, song, argc > 4 && *argv[4] ? juce::File(argv[4]) : juce::File());
    std::cout << checks << " checks, " << failures << " failures\n";
    return failures == 0 ? 0 : 1;
}
