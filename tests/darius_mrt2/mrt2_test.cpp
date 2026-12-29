// SPDX-FileCopyrightText: 2025-2026 Kevin Griffing
// SPDX-License-Identifier: AGPL-3.0-only

// The MRT2 tab without a DAW: what its MIDI reader keeps, what it asks darius for, and how it
// looks. With a server it also renders. Usage: mrt2_test.exe OUTPUT_FOLDER [http://127.0.0.1:8008]

#include "../../Source/Components/Darius/DariusMrt2UI.h"

#include "snapshot.h"

namespace
{
int failures = 0, checks = 0;
void check(bool ok, const juce::String& what)
{
    ++checks;
    if (!ok) { ++failures; std::cout << "FAIL: " << what << "\n"; }
}

using Message = juce::MidiMessage;
void note(juce::MidiMessageSequence& track, int channel, int pitch, double from, double to)
{
    track.addEvent(Message::noteOn(channel, pitch, (juce::uint8) 100), from);
    track.addEvent(Message::noteOff(channel, pitch), to);
}

juce::File writeMidi(const juce::File& folder, const juce::String& name, std::initializer_list<juce::MidiMessageSequence> tracks)
{
    juce::MidiFile midi;
    midi.setTicksPerQuarterNote(96);
    for (const auto& track : tracks) midi.addTrack(track);
    const auto file = folder.getChildFile(name);
    file.deleteFile();
    juce::FileOutputStream out(file);
    midi.writeTo(out);
    return file;
}

// A Live Clip as Live saves one, cut down to what the reader looks at.
juce::File writeClip(const juce::File& folder, const juce::String& name, const juce::String& extra, const juce::String& device)
{
    const juce::String xml = "<?xml version=\"1.0\"?><Ableton><LiveSet>" + device + "<MidiClip>"
        "<Loop><LoopStart Value=\"0\"/><LoopEnd Value=\"8\"/><StartRelative Value=\"0\"/><LoopOn Value=\"true\"/><OutMarker Value=\"8\"/></Loop>"
        "<GrooveSettings><GrooveId Value=\"3\"/></GrooveSettings>" + extra +
        "<Notes><KeyTracks><KeyTrack><Notes>"
        "<MidiNoteEvent Time=\"0.3333333333\" Duration=\"0.9871\" IsEnabled=\"true\" Probability=\"0.5\"/>"
        "<MidiNoteEvent Time=\"4.02\" Duration=\"2\" IsEnabled=\"true\"/>"
        "<MidiNoteEvent Time=\"5\" Duration=\"1\" IsEnabled=\"false\"/>"
        "</Notes><MidiKey Value=\"60\"/></KeyTrack></KeyTracks></Notes></MidiClip></LiveSet></Ableton>";
    const auto file = folder.getChildFile(name);
    file.deleteFile();
    juce::FileOutputStream out(file);
    juce::GZIPCompressorOutputStream zip(out, 6, juce::GZIPCompressorOutputStream::windowBitsGZIP);
    zip.writeText(xml, false, false, nullptr);
    return file;
}

yueymidi::ReadResult read(const juce::File& file) { return yueymidi::readInputFile(file, yueymidi::ReadFor::Notes); }
bool strict(const juce::File& file) { return yueymidi::readInputFile(file).ok; }

juce::File readerCases(const juce::File& folder)
{
    juce::MidiMessageSequence chords, bass, drums, empty;
    for (int bar = 0; bar < 4; ++bar)
    {
        const int root = bar % 2 == 0 ? 57 : 53;
        for (const int step : { 0, 3, 7 }) note(chords, 1, root + step, bar * 384, bar * 384 + 380);
        note(bass, 2, root - 24, bar * 384 + 5, bar * 384 + 180);  // loose timing
        for (int beat = 0; beat < 4; ++beat) note(drums, 10, 36, bar * 384 + beat * 96, bar * 384 + beat * 96 + 20);
    }
    chords.addEvent(Message::pitchWheel(1, 9000), 10);
    chords.addEvent(Message::controllerEvent(1, 1, 90), 12);
    bass.addEvent(Message::channelPressureChange(2, 50), 14);
    const auto song = writeMidi(folder, "several-tracks.mid", { chords, bass, drums });
    const auto all = read(song);
    check(all.ok && all.clip.notes.size() == 16, "every pitched note of every track: " + juce::String((int) all.clip.notes.size()) + " " + all.error);
    check(all.drumNotes == 16, "drum notes are counted");
    check(!strict(song), "yuey still refuses the same file");

    const auto onlyDrums = read(writeMidi(folder, "drums.mid", { drums }));
    check(!onlyDrums.ok && onlyDrums.error.contains("only has drum notes"), "a drum pattern alone is refused: " + onlyDrums.error);
    check(!read(writeMidi(folder, "empty.mid", { empty })).ok, "an empty file is refused");

    // Under the pedal: 60 rings to the pedal's release, and 64 only until it is struck again.
    juce::MidiMessageSequence pedal;
    pedal.addEvent(Message::controllerEvent(1, 64, 127), 0);
    note(pedal, 1, 60, 1, 48);
    note(pedal, 1, 64, 1, 48);
    note(pedal, 1, 64, 192, 240);
    pedal.addEvent(Message::controllerEvent(1, 64, 0), 384);
    note(pedal, 1, 67, 390, 400);
    const auto rung = read(writeMidi(folder, "pedal.mid", { pedal }));
    const auto lasts = [&](int pitch, int onset, int duration)
    {
        for (const auto& n : rung.clip.notes)
            if (n.pitch == pitch && n.onset == onset && n.duration == duration) return true;
        return false;
    };
    check(rung.ok && rung.clip.notes.size() == 4, "four notes under the pedal");
    check(lasts(60, 1, 383) && lasts(64, 1, 191) && lasts(64, 192, 192), "the pedal holds notes until it lifts or they repeat");
    check(lasts(67, 390, 10), "and no longer than that");

    juce::MidiMessageSequence meters;
    meters.addEvent(Message::timeSignatureMetaEvent(4, 4), 0);
    note(meters, 1, 60, 0, 96);
    meters.addEvent(Message::timeSignatureMetaEvent(3, 4), 384);
    note(meters, 1, 62, 384, 480);
    check(read(writeMidi(folder, "meters.mid", { meters })).ok, "a changing meter is fine: the project's counts");

    const auto clip = writeClip(folder, "loose.alc", "<ClipEnvelope/>", "");
    const auto loose = read(clip);
    check(loose.ok && loose.clip.notes.size() == 2, "a Live Clip with groove, envelopes, chance and loose timing: " + loose.error);
    if (loose.ok)
        check(std::abs(loose.clip.notes[0].onset / (double) loose.clip.ppq - 1.0 / 3.0) < 0.002, "a triplet stays within a tick");
    check(!strict(clip), "yuey still refuses that clip");
    check(!read(writeClip(folder, "rack.alc", "", "<DrumGroupDevice/>")).ok, "a Drum Rack clip is refused");
    return song;
}

void meterCases()
{
    using DariusRender::meterFor;
    const auto same = [](const DariusRender::Meter& m, double bpm, int beats, double perQuarter)
    { return std::abs(m.bpm - bpm) < 1e-9 && m.beatsPerBar == beats && std::abs(m.beatsPerQuarter - perQuarter) < 1e-9; };
    check(same(meterFor(84, 84, 4), 84, 4, 1), "4/4");
    check(same(meterFor(120, 240, 6), 120, 3, 1), "6/8 counts three quarters");
    check(same(meterFor(100, 200, 7), 200, 7, 2), "7/8 counts eighths");
    check(same(meterFor(90, 45, 2), 90, 4, 1), "2/2 counts four quarters");
    check(!meterFor(0, 0, 4).known() && !meterFor(120, 0, 0).known(), "no tempo or no meter");

    yueymidi::Clip clip;
    clip.ppq = 96;
    clip.endTick = 96 * 7;  // two bars of 7/8
    clip.notes = { { 48, 96, 60 } };
    const auto seven = meterFor(100, 200, 7);
    check(DariusRender::barsFor(clip, seven) == 2, "two bars of 7/8");
    juce::Array<juce::var> notes;
    DariusRender::addNotes(notes, clip, seven);
    const auto first = notes[0];
    check((double) first["beat"] == 1.0 && (double) first["beats"] == 2.0, "notes are in the meter's beats");
    clip.endTick = 96 * 4 + 1;
    check(DariusRender::barsFor(clip, meterFor(84, 84, 4)) == 2, "a clip past the bar line takes the next bar");
}

void save(juce::Component& ui, const juce::File& file, int width, int height)
{
    check(saveSnapshot(ui, file, width, height), file.getFileName() + " has something on it");
}

const char* const models = R"([{"id":"mrt2-base","label":"MRT2 base"},{"id":"mrt2-small","label":"MRT2 small"}])";

void uiCases(const juce::File& folder, const juce::File& song, const juce::File& tune)
{
    DariusMrt2UI ui;
    ui.setSize(400, 420);
    check(!ui.canGenerate(), "nothing to render with before the server answers");
    ui.setServerStatus({}, "localhost:8008");
    ui.setModels(juce::JSON::parse(models));
    check(!ui.canGenerate(), "or without a tempo");
    save(ui, folder.getChildFile("mrt2-1-no-tempo.png"), 400, 420);
    ui.setHostTempo(84, 84, 4);
    check(!ui.canGenerate(), "or without midi");
    save(ui, folder.getChildFile("mrt2-2-empty.png"), 400, 420);

    using Lane = DariusMrt2UI::Lane;
    ui.loadMidi(Lane::Chords, song);
    auto request = ui.makeRequest();
    check(ui.canGenerate() && (int) request["bars"] == 4 && request["notes"].size() == 16 && (int) request["pulse"] == 0
          && (int) request["countIn"] == 4 && (bool) request["notesOnly"] && (bool) request["strike"]
          && (double) request["bpm"] == 84.0, "one file is enough, and sets the length: " + juce::JSON::toString(request, true));

    ui.loadMidi(Lane::Melody, tune);
    request = ui.makeRequest();
    check((int) request["bars"] == 6 && request["notes"].size() == 28, "both parts go together, as long as the longer one");
    save(ui, folder.getChildFile("mrt2-3-both.png"), 400, 460);
    for (const auto& [play, count] : { std::pair { 1, 12 }, { 2, 16 } })
    {
        auto state = juce::JSON::parse(ui.serializeState());
        state.getDynamicObject()->setProperty("play", play);
        ui.restoreState(juce::JSON::toString(state));
        request = ui.makeRequest();
        check((int) request["bars"] == 6 && request["notes"].size() == count, "one part alone keeps the length of both");
    }
    ui.clearMidi(Lane::Chords);
    check(ui.makeRequest()["notes"].size() == 12, "the choice between two parts means nothing with one");

    ui.restoreState(R"({"pulse":3,"model":"mrt2-small","drums":"on","countIn":2,"styles":[{"text":"neo-soul band with Rhodes, bass and drums","weight":1.0},{"text":"Dub reggae","weight":0.3}],"advancedOpen":true,"seed":"7","useSeed":true,"attack":1})");
    check(!ui.canGenerate(), "a state without midi clears it");
    ui.loadMidi(Lane::Melody, tune);
    ui.loadMidi(Lane::Chords, song);
    request = ui.makeRequest();
    check((int) request["countIn"] == 2 && (int) request["pulse"] == 4 && !(bool) request["strike"]
          && request["model"] == "mrt2-small" && request["drums"] == "on" && (juce::int64) request["seed"] == 7
          && request["styles"].size() == 2, "every setting: " + juce::JSON::toString(request, true));
    save(ui, folder.getChildFile("mrt2-4-advanced.png"), 400, 760);
    save(ui, folder.getChildFile("mrt2-5-narrow.png"), 340, 300);
    auto quiet = juce::JSON::parse(ui.serializeState());
    quiet.getDynamicObject()->setProperty("drums", "off");
    ui.restoreState(juce::JSON::toString(quiet));
    check((int) ui.makeRequest()["countIn"] == 0 && (int) juce::JSON::parse(ui.serializeState())["countIn"] == 2,
          "drums off skips the count-in, and remembers it");
    const auto saved = ui.serializeState();
    DariusMrt2UI again;
    again.setSize(400, 420);
    again.restoreState(saved);  // before the server answers, as when the editor opens
    again.setModels(juce::JSON::parse(models));
    again.setServerStatus({}, "localhost:8008");
    again.setHostTempo(84, 84, 4);
    check(again.serializeState() == saved, "the saved state comes back whole");
    check(again.makeRequest()["model"] == "mrt2-small", "with its model once the server lists it");

    again.loadMidi(Lane::Melody, folder.getChildFile("drums.mid"));
    check(!again.canGenerate(), "a refused file blocks the render until it goes");
    save(again, folder.getChildFile("mrt2-6-refused.png"), 400, 460);
    again.clearMidi(Lane::Melody);
    check(again.canGenerate(), "and the other part is still there after");

    DariusMrt2UI alone;
    alone.setServerStatus({}, "localhost:8008");
    alone.setStandalone(true);
    alone.setStandaloneBpm(97);
    alone.loadMidi(Lane::Chords, song);
    check(alone.canGenerate() && (double) alone.makeRequest()["bpm"] == 97.0, "the app's own tempo, with no host");
    save(alone, folder.getChildFile("mrt2-7-standalone.png"), 400, 420);
}

void audioCases(const juce::File& folder, const juce::File& tune)
{
    using Source = DariusMrt2UI::Source;
    DariusMrt2UI ui;
    ui.setSize(400, 420);
    ui.setServerStatus({}, "localhost:8008");
    ui.setModels(juce::JSON::parse(models));
    ui.setHostTempo(120, 120, 4);
    ui.loadMidi(DariusMrt2UI::Lane::Melody, tune);
    check(ui.getSource() == Source::Midi, "midi is the default");
    ui.restoreState(R"({"source":"recording","melody":")" + tune.getFullPathName().replace("\\", "\\\\") + R"(","styles":[{"text":"dub reggae","weight":1.0}],"seed":"4","useSeed":true})");
    check(ui.getSource() == Source::Recording && !ui.canGenerate(), "nothing recorded yet");
    ui.setAudioProblem("add the audio tools to darius in gary4local first");
    ui.setAudioSources(70.0, 0.0);
    check(!ui.canGenerate(), "or no audio tools");
    save(ui, folder.getChildFile("mrt2-8-no-tools.png"), 400, 460);
    ui.setAudioProblem({});
    check(ui.canGenerate(), "a recording is enough");
    save(ui, folder.getChildFile("mrt2-9-recording.png"), 400, 460);
    save(ui, folder.getChildFile("mrt2-10-recording-narrow.png"), 340, 460);

    const auto request = ui.makeRequest();
    check(!request.hasProperty("notes") && !request.hasProperty("bars") && request["parts"] == "both" && request["notesFrom"] == "recording",
          "the notes aren't known yet: " + juce::JSON::toString(request, true));
    const auto notes = juce::JSON::parse(R"({"seconds":7.5,"bpm":120.0,"melody":[{"beat":1.0,"beats":0.5,"pitch":72}],"chords":[{"beat":0.0,"beats":4.0,"pitch":48},{"beat":0.0,"beats":4.0,"pitch":52}]})");
    const auto whole = DariusRender::addHeard(request, notes);
    check(whole["notes"].size() == 3 && (double) whole["seconds"] == 7.5 && !whole.hasProperty("bars")
          && whole["styles"].size() == 1 && !request.hasProperty("notes"), "both parts, as long as the audio, in a copy");
    for (const auto& [play, count] : { std::pair { 1, 1 }, { 2, 2 } })
    {
        auto state = juce::JSON::parse(ui.serializeState());
        state.getDynamicObject()->setProperty("play", play);
        ui.restoreState(juce::JSON::toString(state));
        check(DariusRender::addHeard(ui.makeRequest(), notes)["notes"].size() == count, "one part alone");
    }
    const auto none = juce::JSON::parse(R"({"seconds":7.5,"melody":[],"chords":[]})");
    check(DariusRender::addHeard(request, none).isVoid(), "nothing heard is nothing to play");

    DariusMrt2UI again;
    again.restoreState(ui.serializeState());
    check(again.getSource() == Source::Recording && again.serializeState() == ui.serializeState(), "the source is saved, with the midi");
    auto state = juce::JSON::parse(ui.serializeState());
    state.getDynamicObject()->setProperty("source", "output");
    ui.restoreState(juce::JSON::toString(state));
    check(!ui.canGenerate(), "there's no output yet");
    ui.setAudioSources(70.0, 12.0);
    check(ui.canGenerate(), "and now there is");
    state.getDynamicObject()->setProperty("source", "midi");
    ui.restoreState(juce::JSON::toString(state));
    check(ui.canGenerate() && ui.makeRequest()["notes"].size() == 12, "back to the midi it still has");
}

// Automation: the lanes behind the style rows. The panel that draws them is in editor_test.
void laneCases(const juce::File& folder, const juce::File& tune)
{
    DariusMrt2UI ui;
    ui.setSize(400, 420);
    ui.setServerStatus({}, "localhost:8008");
    ui.setModels(juce::JSON::parse(models));
    check(ui.getRangeSeconds() == 0.0, "no range before there's midi");
    ui.setHostTempo(84, 84, 4);
    ui.restoreState(R"({"styles":[{"text":"dub reggae","weight":0.7},{"text":"","weight":1.0},{"text":"disco funk","weight":0.0}],"seed":"4","useSeed":true})");
    ui.loadMidi(DariusMrt2UI::Lane::Melody, tune);
    check(std::abs(ui.getRangeSeconds() - 24 * 60.0 / 84) < 0.001, "the lanes cover the midi's six bars");

    auto& styles = ui.getStyles();
    auto& lanes = styles.getLanes();
    check(lanes.lanes.size() == 3 && lanes.lanes[0].name == "dub reggae" && lanes.lanes[1].name == "style 2"
          && lanes.lanes[0].points.size() == 2 && lanes.lanes[0].points[0].amount == 0.7f, "a flat lane for each row, at its slider");
    const auto plain = juce::JSON::toString(ui.makeRequest()["styles"]);
    styles.setAutomationOpen(true);
    check(!styles.isAutomated() && juce::JSON::toString(ui.makeRequest()["styles"]) == plain && ui.canGenerate(),
          "flat lanes change nothing, and an older darius takes them");

    lanes.lanes[0].points = { { 0.f, 0.4f }, { 1.f, 0.4f } };
    styles.lanesEdited();
    check(!styles.isAutomated() && std::abs((double) ui.makeRequest()["styles"][0]["weight"] - 0.4) < 0.001, "moving a flat lane moves its slider");

    lanes.lanes[0].points = { { 0.f, 1.f }, { 0.5f, 1.f }, { 0.5f, 0.f }, { 1.f, 0.f } };
    lanes.lanes[2].points = { { 0.f, 0.f }, { 1.f, 1.f } };
    styles.lanesEdited();
    const auto request = ui.makeRequest()["styles"];
    check(request.size() == 2 && request[0]["weight"].size() == 4 && (double) request[0]["weight"][1][0] == 12.0
          && (double) request[0]["weight"][2][1] == 0.0 && (double) request[1]["weight"][1][0] == 24.0,
          "drawn lanes go as curves in beats, with a style whose slider was at zero: " + juce::JSON::toString(request, true));
    check(styles.isAutomated() && !ui.canGenerate(), "which this darius can't take");
    ui.setServerLimits(600, true);
    check(ui.canGenerate(), "and a newer one can");
    save(ui, folder.getChildFile("mrt2-7-lanes.png"), 400, 420);

    const auto saved = ui.serializeState();
    DariusMrt2UI again;
    again.restoreState(saved);
    check(again.serializeState() == saved && again.getStyles().getLanes().open && again.getStyles().isAutomated(), "the lanes are saved");
    styles.setAutomationOpen(false);
    check(!styles.isAutomated() && !ui.makeRequest()["styles"][0]["weight"].isArray(), "closing automation goes back to the sliders");
    styles.setAutomationOpen(true);
    check(styles.isAutomated(), "and opening it brings the curves back");
    styles.setState(juce::JSON::parse(R"([{"text":"a","weight":0.5,"curve":[[0.9,0.2],[0.1,7],[2]]},{"text":"b","weight":0.5,"curve":3}])"));
    check(lanes.lanes.size() == 2 && lanes.lanes[0].points.size() == 2 && lanes.lanes[0].points[0].position == 0.1f
          && lanes.lanes[0].points[0].amount == 1.f && lanes.lanes[1].points.size() == 2, "a damaged state is put in order");

    DariusStyles mrt3;
    mrt3.setAutomationOpen(true);
    check(!mrt3.getLanes().open, "MRT3 has no automation");
}

double seconds(const juce::MemoryBlock& wav)
{
    juce::AudioFormatManager formats;
    formats.registerBasicFormats();
    std::unique_ptr<juce::AudioFormatReader> reader(formats.createReaderFor(std::make_unique<juce::MemoryInputStream>(wav, false)));
    return reader != nullptr ? reader->lengthInSamples / reader->sampleRate : 0.0;
}

void serverCases(const juce::File& folder, const juce::File& song, const juce::File& tune, const juce::String& base)
{
    int status = 0;
    const auto health = DariusRender::getJson(juce::URL(base + "/health"), 5000, status);
    check(status == 200 && health["generateModels"].size() > 0, "darius lists its MRT2 models");
    DariusMrt2UI ui;
    ui.setServerStatus({}, base);
    ui.setModels(health["generateModels"]);
    ui.setHostTempo(84, 84, 4);
    ui.restoreState(R"({"styles":[{"text":"neo-soul band with Rhodes, bass and drums","weight":1.0}],"drums":"on","seed":"1","useSeed":true})");
    ui.loadMidi(DariusMrt2UI::Lane::Chords, song);
    ui.loadMidi(DariusMrt2UI::Lane::Melody, tune);
    const juce::URL endpoint(base + "/generate");

    auto result = DariusRender::generate(endpoint, ui.makeRequest());
    check(result.error.isEmpty() && std::abs(seconds(result.wav) - 24 * 60.0 / 84) < 0.001,
          "six bars from both parts: " + result.error + " " + juce::String(seconds(result.wav), 4));
    folder.getChildFile("render-both.wav").replaceWithData(result.wav.getData(), result.wav.getSize());

    // With no style, and a meter that counts eighths.
    DariusMrt2UI bare;
    bare.setModels(health["generateModels"]);
    bare.setHostTempo(100, 200, 7);
    bare.loadMidi(DariusMrt2UI::Lane::Melody, folder.getChildFile("pedal.mid"));
    result = DariusRender::generate(endpoint, bare.makeRequest());
    check(result.error.isEmpty() && std::abs(seconds(result.wav) - 14 * 60.0 / 200) < 0.001, "two bars of 7/8 without a style: " + result.error);

    auto wrong = ui.makeRequest();
    wrong.getDynamicObject()->setProperty("bpm", 900);
    result = DariusRender::generate(endpoint, wrong);
    check(result.status == 400 && result.error.contains("bpm"), "darius's reason reaches the user: " + result.error);

    // Write out what it just played, then play that.
    if (!(bool) health["transcribes"]) { std::cout << "no audio tools: skipped transcription\n"; return; }
    const juce::URL transcriber(base + "/transcribe");
    const auto played = folder.getChildFile("render-both.wav");
    const auto heard = DariusRender::transcribe(transcriber, played, 84.0, 600);
    check(heard.error.isEmpty() && std::abs((double) heard.notes["seconds"] - 24 * 60.0 / 84) < 0.001,
          "a render is written out: " + heard.error);
    // The parts it was given repeat two chords, four beats each.
    int found = 0;
    for (int bar = 0; bar < 4; ++bar)
        for (const int step : { 0, 3, 7 })
            if (const auto* list = heard.notes["chords"].getArray())
                for (const auto& n : *list)
                    if (std::abs((double) n["beat"] - bar * 4) < 0.26 && ((int) n["pitch"] - (bar % 2 == 0 ? 57 : 53) - step) % 12 == 0) { ++found; break; }
    std::cout << "wrote out " << heard.notes["melody"].size() << " melody and " << heard.notes["chords"].size() << " chord notes; " << found << " of 12 chord notes came back\n";
    ui.setAudioSources(1.0, 0.0);
    ui.restoreState(R"({"source":"recording","styles":[{"text":"dub reggae","weight":1.0}],"model":"mrt2-small","seed":"1","useSeed":true})");
    result = DariusRender::generate(endpoint, DariusRender::addHeard(ui.makeRequest(), heard.notes));
    check(result.error.isEmpty() && std::abs(seconds(result.wav) - 24 * 60.0 / 84) < 0.001, "and played again, just as long: " + result.error);
    const auto trimmed = DariusRender::transcribe(transcriber, played, 84.0, 5);
    check(trimmed.error.isEmpty() && (double) trimmed.notes["seconds"] == 5.0 && (int) trimmed.notes["trimmedTo"] == 5, "no more than darius's limit");
    check(DariusRender::transcribe(transcriber, played, 5.0, 600).error.contains("bpm"), "its reasons reach the user too");
}
}

int main(int argc, char** argv)
{
    juce::ScopedJuceInitialiser_GUI gui;
    const auto folder = juce::File::getCurrentWorkingDirectory().getChildFile(argc > 1 ? argv[1] : ".");
    folder.createDirectory();
    const auto song = readerCases(folder);
    juce::MidiMessageSequence melody;
    for (int i = 0; i < 12; ++i) note(melody, 1, 72 + i % 5, i * 192, i * 192 + 90);
    melody.addEvent(Message::textMetaEvent(1, "end"), 6 * 384);
    const auto tune = writeMidi(folder, "melody.mid", { melody });
    meterCases();
    uiCases(folder, song, tune);
    audioCases(folder, tune);
    laneCases(folder, tune);
    if (argc > 2) serverCases(folder, song, tune, argv[2]);
    std::cout << checks - failures << " of " << checks << " checks passed\n";
    return failures == 0 ? 0 : 1;
}
