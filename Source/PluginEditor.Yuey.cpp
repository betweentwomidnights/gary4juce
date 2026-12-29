// SPDX-FileCopyrightText: 2025-2026 Kevin Griffing
// SPDX-License-Identifier: AGPL-3.0-only

#include "PluginEditor.h"
#include "PluginProcessor.h"
#include "Yuey/AceMusicPrompts.h"
#include "Yuey/YueyScoreMeter.h"
#include "Yuey/YueyScoreTempo.h"
#include "Components/Yuey/YueyStylePrompts.h"

namespace
{
using yuey::retimeAbcTempo;
juce::DynamicObject::Ptr makeYueySongPayload(const juce::String& style,
                                             const juce::String& lyrics,
                                             bool instrumental,
                                             const juce::String& audioFormat)
{
    juce::DynamicObject::Ptr payload = new juce::DynamicObject();
    payload->setProperty("style", style.trim());
    payload->setProperty("lyrics", instrumental ? juce::String() : lyrics);
    payload->setProperty("instrumental", instrumental);
    payload->setProperty("keep_models", false);
    payload->setProperty("audio_format", audioFormat);
    return payload;
}

// The text of a yuey error. yuey.cpp answers a refused request with
// {"error": {"message", "type"}}; a plain string is read as it is.
juce::String yueyErrorText(const juce::DynamicObject* object)
{
    if (object == nullptr)
        return {};
    const auto error = object->getProperty("error");
    if (auto* detail = error.getDynamicObject())
        return detail->getProperty("message").toString().trim();
    return error.isString() ? error.toString().trim() : juce::String();
}


// Builds a YuE2 score from nothing but the controls the user already sets:
// tempo, key, meter and bar count. This is what `create` sends instead of a
// planning header, so the model never spends 40-260 unpredictable seconds
// composing a score we then throw most of away.
//
// The shape is the one the instrumental adapter was trained inside: chord
// symbols over whole-bar rests in the Vocal lane, and the Ins lane left as
// rests. Measured on the backend, each part earns its place:
//   - Resting Ins is what keeps the melody the model's own. Writing a melody
//     in makes it fight the line: renders overran their budget and the pulse
//     wandered 86-128bpm against a 100bpm score.
//   - Chord symbols are the harmony. Without them the model barely writes
//     any: a tempo-only scaffold held the tempo but came back as drums over a
//     single chord.
//   - It is the chord *changes* that lock the grid. Restating one chord per
//     bar drifts exactly like writing no chords at all, so no two adjacent
//     bars may carry the same chord.
// The progressions are the standard ones, not composed: the familiar loops of
// pop, rock, dance, jazz and film, spelled in the key and written where the
// model can see them.
struct YueyScaffoldChord
{
    int semitonesAboveTonic;
    const char* quality;   // "" major, "m" minor, or a seventh the model knows
};

using YueyProgression = std::vector<YueyScaffoldChord>;

// A progression's first and last chords differ, so a loop never restates a
// chord across its own wrap. Vamps alternate two chords a bar each.
const std::vector<YueyProgression>& yueyMajorProgressions()
{
    static const std::vector<YueyProgression> progressions = {
        { {0,""}, {7,""}, {9,"m"}, {5,""} },                  // I V vi IV
        { {0,""}, {9,"m"}, {5,""}, {7,""} },                  // I vi IV V
        { {9,"m"}, {5,""}, {0,""}, {7,""} },                  // vi IV I V
        { {0,""}, {5,""}, {9,"m"}, {7,""} },                  // I IV vi V
        { {5,""}, {0,""}, {7,""}, {9,"m"} },                  // IV I V vi
        { {0,""}, {4,"m"}, {5,""}, {7,""} },                  // I iii IV V
        { {0,""}, {7,""}, {5,""}, {9,"m"} },                  // I V IV vi
        { {0,""}, {5,""}, {7,""}, {5,""} },                   // I IV V IV
        { {0,""}, {9,"m"}, {2,"m"}, {7,""} },                 // I vi ii V
        { {5,""}, {7,""}, {4,"m"}, {9,"m"} },                 // IV V iii vi
        { {2,"m7"}, {7,"7"}, {0,"maj7"}, {9,"m7"} },          // ii7 V7 Imaj7 vi7
        { {0,""}, {5,""} },                                   // I IV
        { {0,""}, {10,""} },                                  // I bVII
        { {0,""}, {7,""}, {9,"m"}, {4,"m"},
          {5,""}, {0,""}, {5,""}, {7,""} },                   // Pachelbel
        { {0,"maj7"}, {5,"maj7"} },                           // Imaj7 IVmaj7
    };
    return progressions;
}

const std::vector<YueyProgression>& yueyMinorProgressions()
{
    static const std::vector<YueyProgression> progressions = {
        { {0,"m"}, {8,""}, {3,""}, {10,""} },                 // i VI III VII
        { {0,"m"}, {5,"m"}, {10,""}, {3,""} },                // i iv VII III
        { {0,"m"}, {10,""}, {8,""}, {7,"m"} },                // i VII VI v
        { {0,"m"}, {3,""}, {10,""}, {5,"m"} },                // i III VII iv
        { {0,"m"}, {8,""}, {5,"m"}, {10,""} },                // i VI iv VII
        { {0,"m"}, {7,"m"}, {8,""}, {3,""} },                 // i v VI III
        { {0,"m"}, {10,""}, {8,""}, {7,""} },                 // i VII VI V, Andalusian
        { {0,"m"}, {8,""}, {5,"m"}, {7,""} },                 // i VI iv V
        { {0,"m"}, {5,"m"}, {0,"m"}, {7,""} },                // i iv i V
        { {0,"m"}, {3,""}, {10,""}, {8,""} },                 // i III VII VI
        { {0,"m"}, {7,"m"}, {8,""}, {5,"m"} },                // i v VI iv
        { {2,"m7b5"}, {7,"7"}, {0,"m7"}, {8,"maj7"} },        // iiø7 V7 i7 VImaj7
        { {0,"m"}, {5,""} },                                  // i IV, dorian
        { {0,"m"}, {10,""} },                                 // i VII
        { {0,"m"}, {5,"m"} },                                 // i iv
        { {0,"m7"}, {5,"m7"} },                               // i7 iv7
    };
    return progressions;
}

// One variation number picks an ordered pair of different progressions: the
// verse's and the chorus's. The caller rolls it across the whole range.
int yueyScaffoldVariationCount(bool minor)
{
    const int count = (int)(minor ? yueyMinorProgressions() : yueyMajorProgressions()).size();
    return count * (count - 1);
}

// Every key surface in the plugin names pitches with sharps, and so do the
// score's chord symbols, as SheetSage2 writes them. Flat spellings are still
// accepted on the way in, because saved sessions and scores may carry them.
const char* const kYueySharpNames[] = { "C", "C#", "D", "D#", "E", "F",
                                        "F#", "G", "G#", "A", "A#", "B" };
const char* const kYueyFlatNames[] = { "C", "Db", "D", "Eb", "E", "F",
                                       "Gb", "G", "Ab", "A", "Bb", "B" };

juce::String yueyPitchName(int pitchClass)
{
    return juce::String(kYueySharpNames[((pitchClass % 12) + 12) % 12]);
}

// The score's K: line is the exception: it uses the one spelling SheetSage2
// gives each key, which is what yuey learned keys from. K:A#, K:D# and K:G#
// are keys no score uses, and yuey's MIDI export reads them as C major.
juce::String yueyAbcKey(int tonicPitchClass, bool minor)
{
    static const char* const major[] = { "C", "Db", "D", "Eb", "E", "F",
                                         "Gb", "G", "Ab", "A", "Bb", "B" };
    static const char* const minorKeys[] = { "Cm", "C#m", "Dm", "Ebm", "Em", "Fm",
                                             "F#m", "Gm", "G#m", "Am", "Bbm", "Bm" };
    const int index = ((tonicPitchClass % 12) + 12) % 12;
    return juce::String(minor ? minorKeys[index] : major[index]);
}

juce::String yueyChordName(int tonicPitchClass, const YueyScaffoldChord& chord)
{
    return yueyPitchName(tonicPitchClass + chord.semitonesAboveTonic) + chord.quality;
}

juce::String yueyKeyRoot(const juce::String& key)
{
    auto root = key.trim().upToFirstOccurrenceOf(" ", false, false).trim();
    // "Am" spells its quality onto the root; "A minor" does not.
    if (root.length() > 1 && root.endsWith("m")) root = root.dropLastCharacters(1);
    return root;
}

int yueyTonicPitchClass(const juce::String& key)
{
    const auto root = yueyKeyRoot(key);
    for (int i = 0; i < 12; ++i)
        if (root.equalsIgnoreCase(kYueySharpNames[i]) ||
            root.equalsIgnoreCase(kYueyFlatNames[i]))
            return i;
    return 0;
}


bool yueyKeyIsMinor(const juce::String& key)
{
    const auto clean = key.trim();
    return clean.containsIgnoreCase("minor") || clean.endsWith("m");
}

juce::String makeYueyScaffoldAbc(double bpm,
                                 const juce::String& key,
                                 const juce::String& meter,
                                 int bars,
                                 int variation,
                                 bool fractionalBpm = false,
                                 bool pairedSevens = false)  // see YueyScoreMeter.h; `meter` is then 7/8
{
    if (pairedSevens)
        bpm = yuey::sevensTempoFor(bpm);
    const bool minor = yueyKeyIsMinor(key);
    const int tonic = yueyTonicPitchClass(key);
    const auto& progressions = minor ? yueyMinorProgressions() : yueyMajorProgressions();
    const int sets = (int)progressions.size();
    const int pick = ((variation % (sets * (sets - 1))) + sets * (sets - 1)) % (sets * (sets - 1));
    const int verseSet = pick % sets;
    // A different set for the chorus, so the section markers mean something.
    const int chorusSet = (verseSet + 1 + pick / sets) % sets;

    auto meterParts = juce::StringArray::fromTokens(meter, "/", "");
    int num = meterParts.size() == 2 ? meterParts[0].getIntValue() : 4;
    int den = meterParts.size() == 2 ? meterParts[1].getIntValue() : 4;
    if (num <= 0) num = 4;
    if (den <= 0) den = 4;
    // L:1/16, so a bar is 16 sixteenths scaled by the meter.
    const int unitsPerBar = juce::jmax(1, 16 * num / den);
    const int total = juce::jlimit(1, 512, bars);

    juce::StringArray out;
    out.add("X:1");
    out.add("T:");
    out.add(pairedSevens ? juce::String("M:4/4") : "M:" + juce::String(num) + "/" + juce::String(den));
    out.add("L:1/16");
    out.add("Q:1/4=" + yuey::abcTempoText(juce::jlimit(20.0, 400.0, bpm), fractionalBpm));
    out.add("V: Vocal clef=treble name=\"Vocal Melody\" snm=\"Vocal\"");
    out.add("V: Ins clef=treble name=\"Ins Melody\" snm=\"Inst.\"");
    out.add("K:" + yueyAbcKey(tonic, minor));

    const juce::String restBar = "z" + juce::String(unitsPerBar) + "|";
    const auto addVoices = [&out](const juce::String& meter, const juce::String& vocal, const juce::String& ins)
    {
        out.add("V: Vocal");
        if (meter.isNotEmpty()) out.add(meter);
        out.add(vocal);
        out.add("V: Ins");
        if (meter.isNotEmpty()) out.add(meter);
        out.add(ins);
    };
    static const char* kSections[] = { "intro", "verse", "chorus", "outro" };

    int bar = 0;
    int block = 0;
    juce::String lastChord;
    // Each progression keeps its own place, so an eight-bar one plays through
    // across sections rather than restarting every four bars.
    int versePosition = 0;
    int chorusPosition = 0;
    while (bar < total)
    {
        const int n = juce::jmin(4, total - bar);
        // Intro first, outro last, verse and chorus alternating between.
        const char* section = kSections[0];
        if (block > 0)
            section = (bar + n >= total) ? kSections[3]
                                         : kSections[1 + (block % 2 == 0 ? 1 : 0)];
        const bool chorus = juce::String(section) == "chorus";
        const auto& set = progressions[(size_t)(chorus ? chorusSet : verseSet)];
        auto& position = chorus ? chorusPosition : versePosition;
        const int length = (int)set.size();

        out.add(juce::String("% ") + section);
        juce::String vocal, ins;
        for (int i = 0; i < n; ++i)
        {
            const int index = position++ % length;
            auto chord = yueyChordName(tonic, set[(size_t)index]);
            // A repeated chord is not a change, and it is the change that holds
            // the grid. Two sets can meet on the same chord at a section
            // boundary, so step to the next chord of the set instead.
            if (chord == lastChord)
                chord = yueyChordName(tonic, set[(size_t)((index + 1) % length)]);
            lastChord = chord;
            if (pairedSevens)
            {
                addVoices(bar + i > 0 ? "M:4/4" : "", "\"" + chord + "\"z16|", yuey::sevensBacking(chord, true));
                addVoices("M:3/4", "Z|", yuey::sevensBacking(chord, false));
                continue;
            }
            vocal << "\"" << chord << "\"" << restBar;
            ins << restBar;
        }
        if (!pairedSevens)
            addVoices({}, vocal, ins);
        bar += n;
        ++block;
    }
    return out.joinIntoString("\n") + "\n";
}

// The planning header carries "Q:1/4=95". Only the right-hand side is the
// tempo; the left is the beat unit the tempo counts, and we leave it alone.
double readAbcTempo(const juce::String& abc)
{
    juce::StringArray lines;
    lines.addLines(abc);
    for (const auto& raw : lines)
    {
        const auto line = raw.trim();
        if (!line.startsWith("Q:"))
            continue;
        const auto rhs = line.fromFirstOccurrenceOf("=", false, false).trim();
        if (rhs.isNotEmpty() && rhs.containsOnly("0123456789."))
            return rhs.getDoubleValue();
    }
    return 0.0;
}

// The server always emits melody_vocal and melody_instrumental keys, but their
// values are empty when that lane has no notes. Writing those out would hand
// the DAW a zero-byte .mid, so an empty value counts as absent.
// A rested lane still arrives as a structurally valid MIDI file: the server
// writes the header and an empty track rather than sending nothing. Offering
// that as a drag chip hands the DAW an empty clip, so ask the parser whether
// the lane actually plays anything.
bool midiHasNotes(const juce::MemoryBlock& bytes)
{
    if (bytes.getSize() == 0)
        return false;

    juce::MemoryInputStream stream(bytes, false);
    juce::MidiFile file;
    if (!file.readFrom(stream))
        return false;

    for (int trackIndex = 0; trackIndex < file.getNumTracks(); ++trackIndex)
    {
        const auto* track = file.getTrack(trackIndex);
        if (track == nullptr)
            continue;
        for (int eventIndex = 0; eventIndex < track->getNumEvents(); ++eventIndex)
            if (track->getEventPointer(eventIndex)->message.isNoteOn())
                return true;
    }
    return false;
}

const char* const kYueyMidiLanes[] = {
    "transcription.mid", "melody.mid", "melody_vocal.mid",
    "melody_instrumental.mid", "chords.mid"
};

int countYueyScoreBars(const juce::String& abc)
{
    juce::StringArray lines;
    lines.addLines(abc);
    bool instrumentalVoice = false;
    int bars = 0;
    for (const auto& raw : lines)
    {
        const auto line = raw.trim();
        if (line.startsWith("V:"))
        {
            instrumentalVoice = line.startsWithIgnoreCase("V: Ins");
            continue;
        }
        if (!instrumentalVoice)
            continue;
        for (const auto character : line)
            if (character == '|')
                ++bars;
    }
    return bars;
}
}

void Gary4juceAudioProcessorEditor::updateYueyEnablementSnapshot()
{
    updateAceMusicEnablementSnapshot();
    if (!yueyUI)
        return;

    const bool recordingAvailable = savedSamples > 0;
    const bool outputAvailable = hasOutputAudio;
    yueyUI->setAudioSourceAvailability(recordingAvailable, outputAvailable);

    const bool reachable = isServiceReachable(ServiceType::Yuey);
    const bool createReady = reachable && !currentYueyCreatePrompt.trim().isEmpty();
    // With midi chosen the source is the two slots, not the audio buffers; the audio-source state
    // the other models share is left as it is.
    const bool selectedSourceReady = currentYueyMidiSelected ? yueyMidiReady
        : (transformRecording ? recordingAvailable : outputAvailable);
    const bool remixReady = reachable && selectedSourceReady
        && !currentYueyRemixPrompt.trim().isEmpty();
    const bool continueReady = reachable && selectedSourceReady
        && !currentYueyContinuePrompt.trim().isEmpty();
    yueyUI->setGenerateButtonEnabled(createReady, remixReady, continueReady, isGenerating);

    if (reachable)
    {
        refreshYueyNaturalMax();
        // Fetch the pool alongside the ceiling, so the first roll is instant
        // rather than the click that starts a request.
        refreshYueyDicePrompts();
        refreshYueyStyles(false);
    }
}

void Gary4juceAudioProcessorEditor::sendToYuey()
{
    if (!yueyUI)
        return;
    if (!isServiceReachable(ServiceType::Yuey))
    {
        showStatusMessage("yuey not reachable - check connection first", 4000);
        return;
    }

    currentYueySubTab = yueyUI->getCurrentSubTab();
    currentYueyContinuationMethod = yueyUI->getContinuationMethod();
    currentYueyCreatePrompt = yueyUI->getCreatePrompt();
    currentYueyRemixPrompt = yueyUI->getRemixPrompt();
    currentYueyContinuePrompt = yueyUI->getContinuePrompt();
    currentYueyCreateInstrumental = yueyUI->getCreateInstrumental();
    currentYueyLetYueyPlan = yueyUI->getCreateLetYueyPlan();
    currentYueyRemixInstrumental = yueyUI->getRemixInstrumental();
    currentYueyBpm = yueyUI->getBpm();
    if (!juce::JUCEApplicationBase::isStandaloneApp() && audioProcessor.getCurrentBPM() > 0.0)
    {
        currentYueyBpm = audioProcessor.getCurrentBPM();
        yueyUI->setBpm(currentYueyBpm);
    }
    currentYueyKey = yueyUI->getKey();
    currentYueyMeter = yueyUI->getMeter();
    currentYueyFixedBars = yueyUI->getCreateFixedBars();
    currentYueyBars = yueyUI->getCreateBars();
    currentYueyContinueFixedBars = yueyUI->getContinueFixedBars();
    currentYueyContinueBars = yueyUI->getContinueBars();
    currentYueyTranscriptionMode = yueyUI->getTranscriptionMode();

    if (currentYueySubTab == YueyUI::SubTab::Create)
    {
        if (currentYueyCreatePrompt.trim().isEmpty())
        {
            showStatusMessage("add a yuey prompt first", 3000);
            return;
        }

        auto payload = makeYueySongPayload(currentYueyCreatePrompt,
                                            currentCareyLyrics,
                                            currentYueyCreateInstrumental,
        yueyAcceptsFlac ? "flac" : "wav");
        const bool noKey = currentYueyKey == "none";
        if (currentYueyLetYueyPlan)
        {
            // yuey composes the score first. Musically freer, but the cost is
            // whatever it decides the song's length is: measured between 42s
            // and over four minutes on the same prompt and seed, driven by
            // nothing but the tempo and key it is handed.
            //
            // The tempo is always the user's (in a host it is the project's).
            // With no key the header stops before K:, and yuey picks the key
            // itself, which it did validly in every plan measured.
            auto planning = std::make_unique<juce::DynamicObject>();
            planning->setProperty("bpm", juce::roundToInt(currentYueyBpm));
            planning->setProperty("key", noKey ? juce::String() : currentYueyKey);
            const auto meterParts = juce::StringArray::fromTokens(currentYueyMeter, "/", "");
            planning->setProperty("meter_numerator", meterParts.size() == 2 ? meterParts[0].getIntValue() : 4);
            planning->setProperty("meter_denominator", meterParts.size() == 2 ? meterParts[1].getIntValue() : 4);
            payload->setProperty("planning", juce::var(planning.release()));
            payload->setProperty("ending", currentYueyFixedBars ? "outro" : "natural");
            payload->setProperty("target_bars", currentYueyFixedBars ? currentYueyBars : 0);
            payload->setProperty("outro_bars", juce::jmin(4, currentYueyBars));
        }
        else if (noKey)
        {
            // No score and no plan: yuey writes freely from the prompt, as
            // upstream's "off" mode. Nothing carries the tempo but the prompt,
            // which nudges it rather than holding it.
            auto style = currentYueyCreatePrompt.trim();
            if (currentYueyCreateInstrumental)
            {
                // The server's instrumental mode needs a score, so say it the
                // way it would and send an ordinary job with nothing to sing.
                style = "Instrumental, no vocals, no singing, no humming. " + style;
                payload->setProperty("instrumental", false);
                payload->setProperty("lyrics", juce::String());
            }
            style << ", " << juce::roundToInt(currentYueyBpm) << " bpm";
            payload->setProperty("style", style);
            payload->setProperty("symbolic_mode", "off");
            const auto meterParts = juce::StringArray::fromTokens(currentYueyMeter, "/", "");
            const double quartersPerBar = meterParts.size() == 2 && meterParts[1].getIntValue() > 0
                ? 4.0 * meterParts[0].getIntValue() / meterParts[1].getIntValue() : 4.0;
            payload->setProperty("duration", juce::jmax(1, currentYueyBars) * quartersPerBar
                                                 * 60.0 / juce::jmax(20.0, currentYueyBpm));
        }
        else
        {
            // We write the score, so nothing is planned and nothing is fitted:
            // tempo, key, meter and bar count are exact by construction and the
            // render starts immediately. A written score always has a bar
            // count, so the natural-length option does not apply here.
            const int bars = juce::jmax(1, currentYueyBars);
            // Vary the progression between takes so repeated clicks are not
            // the same four chords. The score comes back with the render, so
            // anything worth keeping can still be edited and re-rendered.
            currentYueyScaffoldVariation = juce::Random::getSystemRandom().nextInt(
                yueyScaffoldVariationCount(yueyKeyIsMinor(currentYueyKey)));
            payload->setProperty("abc", makeYueyScaffoldAbc(currentYueyBpm,
                                                            currentYueyKey,
                                                            currentYueyMeter,
                                                            bars,
                                                            currentYueyScaffoldVariation));
            // melody, not full: the chord grid is an anchor, not a transcript
            // the render has to match note for note.
            payload->setProperty("symbolic_mode", "melody");
        }
        payload->setProperty("seed", yueyUI != nullptr ? yueyUI->getSeed() : -1);
        addYueyStyle(*payload);
        addYueySampling(*payload, currentYueyLetYueyPlan);

        submitSongJson("/generate", juce::JSON::toString(juce::var(payload.get())),
                        ActiveOp::YueyGenerate, "creating with yuey");
        return;
    }

    const bool remixing = currentYueySubTab == YueyUI::SubTab::Remix;
    const auto& sourcePrompt = remixing ? currentYueyRemixPrompt : currentYueyContinuePrompt;
    if (sourcePrompt.trim().isEmpty())
    {
        showStatusMessage(remixing ? "add a yuey remix prompt first"
                                    : "add a yuey continuation prompt first", 3000);
        return;
    }
    // No lyrics is a legitimate request, not a mistake. The backend only
    // rejects lyrics *with* instrumental, never their absence, and yuey left to
    // sing whatever it likes is something people ask for on purpose.
    const auto* remixStyle = activeYueyStyle();
    if (!currentYueyRemixInstrumental && (remixStyle == nullptr || !remixStyle->requiresCompanion)
        && currentCareyLyrics.trim().isEmpty())
        showStatusMessage("no lyrics - yuey will sing whatever it likes", 4000);

    // A midi source is already a score: nothing to load, nothing to transcribe.
    if (currentYueyMidiSelected)
    {
        sendYueyMidi(remixing);
        return;
    }

    const auto sourceFile = transformRecording ? getGaryBufferFile() : getGaryOutputFile();
    if (!validateAudioDurationForModel(sourceFile, 240.0, "yuey"))
        return;
    if (!yueySourceFitsBackend(sourceFile, remixing))
        return;
    juce::MemoryBlock audioBytes;
    if (!sourceFile.existsAsFile() || !sourceFile.loadFileAsData(audioBytes) || audioBytes.getSize() == 0)
    {
        showStatusMessage(transformRecording
            ? "save a recording before asking yuey to use it"
            : "generate or load output audio before asking yuey to use it", 5000);
        return;
    }
    const auto encodedAudio = juce::Base64::toBase64(audioBytes.getData(), audioBytes.getSize());

    if (remixing || currentYueyContinuationMethod == YueyUI::ContinuationMethod::Score)
    {
        // /cover owns its transcription tempo. Split the same work into two
        // existing requests so the recovered score can follow our target tempo.
        yueyTranscriptionBpm = currentYueyBpm;
        juce::DynamicObject::Ptr transcription = new juce::DynamicObject();
        transcription->setProperty("audio_data", encodedAudio);
        transcription->setProperty("transcription_mode", currentYueyTranscriptionMode);
        submitSongJson("/transcribe", juce::JSON::toString(juce::var(transcription.get())),
                        remixing ? ActiveOp::YueyRemixTranscribe : ActiveOp::YueyScoreTranscribe,
                        remixing ? "transcribing score for remix" : "transcribing score for continuation");
        return;
    }

    auto payload = makeYueySongPayload(currentYueyContinuePrompt,
                                        currentCareyLyrics,
                                        currentYueyRemixInstrumental,
        yueyAcceptsFlac ? "flac" : "wav");
    payload->setProperty("audio_data", encodedAudio);
    // The audio continuation endpoint still needs a full-score companion plan,
    // but that is an implementation detail rather than a user choice.
    payload->setProperty("transcription_mode", "full");
    payload->setProperty("continuation_bars", currentYueyContinueFixedBars
        ? currentYueyContinueBars : 0);
    payload->setProperty("use_continuation_adapter", true);
    payload->setProperty("seed", yueyUI != nullptr ? yueyUI->getSeed() : -1);
    addYueySampling(*payload, false);
    submitSongJson("/continue", juce::JSON::toString(juce::var(payload.get())),
                    ActiveOp::YueyContinue, "continuing from source audio");
}

void Gary4juceAudioProcessorEditor::continueYueyFromTranscription(const juce::String& abc,
                                                                  const juce::String& symbolicMode,
                                                                  bool adoptPlan)
{
    if (abc.trim().isEmpty())
    {
        handleGenerationFailure("score continuation failed: transcription returned no score");
        return;
    }

    const auto renderAbc = adoptPlan ? retimeAbcTempo(abc,
        juce::JUCEApplicationBase::isStandaloneApp() ? yueyTranscriptionBpm : effectiveYueyBpm()) : abc;
    auto payload = makeYueySongPayload(currentYueyContinuePrompt,
                                        currentCareyLyrics,
                                        currentYueyRemixInstrumental,
        yueyAcceptsFlac ? "flac" : "wav");
    payload->setProperty("abc_prefix", renderAbc);
    if (symbolicMode.isNotEmpty())
        payload->setProperty("symbolic_mode", symbolicMode);
    if (currentYueyContinueFixedBars)
    {
        const int sourceBars = countYueyScoreBars(abc);
        if (sourceBars <= 0)
        {
            handleGenerationFailure("score continuation failed: could not count the transcribed bars");
            return;
        }
        payload->setProperty("ending", "outro");
        payload->setProperty("target_bars", sourceBars + currentYueyContinueBars);
        payload->setProperty("outro_bars", juce::jmin(4, currentYueyContinueBars));
    }
    else
    {
        payload->setProperty("ending", "natural");
        payload->setProperty("target_bars", 0);
    }
    payload->setProperty("seed", yueyUI != nullptr ? yueyUI->getSeed() : -1);
    addYueyStyle(*payload);
    addYueySampling(*payload, true);

    if (adoptPlan)
        applyYueyPlanMetadata(renderAbc);
    submitSongJson("/generate", juce::JSON::toString(juce::var(payload.get())),
                    ActiveOp::YueyContinue,
                    adoptPlan ? "continuing from transcribed score" : "continuing from your midi");
}

void Gary4juceAudioProcessorEditor::remixYueyFromTranscription(const juce::String& abc)
{
    if (abc.trim().isEmpty())
    {
        handleGenerationFailure("remix failed: transcription returned no score");
        return;
    }
    const auto renderAbc = retimeAbcTempo(abc,
        juce::JUCEApplicationBase::isStandaloneApp() ? yueyTranscriptionBpm : effectiveYueyBpm());
    auto payload = makeYueySongPayload(currentYueyRemixPrompt, currentCareyLyrics,
                                     currentYueyRemixInstrumental, yueyAcceptsFlac ? "flac" : "wav");
    payload->setProperty("abc", renderAbc);
    payload->setProperty("symbolic_mode", currentYueyTranscriptionMode == "full" ? "full" : "melody");
    payload->setProperty("seed", yueyUI != nullptr ? yueyUI->getSeed() : -1);
    addYueyStyle(*payload);
    addYueySampling(*payload, false);
    applyYueyPlanMetadata(renderAbc);
    submitSongJson("/generate", juce::JSON::toString(juce::var(payload.get())),
                  ActiveOp::YueyRemix, "remixing from transcribed score");
}

// ---------------------------------------------------------------------------
// MIDI as a source for remix and continue
//
// The tab's two slots hold a melody file and a chords file. Either may be empty; one that was
// refused doesn't count. Whatever is usable becomes the score, converted here, so there is no
// transcription and no new backend API: remix sends it to /generate as a complete abc, and
// continue as the abc_prefix the planner extends.

namespace
{
// "6/8" -> 6 and 8. The tab's meter box is always a fraction.
void parseMeter(const juce::String& meter, int& numerator, int& denominator)
{
    const auto parts = juce::StringArray::fromTokens(meter, "/", "");
    numerator = parts.size() == 2 ? parts[0].getIntValue() : 4;
    denominator = parts.size() == 2 ? parts[1].getIntValue() : 4;
    if (numerator <= 0 || denominator <= 0)
    {
        numerator = 4;
        denominator = 4;
    }
}

}  // namespace

void Gary4juceAudioProcessorEditor::readYueyMidi(YueyMidiInput& input, const juce::File& file)
{
    input = YueyMidiInput {};
    input.file = file;  // kept even when it is refused, so the slot has something to point at
    const auto result = yueymidi::readInputFile(file);
    input.read = result.ok;
    input.clip = result.clip;
    input.error = result.error;
}

int Gary4juceAudioProcessorEditor::effectiveYueyBpm()
{
    return yueyUI != nullptr ? effectiveSongBpm(*yueyUI) : juce::jmax(1, juce::roundToInt(currentYueyBpm));
}

int Gary4juceAudioProcessorEditor::effectiveSongBpm(const YueyUI& ui)
{
    // Inside a host the project owns the tempo; standalone it is the tab's tempo control.
    const bool hostOwnsTempo = !juce::JUCEApplicationBase::isStandaloneApp()
        && audioProcessor.getCurrentBPM() > 0.0;
    const double bpm = hostOwnsTempo ? audioProcessor.getCurrentBPM() : ui.getBpm();
    return juce::jmax(1, juce::roundToInt(bpm));
}

void Gary4juceAudioProcessorEditor::loadYueyMidiFile(YueyUI::MidiLane lane, const juce::File& file)
{
    readYueyMidi(lane == YueyUI::MidiLane::Melody ? yueyMidiMelody : yueyMidiChords, file);
    refreshYueyMidi();
    persistEditorState();
}

void Gary4juceAudioProcessorEditor::clearYueyMidi(YueyUI::MidiLane lane)
{
    (lane == YueyUI::MidiLane::Melody ? yueyMidiMelody : yueyMidiChords) = YueyMidiInput {};
    refreshYueyMidi();
    persistEditorState();
}

void Gary4juceAudioProcessorEditor::restoreYueyMidi()
{
    for (auto* input : { &yueyMidiMelody, &yueyMidiChords })
    {
        const auto file = input->file;
        if (file != juce::File())
            readYueyMidi(*input, file);
        else
            *input = YueyMidiInput {};
    }
    refreshYueyMidi();
}

void Gary4juceAudioProcessorEditor::refreshYueyMidi()
{
    // Both tabs offer the same two files, each at its own tempo and meter.
    yueyMidiSummaryBpm = effectiveYueyBpm();
    yueyMidiReady = yueyUI != nullptr && showYueyMidi(*yueyUI);
    aceMusicMidiReady = aceMusicUI != nullptr && showYueyMidi(*aceMusicUI);
    updateYueyEnablementSnapshot();
}

bool Gary4juceAudioProcessorEditor::showYueyMidi(YueyUI& ui)
{
    const int bpm = effectiveSongBpm(ui);
    int meterNumerator = 4, meterDenominator = 4;
    parseMeter(ui.getMeter(), meterNumerator, meterDenominator);

    // What each lane makes on its own. This is what a slot's summary and its error come from, and
    // it is what decides whether the lane counts as populated.
    const auto show = [&](YueyUI::MidiLane lane, const YueyMidiInput& input)
    {
        yueymidi::Score alone;
        if (input.read)
            alone = lane == YueyUI::MidiLane::Melody
                ? yueymidi::buildScore(&input.clip, nullptr, bpm, meterNumerator, meterDenominator)
                : yueymidi::buildScore(nullptr, &input.clip, bpm, meterNumerator, meterDenominator);
        const bool usable = input.read && alone.ok;
        if (input.file == juce::File())
            ui.showMidiEmpty(lane);
        else if (usable)
            ui.showMidiLoaded(lane, input.file, yueymidi::summaryText(alone, bpm));
        else
            ui.showMidiInvalid(lane, input.file, input.read ? juce::String(alone.error) : input.error);
        return usable;
    };
    const bool melody = show(YueyUI::MidiLane::Melody, yueyMidiMelody);
    const bool chords = show(YueyUI::MidiLane::Chords, yueyMidiChords);

    // Two usable lanes also have to agree with each other: same length, same meter. The importer
    // reports a mismatch rather than cropping one to fit or repeating the shorter.
    juce::String note;
    bool ready = melody || chords;
    if (melody && chords)
    {
        const auto together = yueymidi::buildScore(&yueyMidiMelody.clip, &yueyMidiChords.clip, bpm,
                                                    meterNumerator, meterDenominator);
        if (!together.ok)
        {
            note = together.error;
            ready = false;
        }
    }
    ui.setMidiNote(note);
    return ready;
}

bool Gary4juceAudioProcessorEditor::buildYueyMidiScore(const YueyUI& ui, yueymidi::Score& score,
                                                       juce::String& error)
{
    const int bpm = effectiveSongBpm(ui);
    int meterNumerator = 4, meterDenominator = 4;
    parseMeter(ui.getMeter(), meterNumerator, meterDenominator);

    // Only a lane that converts on its own is used; one that was refused stays out of the score.
    auto usable = [&](const YueyMidiInput& input, bool melody) -> const yueymidi::Clip*
    {
        if (!input.read)
            return nullptr;
        const auto alone = melody ? yueymidi::buildScore(&input.clip, nullptr, bpm, meterNumerator, meterDenominator)
                                  : yueymidi::buildScore(nullptr, &input.clip, bpm, meterNumerator, meterDenominator);
        return alone.ok ? &input.clip : nullptr;
    };
    const auto* melody = usable(yueyMidiMelody, true);
    const auto* chords = usable(yueyMidiChords, false);
    if (melody == nullptr && chords == nullptr)
    {
        error = "add a melody or chords file first";
        return false;
    }
    score = yueymidi::buildScore(melody, chords, bpm, meterNumerator, meterDenominator);
    if (!score.ok)
        error = score.error;
    return score.ok;
}

void Gary4juceAudioProcessorEditor::sendYueyMidi(bool remixing)
{
    yueymidi::Score score;
    juce::String error;
    if (yueyUI == nullptr || !buildYueyMidiScore(*yueyUI, score, error))
    {
        showStatusMessage("midi: " + error, 6000);
        return;
    }

    // Chord symbols only condition the render in full mode; a melody alone can use melody mode. The
    // backend may still force full when the instrumental adapter is loaded.
    const juce::String symbolicMode = score.hasChords ? "full" : "melody";
    const juce::String abc(score.abc);

    if (!remixing)
    {
        // The existing score continuation, fed our score instead of a transcription: the whole
        // expanded piece is rendered afresh. The key is always C here, so the tab's is left alone.
        continueYueyFromTranscription(abc, symbolicMode, false);
        return;
    }

    auto payload = makeYueySongPayload(currentYueyRemixPrompt, currentCareyLyrics, currentYueyRemixInstrumental,
                                       yueyAcceptsFlac ? "flac" : "wav");
    payload->setProperty("abc", abc);  // never together with abc_prefix
    payload->setProperty("symbolic_mode", symbolicMode);
    payload->setProperty("seed", yueyUI != nullptr ? yueyUI->getSeed() : -1);
    addYueyStyle(*payload);
    addYueySampling(*payload, false);
    submitSongJson("/generate", juce::JSON::toString(juce::var(payload.get())),
                   ActiveOp::YueyRemix, "rendering your midi");
}

// ---------------------------------------------------------------------------
// ACE Music
//
// The same tab as yuey under a different model: the score, midi and prompt all
// work alike. What differs is the request. ACE Music renders to a length in
// seconds and takes fractional tempos. Remix and score continuation are the
// same two steps yuey's are: /transcribe, then /generate.

namespace
{
// Longer than this and the server refuses the render.
constexpr double kAceMusicMaximumSeconds = 600.0;
// What the server lets a natural length run to when it does not say.
constexpr double kAceMusicNaturalCeiling = 120.0;
// The most source audio the audio continuation takes when the server does not say.
constexpr double kAceMusicOlderAudioSourceSeconds = 40.0;

void setAceMusicLength(juce::DynamicObject& payload, double seconds)
{
    payload.setProperty("target_duration", seconds);
    payload.setProperty("max_duration", seconds);
}
}  // namespace

bool Gary4juceAudioProcessorEditor::isAceMusicOp(ActiveOp operation)
{
    switch (operation)
    {
        case ActiveOp::AceMusicGenerate:
        case ActiveOp::AceMusicRemix:
        case ActiveOp::AceMusicContinue:
        case ActiveOp::AceMusicRemixTranscribe:
        case ActiveOp::AceMusicScoreTranscribe:
            return true;
        default:
            return false;
    }
}

void Gary4juceAudioProcessorEditor::updateAceMusicEnablementSnapshot()
{
    if (!aceMusicUI)
        return;

    const bool recordingAvailable = savedSamples > 0;
    aceMusicUI->setAudioSourceAvailability(recordingAvailable, hasOutputAudio);

    const bool ready = isServiceReachable(ServiceType::AceMusic) && aceMusicUI->getCreatePrompt().isNotEmpty();
    const bool sourceReady = aceMusicUI->getMidiSourceSelected() ? aceMusicMidiReady
        : (transformRecording ? recordingAvailable : hasOutputAudio);
    aceMusicUI->setGenerateButtonEnabled(ready, ready && sourceReady, ready && sourceReady, isGenerating);
}

void Gary4juceAudioProcessorEditor::setAceMusicPrompt(const juce::String& text)
{
    if (!aceMusicUI)
        return;
    // One prompt for create, remix and continue, as on the yuey tab.
    aceMusicUI->setCreatePrompt(text);
    aceMusicUI->setRemixPrompt(text);
    aceMusicUI->setContinuePrompt(text);
    updateAceMusicEnablementSnapshot();
}

juce::var Gary4juceAudioProcessorEditor::saveAceMusicState() const
{
    if (!aceMusicUI)
        return pendingAceMusicState;
    const auto& ui = *aceMusicUI;
    juce::DynamicObject::Ptr state = new juce::DynamicObject();
    state->setProperty("tab", static_cast<int>(ui.getCurrentSubTab()));
    state->setProperty("prompt", ui.getCreatePrompt());
    state->setProperty("instrumental", ui.getCreateInstrumental());
    state->setProperty("remixInstrumental", ui.getRemixInstrumental());
    state->setProperty("plan", ui.getCreateLetYueyPlan());
    state->setProperty("bpm", ui.getBpm());
    state->setProperty("key", ui.getKey());
    state->setProperty("meter", ui.getMeter());
    state->setProperty("fixedBars", ui.getCreateFixedBars());
    state->setProperty("bars", ui.getCreateBars());
    state->setProperty("continueFixedBars", ui.getContinueFixedBars());
    state->setProperty("continueBars", ui.getContinueBars());
    state->setProperty("audioContinuation", ui.getContinuationMethod() == YueyUI::ContinuationMethod::Audio);
    state->setProperty("midiSelected", ui.getMidiSourceSelected());
    state->setProperty("useSeed", ui.getUseSeedEnabled());
    state->setProperty("seedText", ui.getSeedText());
    state->setProperty("lastSeed", ui.getLastSeed());
    return juce::var(state.get());
}

void Gary4juceAudioProcessorEditor::restoreAceMusicState(const juce::var& saved)
{
    if (!aceMusicUI)
    {
        pendingAceMusicState = saved;
        return;
    }
    const auto* state = saved.getDynamicObject();
    if (state == nullptr)
        return;  // a session from before ACE Music keeps the tab's own defaults

    auto& ui = *aceMusicUI;
    const auto read = [state](const char* name, const juce::var& fallback)
    {
        return state->hasProperty(name) ? state->getProperty(name) : fallback;
    };
    setAceMusicPrompt(read("prompt", juce::String()).toString());
    ui.setCreateInstrumental(static_cast<bool>(read("instrumental", ui.getCreateInstrumental())));
    ui.setRemixInstrumental(static_cast<bool>(read("remixInstrumental", ui.getRemixInstrumental())));
    ui.setCreateLetYueyPlan(static_cast<bool>(read("plan", ui.getCreateLetYueyPlan())));
    ui.setBpm(static_cast<double>(read("bpm", ui.getBpm())));
    ui.setKey(read("key", ui.getKey()).toString());
    ui.setMeter(read("meter", ui.getMeter()).toString());
    ui.setCreateLength(static_cast<bool>(read("fixedBars", ui.getCreateFixedBars())),
                       static_cast<int>(read("bars", ui.getCreateBars())));
    ui.setContinueLength(static_cast<bool>(read("continueFixedBars", ui.getContinueFixedBars())),
                         static_cast<int>(read("continueBars", ui.getContinueBars())));
    ui.setContinuationMethod(static_cast<bool>(read("audioContinuation", false))
        ? YueyUI::ContinuationMethod::Audio : YueyUI::ContinuationMethod::Score);
    ui.setLastSeed(read("lastSeed", juce::String()).toString());
    ui.setSeedState(static_cast<bool>(read("useSeed", false)), read("seedText", juce::String()).toString());
    ui.setMidiSourceSelected(static_cast<bool>(read("midiSelected", false)));
    ui.setCurrentSubTab(static_cast<YueyUI::SubTab>(juce::jlimit(0, 2, static_cast<int>(read("tab", 0)))));
}

juce::DynamicObject::Ptr Gary4juceAudioProcessorEditor::makeAceMusicPayload() const
{
    juce::DynamicObject::Ptr payload = new juce::DynamicObject();
    payload->setProperty("prompt", aceMusicJob.prompt);
    payload->setProperty("instrumental", aceMusicJob.instrumental);
    if (!aceMusicJob.instrumental && aceMusicJob.lyrics.isNotEmpty())
    {
        payload->setProperty("lyrics", aceMusicJob.lyrics);
        payload->setProperty("language", aceMusicJob.language);
    }
    payload->setProperty("seed", aceMusicJob.seed);
    return payload;
}

// What the tab says now. Remix and score continuation transcribe first, and
// the render that follows uses these rather than whatever was changed since.
void Gary4juceAudioProcessorEditor::readAceMusicJob(YueyUI::SubTab tab)
{
    auto& ui = *aceMusicUI;
    if (!juce::JUCEApplicationBase::isStandaloneApp() && audioProcessor.getCurrentBPM() > 0.0)
        ui.setBpm(audioProcessor.getCurrentBPM());

    AceMusicJob job;
    job.prompt = ui.getCreatePrompt();
    job.lyrics = currentCareyLyrics.trim();
    job.language = currentCareyLanguage;
    job.instrumental = tab == YueyUI::SubTab::Create ? ui.getCreateInstrumental() : ui.getRemixInstrumental();
    job.seed = ui.getSeed();
    job.bpm = ui.getBpm();
    job.naturalLength = tab == YueyUI::SubTab::Create ? ui.createsNaturalLength()
        : tab == YueyUI::SubTab::Continue && !ui.getContinueFixedBars();
    job.bars = tab == YueyUI::SubTab::Create ? ui.getCreateBars() : ui.getContinueBars();
    parseMeter(ui.getMeter(), job.meterNumerator, job.meterDenominator);
    aceMusicJob = std::move(job);
}

void Gary4juceAudioProcessorEditor::sendToAceMusic()
{
    if (!aceMusicUI || isGenerating)
        return;
    if (!isServiceReachable(ServiceType::AceMusic))
    {
        showStatusMessage("ACE Music not reachable - check connection first", 4000);
        return;
    }
    auto& ui = *aceMusicUI;
    const auto tab = ui.getCurrentSubTab();
    readAceMusicJob(tab);
    if (aceMusicJob.prompt.isEmpty())
    {
        showStatusMessage("add an ACE Music prompt first", 3000);
        return;
    }
    if (aceMusicJob.bpm < 20.0 || aceMusicJob.bpm > 400.0)
    {
        showStatusMessage("ACE Music needs a tempo between 20 and 400 bpm", 4000);
        return;
    }
    if (!aceMusicJob.instrumental && aceMusicJob.lyrics.isEmpty())
        showStatusMessage("no lyrics - ACE Music has no words to sing", 4000);

    const double barSeconds = 240.0 * aceMusicJob.meterNumerator / (aceMusicJob.meterDenominator * aceMusicJob.bpm);

    if (tab == YueyUI::SubTab::Create)
    {
        auto payload = makeAceMusicPayload();
        const auto key = ui.getKey();
        const bool noKey = ui.isKeyNone();
        // Its own plans come out in 4/4, so sevens always start from our chords.
        const bool sevens = aceMusicJob.meterNumerator == 7 && aceMusicJob.meterDenominator == 8;
        if (sevens && noKey)
        {
            showStatusMessage("pick a key for 7/8 - ACE Music needs a written score to play it", 5000);
            return;
        }
        if (sevens && aceMusicJob.bpm > 200.0)
        {
            showStatusMessage("7/8 with ACE Music goes up to 200 bpm", 4000);
            return;
        }
        const bool planning = ui.getCreateLetYueyPlan() && !sevens;
        if (sevens)
            aceMusicJob.naturalLength = false;
        if (!planning && !noKey)
        {
            // We write the score, as on the yuey tab: chords over rests, so the
            // render starts at once and the melody stays the model's own.
            const int variation = juce::Random::getSystemRandom().nextInt(
                yueyScaffoldVariationCount(yueyKeyIsMinor(key)));
            payload->setProperty("abc", makeYueyScaffoldAbc(aceMusicJob.bpm, key, ui.getMeter(),
                                                            aceMusicJob.bars, variation, true, sevens));
        }
        else
        {
            payload->setProperty("bpm", aceMusicJob.bpm);
            payload->setProperty("meter", aceMusicJob.meterNumerator);
            payload->setProperty("meter_denominator", aceMusicJob.meterDenominator);
            if (!noKey)
                payload->setProperty("key", key);
            if (planning)
                payload->setProperty("generate_score", true);
        }
        std::optional<double> naturalSource;
        if (aceMusicJob.naturalLength)
            naturalSource = 0.0;
        else
        {
            const double written = sevens ? yuey::sevensTempoFor(aceMusicJob.bpm) / 2.0 : aceMusicJob.bpm;
            const double seconds = aceMusicJob.bars * barSeconds * aceMusicJob.bpm / written;
            if (seconds > kAceMusicMaximumSeconds)
            {
                showStatusMessage("that many bars is over ACE Music's 10 minute limit", 5000);
                return;
            }
            setAceMusicLength(*payload, seconds);
        }
        submitSongJson("/generate", juce::JSON::toString(juce::var(payload.get())),
                       ActiveOp::AceMusicGenerate, "creating with ACE Music", naturalSource);
        return;
    }

    const bool remixing = tab == YueyUI::SubTab::Remix;

    // A midi source is already a score: nothing to load, nothing to transcribe.
    if (ui.getMidiSourceSelected())
    {
        yueymidi::Score score;
        juce::String error;
        if (!buildYueyMidiScore(ui, score, error))
        {
            showStatusMessage("midi: " + error, 6000);
            return;
        }
        aceMusicJob.fromMidi = true;
        renderAceMusicScore(juce::String(score.abc), !remixing);
        return;
    }

    const bool continuingAudio = !remixing && ui.getContinuationMethod() == YueyUI::ContinuationMethod::Audio;
    const auto source = transformRecording ? getGaryBufferFile() : getGaryOutputFile();
    if (!source.existsAsFile())
    {
        showStatusMessage(transformRecording
            ? "save a recording before asking ACE Music to use it"
            : "generate or load output audio before asking ACE Music to use it", 5000);
        return;
    }
    juce::AudioFormatManager formats;
    formats.registerBasicFormats();
    const std::unique_ptr<juce::AudioFormatReader> reader(formats.createReaderFor(source));
    if (reader == nullptr || reader->sampleRate <= 0.0 || reader->lengthInSamples <= 0)
    {
        showStatusMessage("could not read ACE Music source audio", 5000);
        return;
    }
    const double sourceSeconds = static_cast<double>(reader->lengthInSamples) / reader->sampleRate;
    if (continuingAudio && (sourceSeconds > YueyUI::kAceMusicMaximumAudioSourceSeconds || reader->numChannels > 2))
    {
        showStatusMessage("audio continuation needs a mono or stereo source up to "
                          + juce::String(juce::roundToInt(YueyUI::kAceMusicMaximumAudioSourceSeconds))
                          + " seconds - crop it, or continue from the score", 6000);
        return;
    }
    const double addedSeconds = continuingAudio && !aceMusicJob.naturalLength ? aceMusicJob.bars * barSeconds : 0.0;
    // Base64 must fit the server's 64 MiB JSON limit with room for the prompt and lyrics.
    if (sourceSeconds + addedSeconds > kAceMusicMaximumSeconds || source.getSize() > 47 * 1024 * 1024)
    {
        showStatusMessage("select a shorter source or fewer continuation bars", 5000);
        return;
    }
    juce::MemoryBlock audio;
    if (!source.loadFileAsData(audio) || audio.isEmpty())
    {
        showStatusMessage("could not load ACE Music source audio", 5000);
        return;
    }
    const auto encodedAudio = juce::Base64::toBase64(audio.getData(), audio.getSize());

    if (!continuingAudio)
    {
        juce::DynamicObject::Ptr transcription = new juce::DynamicObject();
        transcription->setProperty("audio_data", encodedAudio);
        submitSongJson("/transcribe", juce::JSON::toString(juce::var(transcription.get())),
                       remixing ? ActiveOp::AceMusicRemixTranscribe : ActiveOp::AceMusicScoreTranscribe,
                       remixing ? "transcribing score for remix" : "transcribing score for continuation");
        return;
    }

    auto payload = makeAceMusicPayload();
    payload->setProperty("audio_data", encodedAudio);
    payload->setProperty("continuation_method", "audio");
    if (!aceMusicJob.naturalLength)
        setAceMusicLength(*payload, sourceSeconds + addedSeconds);
    submitSongJson("/continue", juce::JSON::toString(juce::var(payload.get())),
                   ActiveOp::AceMusicContinue, "continuing from source audio",
                   aceMusicJob.naturalLength ? std::optional<double>(sourceSeconds) : std::nullopt,
                   sourceSeconds);
}

// The second step of a remix or score continuation, and the only one for midi:
// the score at our tempo, rendered as it is or extended first.
void Gary4juceAudioProcessorEditor::renderAceMusicScore(const juce::String& source, bool continuing)
{
    const juce::String job = continuing ? "score continuation" : "remix";
    if (source.trim().isEmpty())
    {
        handleGenerationFailure(job + " failed: transcription returned no score");
        return;
    }
    const auto abc = retimeAbcTempo(source, aceMusicJob.bpm, true);
    const auto length = yuey::readScoreShape(abc);
    const double seconds = length.seconds();
    if (seconds <= 0.0 || length.bars <= 0)
    {
        handleGenerationFailure(job + " failed: could not count the score's bars");
        return;
    }
    const double added = continuing && !aceMusicJob.naturalLength
        ? aceMusicJob.bars * seconds / length.bars : 0.0;
    if (seconds + added > kAceMusicMaximumSeconds)
    {
        handleGenerationFailure(job + " failed: at this tempo it is over ACE Music's 10 minute limit");
        return;
    }

    auto payload = makeAceMusicPayload();
    payload->setProperty(continuing ? "abc_prefix" : "abc", abc);
    const bool natural = continuing && aceMusicJob.naturalLength;
    if (!natural)
        setAceMusicLength(*payload, seconds + added);
    submitSongJson("/generate", juce::JSON::toString(juce::var(payload.get())),
                   continuing ? ActiveOp::AceMusicContinue : ActiveOp::AceMusicRemix,
                   aceMusicJob.fromMidi ? (continuing ? "continuing from your midi" : "rendering your midi")
                       : continuing ? "continuing from transcribed score" : "remixing from transcribed score",
                   natural ? std::optional<double>(seconds) : std::nullopt);
}

void Gary4juceAudioProcessorEditor::applyAceMusicPlanMetadata(const juce::String& abc)
{
    // A midi score is always written in C, which says nothing about its key.
    if (!aceMusicUI || aceMusicJob.fromMidi || abc.trim().isEmpty())
        return;
    const bool hostOwnsTempo = !juce::JUCEApplicationBase::isStandaloneApp()
        && audioProcessor.getCurrentBPM() > 0.0;
    aceMusicUI->applyPlanMetadata(abc, !hostOwnsTempo);
    if (aceMusicUI->getMidiSourceSelected())
        refreshYueyMidi();
}

void Gary4juceAudioProcessorEditor::submitSongJson(const juce::String& endpoint,
                                                   const juce::String& json,
                                                   ActiveOp operation,
                                                   const juce::String& activity,
                                                   std::optional<double> naturalSourceSeconds,
                                                   double audioSourceSeconds)
{
    const bool aceMusic = isAceMusicOp(operation);
    editedScoreTempo = 0.0;  // the score editor sets it again once this returns
    if (aceMusic)
        aceMusicHasProgress = false;
    const auto service = aceMusic ? ServiceType::AceMusic : ServiceType::Yuey;
    const juce::String name = aceMusic ? "ACE Music" : "yuey";
    const auto requestUrl = getServiceUrl(service, endpoint);
    const auto request = juce::JSON::parse(json);
    const auto* requestObject = request.getDynamicObject();
    const bool needsValidatedPlanning = aceMusic && requestObject
        && static_cast<bool>(requestObject->getProperty("generate_score"));
    const auto propsUrl = aceMusic ? getServiceUrl(service, "/props") : juce::String();
    const bool usingLocalhost = audioProcessor.getIsUsingLocalhost();
    setActiveOp(operation);
    isGenerating = true;
    isCurrentlyQueued = true;
    generationProgress = 0;
    lastKnownProgress = 0;
    targetProgress = 0;
    smoothProgressAnimation = false;
    audioProcessor.setUndoTransformAvailable(false);
    audioProcessor.setRetryAvailable(false);
    updateAllGenerationButtonStates();
    showStatusMessage(activity + "...", 3000);
    repaint();

    const auto generationToken = beginGenerationAsyncWork();
    if (!naturalSourceSeconds)
        captureGenerationRequest(generationToken, aceMusic ? "acemusic" : "yuey", endpoint, request);
    const std::weak_ptr<std::atomic<bool>> asyncAlive = editorAsyncAlive;
    auto* editor = this;

    juce::Thread::launch([asyncAlive, editor, generationToken, requestUrl, propsUrl, json, activity, name,
                          usingLocalhost, needsValidatedPlanning, naturalSourceSeconds, audioSourceSeconds,
                          request, endpoint]()
    {
        juce::String responseText;
        juce::String validationError;
        auto postBody = json;
        double naturalCeiling = kAceMusicNaturalCeiling;
        double reportedCeiling = -1.0;
        int statusCode = 0;
        bool durationSupported = propsUrl.isEmpty();
        bool planningSupported = !needsValidatedPlanning;
        try
        {
            auto options = juce::URL::InputStreamOptions(juce::URL::ParameterHandling::inAddress)
                .withConnectionTimeoutMs(20000)
                .withStatusCode(&statusCode)
                .withExtraHeaders("Content-Type: application/json\r\nAccept: application/json");
            if (propsUrl.isNotEmpty())
            {
                if (auto stream = ServiceRequests::open(juce::URL(propsUrl), options))
                {
                    const auto props = juce::JSON::parse(stream->readEntireStreamAsString());
                    if (const auto* object = props.getDynamicObject())
                    {
                        durationSupported = static_cast<bool>(object->getProperty("separate_duration_limits"));
                        planningSupported = !needsValidatedPlanning
                            || static_cast<bool>(object->getProperty("validated_score_planning"));
                        const auto declaredCeiling = static_cast<double>(object->getProperty("natural_max_seconds"));
                        if (declaredCeiling >= kAceMusicNaturalCeiling && declaredCeiling <= kAceMusicMaximumSeconds)
                            naturalCeiling = reportedCeiling = declaredCeiling;
                        const auto declaredSource = static_cast<double>(object->getProperty("audio_source_max_seconds"));
                        const auto sourceLimit = declaredSource > 0.0 ? declaredSource : kAceMusicOlderAudioSourceSeconds;
                        if (audioSourceSeconds > sourceLimit)
                            validationError = "this ACE Music server continues up to "
                                + juce::String(juce::roundToInt(sourceLimit)) + " seconds of audio - "
                                + (usingLocalhost && declaredSource <= 0.0
                                    ? "update it in gary4local, or continue from the score"
                                    : "crop it, or continue from the score");
                    }
                }
            }
            if (naturalSourceSeconds && durationSupported && planningSupported && validationError.isEmpty())
            {
                const auto source = *naturalSourceSeconds;
                if (naturalCeiling - source < 0.08)
                    validationError = usingLocalhost
                        ? "raise the natural length limit in gary4local or choose fixed bars"
                        : "that source is too long for natural length - choose fixed bars";
                else if (auto* object = request.getDynamicObject())
                {
                    // Reserve the final quarter of the new audio budget for the ending.
                    object->setProperty("target_duration", source + 0.75 * (naturalCeiling - source));
                    object->setProperty("max_duration", naturalCeiling);
                    postBody = juce::JSON::toString(request);
                }
                else
                    validationError = "could not prepare the ACE Music request";
            }
            if (durationSupported && planningSupported && validationError.isEmpty())
                if (auto stream = ServiceRequests::open(juce::URL(requestUrl).withPOSTData(postBody), options))
                    responseText = stream->readEntireStreamAsString();
        }
        catch (...) {}

        juce::MessageManager::callAsync([asyncAlive, editor, generationToken,
                                         responseText, statusCode, activity, name, usingLocalhost, durationSupported, planningSupported,
                                         naturalSourceSeconds, request, endpoint, validationError, reportedCeiling]()
        {
            const auto alive = asyncAlive.lock();
            if (alive == nullptr || !alive->load(std::memory_order_acquire)) return;
            if (reportedCeiling > 0.0 && editor->aceMusicUI)
                editor->aceMusicUI->setNaturalLengthCeiling(reportedCeiling);
            if (!editor->isGenerationAsyncWorkCurrent(generationToken) || !editor->isGenerating) return;

            auto fail = [editor](const juce::String& message)
            {
                editor->isGenerating = false;
                editor->isCurrentlyQueued = false;
                editor->generationProgress = 0;
                editor->smoothProgressAnimation = false;
                editor->setActiveOp(ActiveOp::None);
                editor->showStatusMessage(message, 6000);
                editor->updateAllGenerationButtonStates();
                editor->repaint();
            };

            if (validationError.isNotEmpty())
            {
                fail(validationError);
                return;
            }
            if (statusCode >= 200 && statusCode < 300 && !durationSupported)
            {
                fail(usingLocalhost ? "update ACE Music to v0.1.5 in gary4local"
                                    : "the remote ACE Music server is out of date");
                return;
            }
            if (statusCode >= 200 && statusCode < 300 && !planningSupported)
            {
                fail("let ACE Music plan needs a newer ACE Music server");
                return;
            }
            if (statusCode < 200 || statusCode >= 300 || responseText.isEmpty())
            {
                // yuey explains a refusal in its error field, such as a source
                // too long to continue. Show that rather than a bare status.
                // A 401 is the listener's pairing token, which the health
                // poll already reports in its own notice.
                const auto reason = yueyErrorText(juce::JSON::parse(responseText).getDynamicObject());
                if (statusCode >= 400 && statusCode < 500 && statusCode != 401
                    && reason.isNotEmpty())
                {
                    fail(name + " refused the request");
                    editor->showGaryNotice(name, reason);
                    return;
                }
                fail(statusCode > 0 ? name + " submit failed (HTTP " + juce::String(statusCode) + ")"
                                    : name + " backend not responding");
                return;
            }

            auto response = juce::JSON::parse(responseText);
            auto* object = response.getDynamicObject();
            if (object == nullptr || !static_cast<bool>(object->getProperty("success")))
            {
                const auto error = object != nullptr ? yueyErrorText(object)
                                                     : juce::String("invalid response");
                fail(name + " error: " + (error.isEmpty() ? juce::String("unknown error") : error));
                return;
            }

            const auto sessionId = object->getProperty("session_id").toString();
            if (sessionId.isEmpty())
            {
                fail(name + " response missing session id");
                return;
            }

            if (naturalSourceSeconds)
                editor->captureGenerationRequest(generationToken, "acemusic", endpoint, request);
            editor->showStatusMessage(activity + "...", 2500);
            editor->startPollingForResults(sessionId);
        });
    });
}

void Gary4juceAudioProcessorEditor::applyYueyPlanMetadata(const juce::String& abc)
{
    if (abc.trim().isEmpty())
        return;
    if (yueyUI)
    {
        // Meter and key are the model's to report. Tempo is not: in a host the
        // project owns it, and sendToYuey overrides the control from the host on
        // the next submit anyway, so adopting it here would only make the box
        // flicker between the two values.
        const bool hostOwnsTempo = !juce::JUCEApplicationBase::isStandaloneApp()
            && audioProcessor.getCurrentBPM() > 0.0;
        yueyUI->applyPlanMetadata(abc, !hostOwnsTempo);
        currentYueyBpm = yueyUI->getBpm();
        currentYueyKey = yueyUI->getKey();
        currentYueyMeter = yueyUI->getMeter();
        if (currentYueyMidiSelected)
            refreshYueyMidi();
    }
    persistEditorState();
}

// ============================================================================
// yuey score lifecycle
//
// The score describes one specific render, so it is stored beside that render
// rather than in the Yuey tab or in the editor's saved state. The output
// waveform is shared chrome: gary, jerry, terry, carey and sa3 all write to
// myOutput.wav, and the editor is destroyed and rebuilt every time the plugin
// window closes. Keeping the score next to the audio it belongs to is what
// makes "this midi matches what you are hearing" true in both cases.
//
// The midi lanes are also held in memory. They are a few kilobytes each, and
// owning the bytes means the score can be rewritten into a different storage
// folder after a migration or a fallback without reaching back to the old one.
// ============================================================================

juce::File Gary4juceAudioProcessorEditor::getYueyMidiFile(const juce::String& laneName) const
{
    return getYueyScoreDirectory().getChildFile(laneName);
}

void Gary4juceAudioProcessorEditor::clearYueyScore()
{
    yueyScore = YueyScore{};

    auto directory = getYueyScoreDirectory();
    if (directory.isDirectory())
        directory.deleteRecursively();

    updateYueyScoreOverlayState();
}

void Gary4juceAudioProcessorEditor::markYueyScoreUnaligned()
{
    if (!hasYueyScore())
        return;

    // Bar 1 has moved, so the midi no longer lines up with what the user will
    // hear. It used to stay with a warning; now it goes, because after a crop
    // the next thing is a generation, not a drag. The score stays: it still
    // describes the composition and can be edited and rendered again.
    yueyScore.alignedToAudio = false;
    yueyScore.midi.clear();
    for (const auto* laneName : kYueyMidiLanes)
        getYueyMidiFile(laneName).deleteFile();
    persistYueyScore();
    updateYueyScoreOverlayState();
}

void Gary4juceAudioProcessorEditor::persistYueyScore()
{
    if (!hasYueyScore())
        return;
    if (!ensureGaryDataDirectoryAvailable(false))
        return;

    auto directory = getYueyScoreDirectory();
    const auto created = directory.createDirectory();
    if (!created.wasOk())
    {
        DBG("Failed to create yuey score directory: " + created.getErrorMessage());
        return;
    }

    directory.getChildFile("original.abc").replaceWithText(yueyScore.originalAbc);
    directory.getChildFile("working.abc").replaceWithText(yueyScore.workingAbc);

    juce::StringArray laneNames;
    for (const auto& lane : yueyScore.midi)
    {
        writeDataToFileSafely(directory.getChildFile(lane.name),
                              lane.bytes.getData(), lane.bytes.getSize());
        laneNames.add(lane.name);
    }

    juce::DynamicObject::Ptr meta = new juce::DynamicObject();
    meta->setProperty("model", yueyScore.aceMusic ? "acemusic" : "yuey");
    meta->setProperty("sourceOp", yueyScore.sourceOp);
    meta->setProperty("originalTempo", yueyScore.originalTempo);
    meta->setProperty("workingTempo", yueyScore.workingTempo);
    meta->setProperty("syncedToHost", yueyScore.syncedToHost);
    meta->setProperty("alignedToAudio", yueyScore.alignedToAudio);
    meta->setProperty("bars", yueyScore.bars);
    meta->setProperty("midiNames", laneNames.joinIntoString(","));
    directory.getChildFile("meta.json")
        .replaceWithText(juce::JSON::toString(juce::var(meta.get())));
}

void Gary4juceAudioProcessorEditor::attachYueyScore(juce::DynamicObject* completedResponse,
                                                    const juce::String& sourceOp,
                                                    bool aceMusic)
{
    if (completedResponse == nullptr)
        return;

    // ACE Music plans a whole song even for a short render, and says which part
    // of it the audio covers. That part is the score of what they are hearing.
    auto abc = aceMusic ? completedResponse->getProperty("rendered_abc").toString() : juce::String();
    if (abc.trim().isEmpty())
        abc = completedResponse->getProperty("abc").toString();
    if (abc.trim().isEmpty())
    {
        // A render without a score is not worth interrupting the user over, but
        // it does mean there is no score to offer for this audio.
        DBG("Yuey " + sourceOp + " completed without an abc score");
        return;
    }

    YueyScore score;
    score.aceMusic = aceMusic;
    score.originalAbc = abc;
    score.sourceOp = sourceOp;
    score.originalTempo = readAbcTempo(abc);
    score.bars = countYueyScoreBars(abc);

    // The score keeps a required Q: so it stays portable on its own. Inside a
    // host we retime the working copy to the project instead, because the render
    // has to sit on the grid the user is working to. The original is untouched.
    const double hostBpm = juce::JUCEApplicationBase::isStandaloneApp()
        ? 0.0 : audioProcessor.getCurrentBPM();
    // A score they edited and rendered keeps its tempo: in 6/8 the one that fits
    // the project's bars is not the project's own.
    const bool edited = editedScoreTempo > 0.0 && std::abs(editedScoreTempo - score.originalTempo) < 0.51;
    editedScoreTempo = 0.0;
    const double projectTempo = yuey::projectTempoFor(abc, hostBpm);
    const bool pairedSevens = yuey::readScoreShape(abc).pairedSevens;
    score.workingAbc = hostBpm > 0.0 && !edited ? retimeAbcTempo(abc, projectTempo, aceMusic) : abc;
    score.workingTempo = readAbcTempo(score.workingAbc);
    score.syncedToHost = hostBpm > 0.0
        && std::abs(score.workingTempo - (aceMusic ? projectTempo : (double) juce::roundToInt(projectTempo))) < 0.01
        && (!pairedSevens || std::abs(score.workingTempo - 2.0 * hostBpm) < 0.01);  // 7/8 can round off the project's

    if (auto* midiFiles = completedResponse->getProperty("midi_files").getDynamicObject())
    {
        for (const auto* laneName : kYueyMidiLanes)
        {
            const juce::String name(laneName);
            if (!midiFiles->hasProperty(name))
                continue;

            const auto encoded = midiFiles->getProperty(name).toString();
            if (encoded.isEmpty())
                continue; // the key is always sent; an empty value means no notes

            juce::MemoryOutputStream decoded;
            if (!juce::Base64::convertFromBase64(decoded, encoded))
            {
                DBG("Failed to decode yuey midi lane: " + name);
                continue;
            }

            if (!midiHasNotes(decoded.getMemoryBlock()))
                continue; // a rested lane parses fine but plays nothing

            score.midi.push_back({ name, pairedSevens ? yuey::midiFromPairedSevens(decoded.getMemoryBlock())
                                                      : decoded.getMemoryBlock() });
        }
    }

    yueyScore = std::move(score);
    persistYueyScore();

    DBG("Attached yuey score: " + juce::String(yueyScore.bars) + " bars, "
        + juce::String((int) yueyScore.midi.size()) + " midi lanes, tempo "
        + juce::String(yueyScore.workingTempo)
        + (yueyScore.syncedToHost ? " (synced to project)" : ""));
    updateYueyScoreOverlayState();
}

bool Gary4juceAudioProcessorEditor::loadYueyScoreFromDisk()
{
    yueyScore = YueyScore{};

    auto directory = getYueyScoreDirectory();
    if (!directory.isDirectory())
        return false;

    // A score only means anything while the audio it describes is still there.
    // A sidecar next to a missing render is just stale bytes.
    if (!getGaryOutputFile().existsAsFile())
    {
        directory.deleteRecursively();
        return false;
    }

    YueyScore score;
    score.originalAbc = directory.getChildFile("original.abc").loadFileAsString();
    if (score.originalAbc.trim().isEmpty())
    {
        directory.deleteRecursively();
        return false;
    }

    score.workingAbc = directory.getChildFile("working.abc").loadFileAsString();
    if (score.workingAbc.trim().isEmpty())
        score.workingAbc = score.originalAbc;

    const auto meta = juce::JSON::parse(directory.getChildFile("meta.json").loadFileAsString());
    if (auto* object = meta.getDynamicObject())
    {
        score.aceMusic = object->getProperty("model").toString() == "acemusic";
        score.sourceOp = object->getProperty("sourceOp").toString();
        score.originalTempo = (double) object->getProperty("originalTempo");
        score.workingTempo = (double) object->getProperty("workingTempo");
        score.syncedToHost = (bool) object->getProperty("syncedToHost");
        score.bars = (int) object->getProperty("bars");
        if (object->hasProperty("alignedToAudio"))
            score.alignedToAudio = (bool) object->getProperty("alignedToAudio");
    }

    if (score.originalTempo <= 0.0)
        score.originalTempo = readAbcTempo(score.originalAbc);
    if (score.workingTempo <= 0.0)
        score.workingTempo = readAbcTempo(score.workingAbc);
    if (score.bars <= 0)
        score.bars = countYueyScoreBars(score.workingAbc);

    // Trust the files over the manifest: a lane is available only if its bytes
    // are still readable. A score saved after a crop keeps no midi, though
    // sessions from before that change may still have the files beside it.
    for (const auto* laneName : kYueyMidiLanes)
    {
        if (!score.alignedToAudio)
            break;
        const juce::String name(laneName);
        juce::MemoryBlock bytes;
        const auto file = directory.getChildFile(name);
        if (file.existsAsFile() && file.loadFileAsData(bytes) && midiHasNotes(bytes))
            score.midi.push_back({ name, std::move(bytes) });
    }

    yueyScore = std::move(score);
    DBG("Restored yuey score from disk: " + juce::String(yueyScore.bars) + " bars, "
        + juce::String((int) yueyScore.midi.size()) + " midi lanes");
    updateYueyScoreOverlayState();
    return true;
}

void Gary4juceAudioProcessorEditor::refreshYueyDicePrompts()
{
    if (!yueyUI || !isServiceReachable(ServiceType::Yuey))
        return;

    const auto requestUrl = getServiceUrl(ServiceType::Yuey, "/prompts");
    const auto nowMs = juce::Time::getCurrentTime().toMilliseconds();
    if (requestUrl == yueyDiceSource && !yueyDiceInstrumental.isEmpty())
        return; // already answered for this backend; the pool is static
    if (nowMs - yueyDiceLastAttemptMs < 15000)
        return; // a backend that did not answer gets asked again, but not often

    yueyDiceLastAttemptMs = nowMs;

    const std::weak_ptr<std::atomic<bool>> asyncAlive = editorAsyncAlive;
    auto* editor = this;

    juce::Thread::launch([asyncAlive, editor, requestUrl]()
    {
        juce::String responseText;
        int statusCode = 0;
        try
        {
            auto options = juce::URL::InputStreamOptions(juce::URL::ParameterHandling::inAddress)
                .withConnectionTimeoutMs(4000)
                .withStatusCode(&statusCode)
                .withExtraHeaders("Accept: application/json");
            if (auto stream = ServiceRequests::open(juce::URL(requestUrl), options))
                responseText = stream->readEntireStreamAsString();
        }
        catch (...) {}

        juce::MessageManager::callAsync([asyncAlive, editor, requestUrl, responseText, statusCode]()
        {
            const auto alive = asyncAlive.lock();
            if (!alive || !alive->load())
                return;
            if (statusCode < 200 || statusCode >= 300 || responseText.isEmpty())
                return;

            const auto parsed = juce::JSON::parse(responseText);
            auto* root = parsed.getDynamicObject();
            if (root == nullptr)
                return;
            auto* dice = root->getProperty("dice").getDynamicObject();
            if (dice == nullptr)
                return;

            auto readBucket = [dice](const char* name, juce::StringArray& into)
            {
                into.clear();
                if (auto* items = dice->getProperty(juce::Identifier(name)).getArray())
                    for (const auto& item : *items)
                    {
                        const auto prompt = item.toString().trim();
                        if (prompt.isNotEmpty())
                            into.add(prompt);
                    }
            };
            readBucket("instrumental", editor->yueyDiceInstrumental);
            readBucket("vocal", editor->yueyDiceVocal);

            if (!editor->yueyDiceInstrumental.isEmpty() || !editor->yueyDiceVocal.isEmpty())
                editor->yueyDiceSource = requestUrl;
        });
    });
}

// The styles the backend can render, from the same /loras yuey's own web UI
// reads. A style the trainer published carries a `training` sidecar in
// format yue2-trained-style-v1 with its prompts, and one imported with
// yue2-lora-convert the same in yue2-imported-style-v1 (companion always
// null, so it never locks instrumental); anything else in the list is
// a companion the backend applies by itself (the instrumental planner, the
// real-audio NAR) or an untracked file, and is not offered.
void Gary4juceAudioProcessorEditor::refreshYueyStyles(bool force)
{
    if (!yueyUI || !isServiceReachable(ServiceType::Yuey))
        return;

    const auto requestUrl = getServiceUrl(ServiceType::Yuey, "/loras");
    const auto nowMs = juce::Time::getCurrentTime().toMilliseconds();
    // A new style appears when a training run publishes, so a backend that
    // already answered is asked again, just not on every enablement pass.
    // Opening the tab forces it; one that has not answered retries slowly.
    const bool answered = requestUrl == yueyStylesSource;
    const juce::int64 minimumGapMs = force ? 2000 : answered ? 60000 : 15000;
    if (nowMs - yueyStylesLastFetchMs < minimumGapMs || yueyStylesFetchInFlight)
        return;

    yueyStylesFetchInFlight = true;
    yueyStylesLastFetchMs = nowMs;

    const std::weak_ptr<std::atomic<bool>> asyncAlive = editorAsyncAlive;
    auto* editor = this;

    juce::Thread::launch([asyncAlive, editor, requestUrl]()
    {
        juce::String responseText;
        int statusCode = 0;
        try
        {
            auto options = juce::URL::InputStreamOptions(juce::URL::ParameterHandling::inAddress)
                .withConnectionTimeoutMs(4000)
                .withStatusCode(&statusCode)
                .withExtraHeaders("Accept: application/json");
            if (auto stream = ServiceRequests::open(juce::URL(requestUrl), options))
                responseText = stream->readEntireStreamAsString();
        }
        catch (...) {}

        juce::MessageManager::callAsync([asyncAlive, editor, requestUrl, responseText, statusCode]()
        {
            const auto alive = asyncAlive.lock();
            if (alive == nullptr || !alive->load(std::memory_order_acquire))
                return;
            editor->yueyStylesFetchInFlight = false;
            if (editor->getServiceUrl(ServiceType::Yuey, "/loras") != requestUrl)
                return; // the backend changed under us
            // A backend without /loras, or one that did not answer, has no
            // styles to offer; an old list from it would only be refused.
            std::vector<YueyStyle> styles;
            if (statusCode >= 200 && statusCode < 300 && responseText.isNotEmpty())
            {
                const auto root = juce::JSON::parse(responseText);
                if (const auto* loras = root.getProperty("loras", {}).getArray())
                {
                    for (const auto& entry : *loras)
                    {
                        const auto training = entry.getProperty("training", {});
                        const auto format = training.getProperty("format", {}).toString();
                        if (format != "yue2-trained-style-v1" && format != "yue2-imported-style-v1")
                            continue;
                        YueyStyle style;
                        style.name = entry.getProperty("name", {}).toString().trim();
                        if (style.name.isEmpty())
                            continue;
                        style.label = training.getProperty("name", {}).toString().trim();
                        if (style.label.isEmpty())
                            style.label = style.name;
                        // Only an explicit null means "trained without the
                        // companion"; an older sidecar always names one.
                        if (const auto* fields = training.getDynamicObject())
                            style.requiresCompanion = !fields->hasProperty("companion")
                                || !fields->getProperty("companion").isVoid();
                        // The dice roll the style alone: its trigger is the
                        // user's to type.
                        const auto trigger = training.getProperty("trigger", {}).toString();
                        if (const auto* prompts = training.getProperty("prompts", {}).getArray())
                            for (const auto& prompt : *prompts)
                                if (const auto dice = yueyStyleDicePrompt(prompt.toString(), trigger); dice.isNotEmpty())
                                    style.prompts.addIfNotAlreadyThere(dice);
                        styles.push_back(std::move(style));
                    }
                }
                editor->yueyStylesSource = requestUrl;
            }
            std::sort(styles.begin(), styles.end(), [](const YueyStyle& a, const YueyStyle& b)
            {
                return a.label.compareNatural(b.label) < 0;
            });
            editor->yueyStyles = std::move(styles);
            editor->syncYueyStyleUi();
        });
    });
}

void Gary4juceAudioProcessorEditor::syncYueyStyleUi()
{
    if (!yueyUI)
        return;
    juce::StringArray names, labels;
    juce::Array<bool> forcesInstrumental;
    for (const auto& style : yueyStyles)
    {
        names.add(style.name);
        labels.add(style.label);
        forcesInstrumental.add(style.requiresCompanion);
    }
    yueyUI->setAvailableLoras(names, labels, forcesInstrumental);
    yueyUI->setSelectedLora(currentYueyLora);
    yueyUI->setLoraStrength(currentYueyLoraStrength);
    yueyUI->setUseLora(currentYueyUseLora);
    // The dropdown fell back to its first style when the saved one is gone.
    if (!yueyStyles.empty())
        currentYueyLora = yueyUI->getSelectedLora();
}

const Gary4juceAudioProcessorEditor::YueyStyle* Gary4juceAudioProcessorEditor::activeYueyStyle(bool scoreRender) const
{
    // Only audio continuation cannot take a style, and a score render is never that.
    if (!yueyUI || !(scoreRender ? yueyUI->getUseLora() : yueyUI->loraApplies()))
        return nullptr;
    const auto name = yueyUI->getSelectedLora();
    for (const auto& style : yueyStyles)
        if (style.name == name)
            return &style;
    return nullptr;
}

// A style is a render_loras entry: the backend adds it for semantic
// generation and acoustic rendering only. For a style trained on the frozen
// instrumental companion it puts the companion first, keeps planning common,
// and makes the job instrumental with a full score; it refuses lyrics with
// one, so none are sent. A style trained without the companion rides on the
// job as the user set it up, lyrics and instrumental toggle included.
void Gary4juceAudioProcessorEditor::addYueySampling(juce::DynamicObject& payload, bool planning) const
{
    // Only what was moved off yue2-server's defaults, so it keeps its own say
    // on the rest: its guidance differs by mode, for one. A server without
    // the score fields ignores them.
    const YueyUI::Sampling defaults;
    const auto& sampling = currentYueySampling;
    const auto moved = [](double value, double fallback) { return std::abs(value - fallback) > 1.0e-6; };
    if (moved(sampling.temperature, defaults.temperature)) payload.setProperty("temperature", sampling.temperature);
    if (moved(sampling.topP, defaults.topP)) payload.setProperty("top_p", sampling.topP);
    if (sampling.topK != defaults.topK) payload.setProperty("top_k", sampling.topK);
    if (moved(sampling.repetitionPenalty, defaults.repetitionPenalty))
        payload.setProperty("repetition_penalty", sampling.repetitionPenalty);
    if (sampling.odeSteps != defaults.odeSteps) payload.setProperty("ode_steps", sampling.odeSteps);
    if (moved(sampling.guidance, defaults.guidance)) payload.setProperty("guidance_scale", sampling.guidance);
    if (!planning)
        return;
    if (moved(sampling.scoreTemperature, defaults.scoreTemperature))
        payload.setProperty("abc_temperature", sampling.scoreTemperature);
    if (moved(sampling.scoreTopP, defaults.scoreTopP)) payload.setProperty("abc_top_p", sampling.scoreTopP);
    if (sampling.scoreTopK != defaults.scoreTopK) payload.setProperty("abc_top_k", sampling.scoreTopK);
}

void Gary4juceAudioProcessorEditor::addYueyStyle(juce::DynamicObject& payload, bool scoreRender) const
{
    const auto* style = activeYueyStyle(scoreRender);
    if (style == nullptr)
        return;
    juce::DynamicObject::Ptr entry = new juce::DynamicObject();
    entry->setProperty("name", style->name);
    entry->setProperty("strength", yueyUI->getLoraStrength());
    juce::Array<juce::var> loras;
    loras.add(juce::var(entry.get()));
    payload.setProperty("render_loras", loras);
    if (style->requiresCompanion)
    {
        payload.setProperty("instrumental", true);
        payload.setProperty("lyrics", juce::String());
    }
}

void Gary4juceAudioProcessorEditor::setYueyPrompt(const juce::String& text)
{
    currentYueyCreatePrompt = text;
    currentYueyRemixPrompt = text;
    currentYueyContinuePrompt = text;
    // The box being typed in already holds it, and the setters leave that one alone.
    if (yueyUI != nullptr)
    {
        yueyUI->setCreatePrompt(text);
        yueyUI->setRemixPrompt(text);
        yueyUI->setContinuePrompt(text);
    }
}

juce::String Gary4juceAudioProcessorEditor::pickYueyDicePrompt(bool instrumental,
                                                               const juce::String& current,
                                                               juce::String& problem)
{
    // A style rolls from the captions it was trained on, without its
    // trigger; one published without any falls back to the backend's pool,
    // instrumental when the style forces an instrumental request.
    const auto* style = activeYueyStyle();
    if (style != nullptr && style->requiresCompanion)
        instrumental = true;
    // Prefer the bucket that matches, but a backend that only answered with
    // one should still roll rather than do nothing.
    const auto& preferred = instrumental ? yueyDiceInstrumental : yueyDiceVocal;
    const auto& fallback = instrumental ? yueyDiceVocal : yueyDiceInstrumental;
    const auto& pool = style != nullptr && !style->prompts.isEmpty() ? style->prompts
        : preferred.isEmpty() ? fallback : preferred;

    if (pool.isEmpty())
    {
        refreshYueyDicePrompts();
        problem = isServiceReachable(ServiceType::Yuey)
            ? "fetching yuey prompts - roll again in a moment"
            : "yuey not reachable - check connection first";
        return {};
    }

    // Do not hand back what is already in the field: a dice that repeats reads
    // as a dice that did nothing.
    auto& random = juce::Random::getSystemRandom();
    juce::String prompt = pool[random.nextInt(pool.size())];
    for (int attempt = 0; attempt < 4 && prompt == current && pool.size() > 1; ++attempt)
        prompt = pool[random.nextInt(pool.size())];
    return prompt;
}

void Gary4juceAudioProcessorEditor::rollYueyDicePrompt(YueyUI::SubTab tab)
{
    if (!yueyUI)
        return;

    // Create has its own instrumental toggle; remix and continue share one.
    const bool instrumental = tab == YueyUI::SubTab::Create
        ? yueyUI->getCreateInstrumental()
        : yueyUI->getRemixInstrumental();

    const juce::String current = tab == YueyUI::SubTab::Create ? yueyUI->getCreatePrompt()
        : tab == YueyUI::SubTab::Remix ? yueyUI->getRemixPrompt()
                                       : yueyUI->getContinuePrompt();
    juce::String problem;
    const auto prompt = pickYueyDicePrompt(instrumental, current, problem);
    if (prompt.isEmpty())
    {
        showStatusMessage(problem, 3000);
        return;
    }

    switch (tab)
    {
        case YueyUI::SubTab::Create:   yueyUI->setCreatePrompt(prompt);   break;
        case YueyUI::SubTab::Remix:    yueyUI->setRemixPrompt(prompt);    break;
        case YueyUI::SubTab::Continue: yueyUI->setContinuePrompt(prompt); break;
    }

    // Those setters write the editor with dontSendNotification, so onTextChange
    // does not fire and nothing downstream learns the prompt exists: the
    // generate button stayed disabled until a keystroke made the editor
    // announce itself. Tell the same handler a typed character would have.
    if (yueyUI->onPromptChanged)
        yueyUI->onPromptChanged(tab, prompt);
}

bool Gary4juceAudioProcessorEditor::yueySourceFitsBackend(const juce::File& file, bool remixing)
{
    const double limit = remixing ? yueyRemixMaxSourceSeconds : yueyContinueMaxSourceSeconds;
    if (limit <= 0.0)
        return true;  // unknown or unbounded: the backend answers for itself

    juce::AudioFormatManager formats;
    formats.registerBasicFormats();
    std::unique_ptr<juce::AudioFormatReader> reader(formats.createReaderFor(file));
    if (reader == nullptr || reader->sampleRate <= 0.0)
        return true;  // already vetted by validateAudioDurationForModel
    const double seconds = (double)reader->lengthInSamples / reader->sampleRate;
    if (seconds <= limit + 0.05)
        return true;

    const auto secondsText = [](double value) { return juce::String(value, 0) + "s"; };
    juce::String message;
    if (remixing)
    {
        message = "This audio is " + secondsText(seconds) + " long. A yuey remix is as long as "
            "its source, and this backend holds yuey to " + secondsText(limit) + ".\n\n"
            "Crop the output to " + secondsText(limit) + " or less and remix that.";
    }
    else
    {
        message = "This audio is " + secondsText(seconds) + " long. This backend holds a yuey "
            "continuation to " + secondsText(yueyNaturalMaxSeconds) + " in all, the source plus "
            "what it adds, so the source can be at most " + secondsText(limit) + ".\n\n"
            "Crop the output to its last " + secondsText(limit) + " or less and continue from "
            "that. A long source also renders slowly and continues poorly.";
    }
    if (audioProcessor.getIsUsingLocalhost())
        message += "\n\nThe limit is yuey's natural length in gary4local's settings.";
    showGaryNotice(remixing ? "yuey remix" : "yuey continue", message);
    return false;  // never upload a source the backend would refuse
}

void Gary4juceAudioProcessorEditor::refreshYueyNaturalMax()
{
    if (!yueyUI || !isServiceReachable(ServiceType::Yuey))
        return;

    const auto requestUrl = getServiceUrl(ServiceType::Yuey, "/health");
    const auto nowMs = juce::Time::getCurrentTime().toMilliseconds();
    if (requestUrl == yueyNaturalMaxSource)
        return; // already answered for this backend
    if (nowMs - yueyNaturalMaxLastAttemptMs < 15000)
        return; // a backend that did not answer gets asked again, but not often

    yueyNaturalMaxSource = requestUrl;
    yueyNaturalMaxLastAttemptMs = nowMs;
    // A different backend has to say it takes FLAC before it is asked for it,
    // and what it will continue before a source is measured against it.
    yueyAcceptsFlac = false;
    yueyContinueMaxSourceSeconds = -1.0;
    yueyRemixMaxSourceSeconds = -1.0;

    const std::weak_ptr<std::atomic<bool>> asyncAlive = editorAsyncAlive;
    auto* editor = this;

    juce::Thread::launch([asyncAlive, editor, requestUrl]()
    {
        juce::String responseText;
        int statusCode = 0;
        try
        {
            auto options = juce::URL::InputStreamOptions(juce::URL::ParameterHandling::inAddress)
                .withConnectionTimeoutMs(4000)
                .withStatusCode(&statusCode)
                .withExtraHeaders("Accept: application/json");
            if (auto stream = ServiceRequests::open(juce::URL(requestUrl), options))
                responseText = stream->readEntireStreamAsString();
        }
        catch (...) {}

        juce::MessageManager::callAsync([asyncAlive, editor, requestUrl, responseText, statusCode]()
        {
            const auto alive = asyncAlive.lock();
            if (alive == nullptr || !alive->load(std::memory_order_acquire))
                return;
            if (editor->yueyNaturalMaxSource != requestUrl)
                return; // the backend changed under us

            if (statusCode < 200 || statusCode >= 300 || responseText.isEmpty())
            {
                // Let a later poll try again rather than caching a failure.
                editor->yueyNaturalMaxSource = {};
                return;
            }

            const auto response = juce::JSON::parse(responseText);
            auto* object = response.getDynamicObject();

            // The same answer says whether the backend takes FLAC, which
            // roughly halves the one response that completes a job.
            bool flac = false;
            if (object != nullptr)
                if (auto* formats = object->getProperty("audio_formats").getArray())
                    flac = formats->contains("flac");
            editor->yueyAcceptsFlac = flac;

            // Only a backend that reports the source limit enforces it, and
            // the remix limit is its whole ceiling.
            if (object != nullptr && object->hasProperty("continue_max_source_seconds")
                && object->hasProperty("natural_max_seconds"))
            {
                editor->yueyContinueMaxSourceSeconds =
                    static_cast<double>(object->getProperty("continue_max_source_seconds"));
                editor->yueyRemixMaxSourceSeconds =
                    static_cast<double>(object->getProperty("natural_max_seconds"));
            }

            if (object == nullptr || !object->hasProperty("natural_max_seconds"))
            {
                // An older backend simply does not report one. Leave the
                // tooltip generic instead of inventing a number, and stop
                // asking this url.
                editor->yueyNaturalMaxSeconds = -1.0;
                if (editor->yueyUI)
                    editor->yueyUI->setNaturalLengthCeiling(-1.0);
                return;
            }

            editor->yueyNaturalMaxSeconds =
                static_cast<double>(object->getProperty("natural_max_seconds"));
            if (editor->yueyUI)
                editor->yueyUI->setNaturalLengthCeiling(editor->yueyNaturalMaxSeconds);
            DBG("Yuey natural-length ceiling: "
                + juce::String(editor->yueyNaturalMaxSeconds) + "s from " + requestUrl);
        });
    });
}

// ============================================================================
// yuey midi
//
// The midi handle on the output waveform is itself the drag source, and it
// carries every lane at once. The waveform's own drag already means "the
// audio", so the midi keeps its own handle, but there is nothing to choose:
// a render has at most a melody or two and the chords.
// ============================================================================

namespace
{
juce::String yueyLaneLabel(const juce::String& laneName)
{
    if (laneName == "transcription.mid")          return "all";
    if (laneName == "melody.mid")                 return "melody";
    if (laneName == "melody_vocal.mid")           return "vocal";
    if (laneName == "melody_instrumental.mid")    return "instrument";
    if (laneName == "chords.mid")                 return "chords";
    return laneName.upToLastOccurrenceOf(".mid", false, false);
}

// Starts the drag once the pointer has moved far enough to mean it, and only
// once per press.
class YueyMidiDragListener final : public juce::MouseListener
{
public:
    explicit YueyMidiDragListener(std::function<void()> start) : onStart(std::move(start)) {}

    void mouseDown(const juce::MouseEvent&) override { started = false; }

    void mouseDrag(const juce::MouseEvent& event) override
    {
        if (started || event.getDistanceFromDragStart() < 6)
            return;
        started = true;
        if (onStart)
            onStart();
    }

private:
    std::function<void()> onStart;
    bool started = false;
};
} // namespace

void Gary4juceAudioProcessorEditor::installYueyMidiDrag()
{
    yueyMidiDragListener = std::make_unique<YueyMidiDragListener>([this]() { dragYueyMidi(); });
    yueyMidiButton.addMouseListener(yueyMidiDragListener.get(), false);
    yueyMidiButton.setMouseCursor(juce::MouseCursor::DraggingHandCursor);
}

void Gary4juceAudioProcessorEditor::dragYueyMidi()
{
    // The lanes that are separate parts. transcription.mid and melody.mid are
    // merges of these, so dragging them too would only duplicate notes; they
    // are the fallback for a render that carries no separate part.
    static const char* const parts[] = { "melody_vocal.mid", "melody_instrumental.mid", "chords.mid" };
    static const char* const merged[] = { "transcription.mid", "melody.mid" };

    std::vector<const YueyMidiLane*> lanes;
    const auto find = [this](const char* name) -> const YueyMidiLane*
    {
        for (const auto& lane : yueyScore.midi)
            if (lane.name == name && lane.bytes.getSize() > 0)
                return &lane;
        return nullptr;
    };
    for (const auto* name : parts)
        if (const auto* lane = find(name))
            lanes.push_back(lane);
    if (lanes.empty())
        for (const auto* name : merged)
            if (const auto* lane = find(name))
            {
                lanes.push_back(lane);
                break;
            }
    if (lanes.empty())
    {
        showStatusMessage("this render has no midi to drag", 2500);
        return;
    }

    auto directory = getGaryDraggedMidiDirectory();
    if (!directory.createDirectory().wasOk())
    {
        showStatusMessage("midi drag failed - could not create folder", 3000);
        return;
    }

    // A fresh name per drag: the DAW may keep the files, and a lane name on its
    // own would collide with every previous render.
    const auto stamp = juce::String(juce::Time::getCurrentTime().toMilliseconds());
    juce::StringArray files;
    for (const auto* lane : lanes)
    {
        const auto file = directory.getChildFile(
            (yueyScore.aceMusic ? "acemusic_" : "yuey_") + yueyLaneLabel(lane->name) + "_" + stamp + ".mid");
        if (!writeDataToFileSafely(file, lane->bytes.getData(), lane->bytes.getSize())
            || !file.existsAsFile() || file.getSize() <= 0)
        {
            for (const auto& written : files)
                juce::File(written).deleteFile();
            showStatusMessage("midi drag failed - could not write the file", 3000);
            return;
        }
        files.add(file.getFullPathName());
    }

    // The button sees a click when the press that began this drag is
    // released; that click is not a request for the hint.
    yueyMidiDragStarted = true;

    juce::Component::SafePointer<Gary4juceAudioProcessorEditor> safeThis = this;
    const int count = files.size();
    const bool started = juce::DragAndDropContainer::performExternalDragDropOfFiles(
        files, true, &yueyMidiButton,
        [safeThis, count]()
        {
            juce::MessageManager::callAsync([safeThis, count]()
            {
                if (auto* editor = safeThis.getComponent())
                    editor->showStatusMessage(
                        count == 1 ? juce::String("midi dragged!")
                                   : juce::String(count) + " midi lanes dragged!", 2500);
            });
        });

    if (!started)
    {
        yueyMidiDragStarted = false;
        for (const auto& written : files)
            juce::File(written).deleteFile();
        showStatusMessage("midi drag failed - try again", 2500);
    }
}

void Gary4juceAudioProcessorEditor::updateYueyScoreOverlayState()
{
    // The score is the point; the lanes are a bonus. A render can carry an abc
    // with no lane worth dragging, so the two handles appear independently.
    const bool haveScore = hasOutputAudio && hasYueyScore();
    const bool haveLanes = haveScore && !yueyScore.midi.empty();
    if (haveScore)
    {
        const auto model = yueyScore.modelName();
        yueyMidiButton.setTooltip("drag the midi " + model + " rendered into your daw");
        yueyScoreButton.setTooltip("read and edit the abc score " + model + " rendered, then render it again");
    }

    if (yueyMidiButton.isVisible() != haveLanes || yueyScoreButton.isVisible() != haveScore)
    {
        yueyMidiButton.setVisible(haveLanes);
        yueyScoreButton.setVisible(haveScore);
        repaint();
    }
}

// ============================================================================
// yuey score editor
//
// The ABC yuey renders is short and readable, so it is edited as text rather
// than through a piano roll. The DAW already has a piano roll, and the text is
// what makes "hand the score to an agent and paste the answer back" work.
// ============================================================================

namespace
{
// Bars are counted per lane the way the server does: a barline outside a chord
// annotation. Chord marks never contain one, but quoting is tracked anyway so a
// hand-edited score cannot trip the count.
int countBarsInLines(const juce::StringArray& lines)
{
    int bars = 0;
    for (const auto& line : lines)
    {
        bool quoted = false;
        for (const auto character : line)
        {
            if (character == '"') quoted = !quoted;
            else if (!quoted && character == '|') ++bars;
        }
    }
    return bars;
}

struct YueyAbcCheck
{
    bool ok = false;
    juce::String message;
    int bars = 0;
};

// A local read of the score before we spend a generation on it. The server is
// still the authority; this only catches the edits people actually make by
// hand, so it reports rather than blocks.
YueyAbcCheck checkYueyAbc(const juce::String& abc)
{
    YueyAbcCheck result;
    if (abc.trim().isEmpty())
    {
        result.message = "the score is empty";
        return result;
    }

    juce::StringArray lines;
    lines.addLines(abc);

    juce::StringArray missing;
    for (const auto* field : { "X:", "M:", "L:", "Q:", "K:" })
    {
        const juce::String prefix(field);
        bool found = false;
        for (const auto& line : lines)
            if (line.trim().startsWith(prefix)) { found = true; break; }
        if (!found) missing.add(prefix.dropLastCharacters(1));
    }
    if (!missing.isEmpty())
    {
        result.message = "missing header field" + juce::String(missing.size() > 1 ? "s " : " ")
            + missing.joinIntoString(", ");
        return result;
    }

    bool declaresVocal = false, declaresIns = false;
    for (const auto& raw : lines)
    {
        const auto line = raw.trim();
        if (line.startsWith("V:") && line != "V: Vocal" && line != "V: Ins")
        {
            if (line.startsWithIgnoreCase("V: Vocal")) declaresVocal = true;
            if (line.startsWithIgnoreCase("V: Ins")) declaresIns = true;
        }
    }
    if (!declaresVocal || !declaresIns)
    {
        result.message = "the header needs both a V: Vocal and a V: Ins voice";
        return result;
    }

    // Walk the body the way the server's parser does: a Vocal block, then an
    // Ins block, with the same number of bars in each.
    int index = 0;
    while (index < lines.size() && lines[index].trim() != "V: Vocal") ++index;
    if (index >= lines.size())
    {
        result.message = "no V: Vocal block - the score has a header but no music";
        return result;
    }

    int pairs = 0;
    while (index < lines.size())
    {
        while (index < lines.size() && lines[index].trim() != "V: Vocal") ++index;
        if (index >= lines.size()) break;
        ++index;

        juce::StringArray vocal;
        while (index < lines.size() && lines[index].trim() != "V: Ins"
               && lines[index].trim() != "V: Vocal")
            vocal.add(lines[index++]);

        if (index >= lines.size() || lines[index].trim() != "V: Ins")
        {
            result.message = "a V: Vocal block near line " + juce::String(index)
                + " has no matching V: Ins";
            return result;
        }
        ++index;

        juce::StringArray ins;
        while (index < lines.size() && lines[index].trim() != "V: Vocal"
               && lines[index].trim() != "V: Ins"
               && !lines[index].trim().startsWith("%"))
            ins.add(lines[index++]);

        const int vocalBars = countBarsInLines(vocal);
        const int insBars = countBarsInLines(ins);
        if (vocalBars != insBars)
        {
            result.message = "block " + juce::String(pairs + 1) + " has " + juce::String(vocalBars)
                + " vocal bars against " + juce::String(insBars) + " instrument bars";
            return result;
        }
        result.bars += insBars;
        ++pairs;
    }

    if (result.bars <= 0)
    {
        result.message = "no complete bars - every bar needs a closing |";
        return result;
    }

    result.ok = true;
    result.message = juce::String(result.bars) + " bars across "
        + juce::String(pairs) + (pairs == 1 ? " block" : " blocks");
    return result;
}

class YueyScorePopout final : public juce::Component
{
public:
    // `modelIn` names who renders it. Only yuey can be told how closely to
    // follow a score, so `followsScoreIn` leaves that row out for ACE Music.
    YueyScorePopout(juce::String modelIn,
                    bool followsScoreIn,
                    juce::String working,
                    juce::String original,
                    juce::String summary,
                    juce::String healthUrlIn,
                    juce::String transformUrlIn,
                    juce::String initialPrompt,
                    std::function<juce::String(const juce::String&, juce::String&)> roll,
                    std::function<void(const juce::String&, bool, const juce::String&)> render,
                    std::function<void(const juce::String&, const juce::String&)> save)
        : model(std::move(modelIn)),
          followsScore(followsScoreIn),
          originalAbc(std::move(original)),
          healthUrl(std::move(healthUrlIn)),
          transformUrl(std::move(transformUrlIn)),
          onRoll(std::move(roll)),
          onRender(std::move(render)),
          onSave(std::move(save))
    {
        title.setText("score", juce::dontSendNotification);
        title.setFont(juce::FontOptions(13.0f, juce::Font::bold));
        title.setColour(juce::Label::textColourId, Theme::Colors::TextPrimary);
        addAndMakeVisible(title);

        meta.setText(summary, juce::dontSendNotification);
        meta.setFont(juce::FontOptions(11.0f));
        meta.setColour(juce::Label::textColourId, Theme::Colors::TextSecondary);
        addAndMakeVisible(meta);

        // The score carries the notes; this carries the sound. It is the
        // model's own tab's prompt, so a render started here and one started there agree.
        promptLabel.setText("style prompt", juce::dontSendNotification);
        promptLabel.setFont(juce::FontOptions(11.0f));
        promptLabel.setColour(juce::Label::textColourId, Theme::Colors::TextSecondary);
        addAndMakeVisible(promptLabel);

        promptEditor.setMultiLine(false);
        promptEditor.setReturnKeyStartsNewLine(false);
        promptEditor.setScrollbarsShown(false);
        promptEditor.setPlaceholderText("describe the style of the render...");
        promptEditor.setText(initialPrompt, juce::dontSendNotification);
        addAndMakeVisible(promptEditor);

        diceButton.setButtonText("");
        diceButton.setButtonStyle(CustomButton::ButtonStyle::Terry);
        diceButton.setTooltip("roll a style prompt");
        diceButton.onClick = [this]()
        {
            if (!onRoll)
                return;
            juce::String problem;
            const auto rolled = onRoll(promptEditor.getText().trim(), problem);
            if (rolled.isEmpty())
            {
                setStatus(problem, juce::Colours::orange);
                return;
            }
            promptEditor.setText(rolled, juce::dontSendNotification);
            revalidate(); // clears an earlier "roll again in a moment"
        };
        diceButton.onPaint = [this](juce::Graphics& g, juce::Rectangle<int> bounds)
        {
            YueyUI::drawDiceIcon(g, bounds.toFloat().reduced(2.0f),
                                 diceButton.isMouseOver(), diceButton.isDown());
        };
        addAndMakeVisible(diceButton);

        editor.setMultiLine(true, false); // no word wrap: bar lines must line up
        editor.setReturnKeyStartsNewLine(true);
        editor.setScrollbarsShown(true);
        editor.setFont(juce::FontOptions(juce::Font::getDefaultMonospacedFontName(), 12.0f,
                                         juce::Font::plain));
        editor.setText(working, juce::dontSendNotification);
        editor.onTextChange = [this]() { revalidate(); };
        addAndMakeVisible(editor);

        status.setFont(juce::FontOptions(11.0f));
        status.setJustificationType(juce::Justification::centredLeft);
        addAndMakeVisible(status);

        followLabel.setText(model + " follows", juce::dontSendNotification);
        followLabel.setFont(juce::FontOptions(11.0f));
        followLabel.setColour(juce::Label::textColourId, Theme::Colors::TextSecondary);
        addChildComponent(followLabel);
        followLabel.setVisible(followsScore);

        followBox.addItem("melody only", 1);
        followBox.addItem("the full score", 2);
        followBox.setSelectedId(1, juce::dontSendNotification);
        followBox.onChange = [this]() { updateFollowHint(); };
        addChildComponent(followBox);
        followBox.setVisible(followsScore);

        followHint.setFont(juce::FontOptions(10.0f));
        followHint.setColour(juce::Label::textColourId, Theme::Colors::TextSecondary);
        addChildComponent(followHint);
        followHint.setVisible(followsScore);
        updateFollowHint();

        copyButton.setButtonText("copy");
        copyButton.setTooltip("copy the score so you can edit it elsewhere and paste it back");
        copyButton.onClick = [this]()
        {
            juce::SystemClipboard::copyTextToClipboard(editor.getText());
            status.setText("copied to the clipboard", juce::dontSendNotification);
            status.setColour(juce::Label::textColourId, juce::Colours::lightgreen);
        };
        addAndMakeVisible(copyButton);

        revertButton.setButtonText("revert");
        revertButton.setTooltip("go back to the score " + model + " rendered");
        revertButton.onClick = [this]()
        {
            editor.setText(originalAbc, juce::dontSendNotification);
            pitchApplied = 0;
            pitchKnob.setValue(0.0, juce::dontSendNotification);
            updatePitchLabel();
            revalidate();
        };
        addAndMakeVisible(revertButton);

        renderButton.setButtonText("render this score");
        renderButton.setButtonStyle(CustomButton::ButtonStyle::Terry);
        renderButton.onClick = [this]()
        {
            if (onRender)
                onRender(editor.getText(), followBox.getSelectedId() == 2,
                         promptEditor.getText().trim());
            close();
        };
        addAndMakeVisible(renderButton);

        closeButton.setButtonText("done");
        closeButton.onClick = [this]() { close(); };
        addAndMakeVisible(closeButton);

        // Quick edits the backend applies to the score in the box, laid out the
        // way Ableton's clip view does tempo and pitch: /2 and x2 buttons and a
        // stepped transpose knob. Hidden until the backend says which it has.
        addTransform(halfTimeButton, "/2", "half_time",
                     "half time: halves the tempo, so the same notes play at half speed "
                     "and the render runs twice as long");
        addTransform(doubleTimeButton, "x2", "double_time",
                     "double time: doubles the tempo, so the same notes play twice as fast "
                     "and the render is half as long");
        addTransform(melodyToInsButton, "to inst", "melody_to_instrument",
                     "moves the vocal lane's melody onto the instrument lane, the way an "
                     "instrumental render does. rap and spoken vocals usually transcribe "
                     "with no vocal notes, so there may be nothing to move");
        addTransform(swapButton, "swap lanes", "swap_lanes",
                     "swaps the two lanes: the instrument line becomes the sung melody and "
                     "the vocal melody moves to the instrument. chords stay where they are");
        addTransform(dropChordsButton, "no chords", "drop_chords",
                     "removes the chord symbols so " + model + " harmonises the melody itself. "
                     "on a score with no melody that leaves it very little to go on");
        meterLabel.setText("rephrase in", juce::dontSendNotification);
        meterLabel.setFont(juce::FontOptions(11.0f));
        meterLabel.setColour(juce::Label::textColourId, Theme::Colors::TextSecondary);
        addChildComponent(meterLabel);
        addTransform(straightButton, "4/4", "rephrase_4_4",
                     "turns the score into 4/4. from 6/8 the tempo changes, so the bars last as "
                     "long as they did; from 3/4 or 7/8 the tempo stays and the end of each bar "
                     "is held longer");
        addTransform(rephraseButton, "6/8", "rephrase_6_8",
                     "turns the score into 6/8, two dotted-quarter beats per bar. keeps the "
                     "pitches and chord order, and changes the tempo so the bars last as long "
                     "as they did");
        addTransform(sevensButton, "7/8", "rephrase_7_8",
                     "turns the score into 7/8 at the same tempo by shortening or holding the last "
                     "beat of each bar. a song that's already in 7/8 often transcribes as 3/4 or "
                     "4/4: then the notes stay put and only the bar lines move. "
                     "writes a bass line on the instrument lane so " + model + " feels the 7; an "
                     "instrument melody moves to the vocal lane where that one rests. "
                     "works best up to about 120 bpm");
        addTransform(backingButton, "+ bass line", "backing_6_8",
                     "optional. try it if a 6/8 render drifts back into 4/4: it swaps the instrument "
                     "lane for a simple bass line that marks the two beats of each bar, so " + model
                     + " holds the 6/8. an instrument melody moves to the vocal lane where that one "
                     "rests");

        const juce::String pitchTip =
            "transpose: drag up or down to move every note, the key and the chords by "
            "semitones. double-click for 0. whole octaves leave the key and chords alone";
        pitchKnob.setSliderStyle(juce::Slider::RotaryHorizontalVerticalDrag);
        pitchKnob.setTextBoxStyle(juce::Slider::NoTextBox, false, 0, 0);
        pitchKnob.setRange(-24.0, 24.0, 1.0);
        pitchKnob.setValue(0.0, juce::dontSendNotification);
        pitchKnob.setDoubleClickReturnValue(true, 0.0);
        pitchKnob.setMouseDragSensitivity(160);
        pitchKnob.setColour(juce::Slider::rotarySliderFillColourId, Theme::Colors::PrimaryRed);
        pitchKnob.setColour(juce::Slider::rotarySliderOutlineColourId, Theme::Colors::ButtonInactive);
        pitchKnob.setColour(juce::Slider::thumbColourId, Theme::Colors::TextPrimary);
        pitchKnob.setTooltip(pitchTip);
        // A drag is applied when it ends; a click, double-click or wheel step
        // at once. An edit already out picks up where the knob is when it lands.
        pitchKnob.onValueChange = [this]()
        {
            updatePitchLabel();
            if (!pitchKnob.isMouseButtonDown())
                applyPitch();
        };
        pitchKnob.onDragEnd = [this]() { applyPitch(); };
        addChildComponent(pitchKnob);

        pitchLabel.setFont(juce::FontOptions(12.0f, juce::Font::bold));
        pitchLabel.setColour(juce::Label::textColourId, Theme::Colors::TextPrimary);
        pitchLabel.setJustificationType(juce::Justification::centredLeft);
        pitchLabel.setTooltip(pitchTip);
        addChildComponent(pitchLabel);
        updatePitchLabel();

        undoButton.setButtonText("undo");
        undoButton.setTooltip("steps back one quick edit, the knob included");
        undoButton.onClick = [this]()
        {
            if (history.empty() || busy) return;
            const auto previous = history.back();
            history.pop_back();
            editor.setText(previous.abc, juce::dontSendNotification);
            pitchApplied = previous.pitch;
            meterResult = previous.meterResult;
            meterSource = previous.meterSource;
            pitchKnob.setValue(pitchApplied, juce::dontSendNotification);
            updatePitchLabel();
            revalidate();
            updateTransformButtons();
        };
        undoButton.setVisible(false);
        addChildComponent(undoButton);

        // Where the quick edits go, and why they are not there when they are not.
        editsNote.setFont(juce::FontOptions(11.0f));
        editsNote.setColour(juce::Label::textColourId, Theme::Colors::TextSecondary);
        editsNote.setText("quick edits: asking " + model + " which it offers...", juce::dontSendNotification);
        addAndMakeVisible(editsNote);

        revalidate();
        fetchTransforms();
    }

    ~YueyScorePopout() override
    {
        // Keep whatever they left in the boxes, so closing the window is not a
        // way to lose an edit.
        if (onSave)
            onSave(editor.getText(), promptEditor.getText().trim());
    }

    void resized() override
    {
        auto area = getLocalBounds().reduced(10);
        title.setBounds(area.removeFromTop(20));
        meta.setBounds(area.removeFromTop(16));
        area.removeFromTop(6);

        auto promptRow = area.removeFromTop(26);
        promptLabel.setBounds(promptRow.removeFromLeft(74));
        diceButton.setBounds(promptRow.removeFromRight(26).reduced(0, 1));
        promptRow.removeFromRight(4);
        promptEditor.setBounds(promptRow.reduced(0, 1));
        area.removeFromTop(6);

        auto buttons = area.removeFromBottom(32);
        renderButton.setBounds(buttons.removeFromRight(140).reduced(2, 0));
        buttons.removeFromRight(4);
        closeButton.setBounds(buttons.removeFromRight(70).reduced(2, 0));
        buttons.removeFromRight(4);
        revertButton.setBounds(buttons.removeFromRight(70).reduced(2, 0));
        buttons.removeFromRight(4);
        copyButton.setBounds(buttons.removeFromRight(70).reduced(2, 0));

        // The row is always there: the edits once yuey lists them, otherwise a
        // line saying why not.
        auto edits = area.removeFromBottom(40);
        area.removeFromBottom(2);
        editsNote.setBounds(edits);
        if (undoButton.isVisible())
        {
            auto row = edits;
            for (auto* button : { &halfTimeButton, &doubleTimeButton })
                if (button->isVisible())
                    button->setBounds(row.removeFromLeft(44).reduced(1, 6));
            if (pitchKnob.isVisible())
            {
                row.removeFromLeft(10);
                pitchKnob.setBounds(row.removeFromLeft(40));
                pitchLabel.setBounds(row.removeFromLeft(52));
                row.removeFromLeft(6);
            }
            if (meterLabel.isVisible())
            {
                auto meters = area.removeFromBottom(30);
                meterLabel.setBounds(meters.removeFromLeft(74));
                for (auto* button : { &straightButton, &rephraseButton, &sevensButton })
                    if (button->isVisible())
                        button->setBounds(meters.removeFromLeft(54).reduced(1, 2));
                meters.removeFromLeft(8);
                backingButton.setBounds(meters.removeFromLeft(110).reduced(1, 2));
            }
            std::vector<juce::Component*> rest;
            for (auto* button : { &melodyToInsButton, &swapButton, &dropChordsButton })
                if (button->isVisible()) rest.push_back(button);
            rest.push_back(&undoButton);
            const int width = row.getWidth() / static_cast<int>(rest.size());
            for (auto* component : rest)
                component->setBounds(row.removeFromLeft(width).reduced(1, 6));
        }

        if (followsScore)
        {
            auto follow = area.removeFromBottom(26);
            followLabel.setBounds(follow.removeFromLeft(74));
            followBox.setBounds(follow.removeFromLeft(130).reduced(0, 1));
            follow.removeFromLeft(8);
            followHint.setBounds(follow);
        }

        status.setBounds(area.removeFromBottom(20));
        area.removeFromBottom(4);
        editor.setBounds(area);
    }

private:
    void updateFollowHint()
    {
        // Sending a score defaults the server to melody, which quietly drops a
        // chord edit. Saying so is the difference between an edit landing and
        // the user wondering why it did not.
        followHint.setText(followBox.getSelectedId() == 2
            ? "your chords are binding too"
            : "chord edits are advisory; yuey reharmonises", juce::dontSendNotification);
    }

    void revalidate()
    {
        const auto check = checkYueyAbc(editor.getText());
        const auto shape = yuey::readScoreShape(editor.getText());
        showMeter(check.ok ? shape.meter() : juce::String());
        if (check.ok && shape.pairedSevens)
        {
            const bool fast = shape.musicalBpm() > 122.0;
            setStatus(juce::String(shape.musicalBars()) + " bars of 7/8 at "
                          + yuey::abcTempoText(shape.musicalBpm(), true)
                          + (fast ? " bpm; this fast it often comes out in 4/4"
                                  : " bpm, written as 4/4 + 3/4 at twice the tempo"),
                      fast ? juce::Colours::orange : Theme::Colors::TextSecondary);
            return;
        }
        // The meter comes first: a transcription can hear a song in another one.
        const auto counted = shape.meter().isNotEmpty() && shape.bpm > 0.0
            ? juce::String(shape.bars) + " bars of " + shape.meter() + " at "
                  + yuey::abcTempoText(shape.bpm, true) + " bpm"
            : check.message;
        setStatus(check.ok ? counted : "check: " + check.message,
                  check.ok ? Theme::Colors::TextSecondary : juce::Colours::orange);
    }

    // Lights the button of the meter the score is in, and offers the bass line
    // only where it does something.
    void showMeter(const juce::String& meter)
    {
        straightButton.setToggleState(meter == "4/4", juce::dontSendNotification);
        rephraseButton.setToggleState(meter == "6/8", juce::dontSendNotification);
        sevensButton.setToggleState(meter == "7/8", juce::dontSendNotification);
        backingButton.setVisible(meter == "6/8" && supported.contains("backing_6_8"));
    }

    void close()
    {
        if (auto* dialog = findParentComponentOfClass<juce::DialogWindow>())
            dialog->exitModalState(0);
    }

    void addTransform(CustomButton& button, const juce::String& label, const juce::String& op,
                      const juce::String& tooltip)
    {
        button.setButtonText(label);
        button.setTooltip(tooltip);
        button.getProperties().set("op", op);
        button.onClick = [this, op]() { applyTransform(op, 0); };
        button.setVisible(false);
        addChildComponent(button);
        transformButtons.push_back(&button);
    }

    void setStatus(const juce::String& text, juce::Colour colour)
    {
        status.setText(text, juce::dontSendNotification);
        status.setColour(juce::Label::textColourId, colour);
    }

    void updateTransformButtons()
    {
        bool any = false;
        for (auto* button : transformButtons)
        {
            const bool shown = supported.contains(button->getProperties()["op"].toString());
            button->setVisible(shown);
            button->setEnabled(!busy);
            any = any || shown;
        }
        const bool pitch = supported.contains("transpose");
        pitchKnob.setVisible(pitch);
        pitchLabel.setVisible(pitch);
        any = any || pitch;
        meterLabel.setVisible(straightButton.isVisible() || rephraseButton.isVisible()
                              || sevensButton.isVisible());
        showMeter(yuey::readScoreShape(editor.getText()).meter());
        undoButton.setVisible(any);
        undoButton.setEnabled(!busy && !history.empty());
        editsNote.setVisible(!any);
    }

    void updatePitchLabel()
    {
        const int value = juce::roundToInt(pitchKnob.getValue());
        pitchLabel.setText(value == 0 ? juce::String("0 st")
                                      : (value > 0 ? "+" : "") + juce::String(value) + " st",
                           juce::dontSendNotification);
    }

    // The knob shows how far the score has been transposed since the window
    // opened; the box is moved by the difference from what it last had.
    void applyPitch()
    {
        if (busy)
            return; // the edit in flight calls back here when it lands
        const int delta = juce::jlimit(-24, 24, juce::roundToInt(pitchKnob.getValue()) - pitchApplied);
        if (delta != 0)
            applyTransform("transpose", delta);
    }

    static juce::String unchangedMessage(const juce::String& op)
    {
        if (op == "melody_to_instrument")
            return "the vocal lane has no notes to move; the melody is already on the instrument lane";
        if (op == "drop_chords")
            return "there are no chord symbols to remove";
        if (op == "swap_lanes")
            return "both lanes are empty";
        if (op == "rephrase_6_8")
            return "the score is already in 6/8";
        if (op == "rephrase_4_4")
            return "the score is already in 4/4";
        if (op == "rephrase_7_8")
            return "the score is already in 7/8";
        if (op == "backing_6_8")
            return "the bass line is already there";
        return "nothing to change";
    }

    void showEditsNote(const juce::String& text)
    {
        editsNote.setText("quick edits: " + text, juce::dontSendNotification);
        editsNote.setVisible(true);
    }

    // Which quick edits this backend takes, from its /health.
    void fetchTransforms()
    {
        if (healthUrl.isEmpty())
        {
            showEditsNote("no " + model + " backend is set");
            return;
        }
        juce::Component::SafePointer<YueyScorePopout> safe(this);
        const auto url = healthUrl;
        juce::Thread::launch([safe, url]()
        {
            juce::String text;
            int statusCode = 0;
            try
            {
                auto options = juce::URL::InputStreamOptions(juce::URL::ParameterHandling::inAddress)
                    .withConnectionTimeoutMs(4000)
                    .withStatusCode(&statusCode)
                    .withExtraHeaders("Accept: application/json");
                if (auto stream = ServiceRequests::open(juce::URL(url), options))
                    text = stream->readEntireStreamAsString();
            }
            catch (...) {}

            juce::MessageManager::callAsync([safe, text, statusCode]()
            {
                auto* self = safe.getComponent();
                if (self == nullptr)
                    return;
                if (statusCode < 200 || statusCode >= 300)
                {
                    self->showEditsNote(statusCode > 0
                        ? self->model + " answered HTTP " + juce::String(statusCode) + " - is it running?"
                        : self->model + " did not answer - is it running?");
                    return;
                }
                juce::StringArray ops;
                // The parsed var owns the object: keep it alive while it is read.
                const auto health = juce::JSON::parse(text);
                if (auto* object = health.getDynamicObject())
                    if (auto* list = object->getProperty("score_transforms").getArray())
                        for (const auto& op : *list)
                            ops.add(op.toString());
                self->supported = ops;
                self->updateTransformButtons();
                if (ops.isEmpty())
                    self->showEditsNote("this " + self->model + " is older and offers none; update it to get them");
                self->resized();
            });
        });
    }

    void applyTransform(const juce::String& op, int semitones)
    {
        if (busy || transformUrl.isEmpty())
            return;
        busy = true;
        updateTransformButtons();
        setStatus("editing...", Theme::Colors::TextSecondary);

        const auto before = editor.getText();
        // One meter after another starts from the score as it was before the
        // first, so trying them all changes it only once.
        const bool meter = op.startsWith("rephrase_");
        const auto source = meter && before == meterResult ? meterSource : before;
        juce::DynamicObject::Ptr body = new juce::DynamicObject();
        body->setProperty("abc", source);
        body->setProperty("op", op);
        if (op == "transpose")
            body->setProperty("semitones", semitones);
        const auto json = juce::JSON::toString(juce::var(body.get()));

        juce::Component::SafePointer<YueyScorePopout> safe(this);
        const auto url = transformUrl;
        juce::Thread::launch([safe, url, json, before, source, meter, op, semitones]()
        {
            juce::String text;
            int statusCode = 0;
            try
            {
                auto options = juce::URL::InputStreamOptions(juce::URL::ParameterHandling::inAddress)
                    .withConnectionTimeoutMs(10000)
                    .withStatusCode(&statusCode)
                    .withExtraHeaders("Content-Type: application/json\r\nAccept: application/json");
                if (auto stream = ServiceRequests::open(juce::URL(url).withPOSTData(json), options))
                    text = stream->readEntireStreamAsString();
            }
            catch (...) {}

            juce::MessageManager::callAsync([safe, text, statusCode, before, source, meter, op, semitones]()
            {
                auto* self = safe.getComponent();
                if (self == nullptr)
                    return;
                self->busy = false;

                const auto response = juce::JSON::parse(text);
                auto* object = response.getDynamicObject();
                if (object == nullptr || !static_cast<bool>(object->getProperty("success")))
                {
                    auto error = yueyErrorText(object);
                    if (error.isEmpty())
                        error = statusCode > 0 ? "HTTP " + juce::String(statusCode)
                                               : self->model + " did not answer";
                    self->updateTransformButtons();
                    self->setStatus("edit failed: " + error, juce::Colours::orange);
                    // Put the knob back where the score is, so it does not retry.
                    if (op == "transpose")
                    {
                        self->pitchKnob.setValue(self->pitchApplied, juce::dontSendNotification);
                        self->updatePitchLabel();
                    }
                    return;
                }

                // The box may have been typed in while the edit was out; the
                // answer is for what was sent, so an edit that raced is dropped.
                if (self->editor.getText() != before)
                {
                    self->updateTransformButtons();
                    self->setStatus("the score changed while that edit ran; try again",
                                    juce::Colours::orange);
                    if (op == "transpose")
                    {
                        self->pitchKnob.setValue(self->pitchApplied, juce::dontSendNotification);
                        self->updatePitchLabel();
                    }
                    return;
                }
                // Going back to the meter it started in brings the old score back.
                const auto edited = static_cast<bool>(object->getProperty("changed"))
                    ? yuey::withPlayableTempo(object->getProperty("abc").toString()) : source;
                if (edited == before)
                {
                    self->updateTransformButtons();
                    self->setStatus(unchangedMessage(op), Theme::Colors::TextSecondary);
                    return;
                }

                self->history.push_back({ before, self->pitchApplied, self->meterResult, self->meterSource });
                if (op == "transpose")
                    self->pitchApplied += semitones;
                self->editor.setText(edited, juce::dontSendNotification);
                if (meter)
                    self->meterSource = source;
                if (meter || (op == "backing_6_8" && before == self->meterResult))
                    self->meterResult = self->editor.getText();
                self->revalidate();
                self->updateTransformButtons();
                self->applyPitch(); // the knob may have moved on while this ran
                // Half of an odd tempo rounds; the backend says so, and inside a
                // project at the old tempo that is worth knowing.
                const auto note = object->getProperty("note").toString();
                if (note.isNotEmpty())
                    self->setStatus(note, juce::Colours::orange);
            });
        });
    }

    const juce::String model;
    const bool followsScore;
    juce::String originalAbc;
    juce::String healthUrl, transformUrl;
    // Gives a new prompt for the current one, or an empty string with the reason.
    std::function<juce::String(const juce::String&, juce::String&)> onRoll;
    std::function<void(const juce::String&, bool, const juce::String&)> onRender;
    std::function<void(const juce::String&, const juce::String&)> onSave;

    juce::Label title, meta, status, followLabel, followHint, editsNote, promptLabel;
    juce::TextEditor editor;
    CustomTextEditor promptEditor;
    CustomButton diceButton;
    CustomComboBox followBox;
    CustomButton copyButton, revertButton, renderButton, closeButton;
    CustomButton halfTimeButton, doubleTimeButton, melodyToInsButton, swapButton,
                 dropChordsButton, straightButton, rephraseButton, sevensButton, backingButton, undoButton;
    juce::Label meterLabel;
    juce::Slider pitchKnob;
    juce::Label pitchLabel;
    std::vector<CustomButton*> transformButtons;
    juce::StringArray supported;
    int pitchApplied = 0; // semitones the box has been moved by
    // What the last meter button made, and the score it made it from.
    juce::String meterResult, meterSource;
    // All of that before each quick edit, for undo.
    struct Edit { juce::String abc; int pitch; juce::String meterResult, meterSource; };
    std::vector<Edit> history;
    bool busy = false;
    // This window is its own top-level window, out of reach of the editor's
    // tooltip window, so it needs one of its own for any tooltip to show.
    juce::TooltipWindow tooltipWindow { this, 500 };

    JUCE_DECLARE_NON_COPYABLE_WITH_LEAK_DETECTOR(YueyScorePopout)
};
} // namespace

void Gary4juceAudioProcessorEditor::openYueyScoreEditor()
{
    if (!hasYueyScore())
        return;

    const bool aceMusic = yueyScore.aceMusic;
    juce::String summary;
    const auto shape = yuey::readScoreShape(yueyScore.workingAbc);
    if (shape.pairedSevens)
        summary << shape.musicalBars() << " bars of 7/8 at "
                << yuey::abcTempoText(shape.musicalBpm(), aceMusic) << " bpm";
    else if (yueyScore.bars > 0)
        summary << yueyScore.bars << " bars";
    if (yueyScore.workingTempo > 0.0)
    {
        if (summary.isNotEmpty()) summary << "  ·  ";
        summary << "Q:" << yuey::abcTempoText(yueyScore.workingTempo, aceMusic);
        // The original stays available until they save over it, so say which
        // number is in the box and what it used to be.
        if (yueyScore.syncedToHost)
        {
            summary << " synced to project";
            if (yueyScore.originalTempo > 0.0
                && yuey::abcTempoText(yueyScore.originalTempo, aceMusic)
                    != yuey::abcTempoText(yueyScore.workingTempo, aceMusic))
                summary << " (" << yueyScore.modelName() << " wrote "
                        << yuey::abcTempoText(yueyScore.originalTempo, aceMusic) << ")";
        }
    }
    if (yueyScore.sourceOp.isNotEmpty())
    {
        if (summary.isNotEmpty()) summary << "  ·  ";
        summary << "from " << yueyScore.sourceOp;
    }
    if (!yueyScore.alignedToAudio)
        summary << "  ·  the output was edited after this was rendered";

    // Create, remix and continue share one prompt, so this is the prompt the
    // model's tab shows, whichever sub-tab made the score.
    const auto service = aceMusic ? ServiceType::AceMusic : ServiceType::Yuey;
    const juce::String initialPrompt = yueyScorePrompt();

    juce::Component::SafePointer<Gary4juceAudioProcessorEditor> safeThis = this;
    // Asked directly rather than gated on the reachability snapshot, which can
    // lag a backend that just came up; the answer decides.
    auto* content = new YueyScorePopout(
        yueyScore.modelName(), !aceMusic, yueyScore.workingAbc, yueyScore.originalAbc, summary,
        getServiceUrl(service, "/health"),
        getServiceUrl(service, "/score/transform"),
        initialPrompt,
        [safeThis, aceMusic](const juce::String& current, juce::String& problem) -> juce::String
        {
            auto* editor = safeThis.getComponent();
            if (editor == nullptr)
                return {};
            if (aceMusic)
                return ace_music_prompts::pick(editor->aceMusicUI != nullptr && editor->aceMusicUI->getCreateInstrumental(),
                                               current, juce::Random::getSystemRandom());
            // The render below is a create-style job, so it rolls from create's pool.
            return editor->pickYueyDicePrompt(editor->currentYueyCreateInstrumental, current, problem);
        },
        [safeThis](const juce::String& abc, bool fullScore, const juce::String& prompt)
        {
            if (auto* editor = safeThis.getComponent())
                editor->renderYueyScore(abc, fullScore, prompt);
        },
        [safeThis](const juce::String& abc, const juce::String& prompt)
        {
            if (auto* editor = safeThis.getComponent())
            {
                editor->saveYueyWorkingScore(abc);
                editor->saveYueyScorePrompt(prompt);
            }
        });

    juce::DialogWindow::LaunchOptions options;
    options.content.setOwned(content);
    options.content->setSize(760, 560);
    options.dialogTitle = yueyScore.modelName() + " score";
    options.dialogBackgroundColour = juce::Colour(0xff1e1e1e);
    options.escapeKeyTriggersCloseButton = true;
    options.useNativeTitleBar = true;
    options.resizable = true;
    options.useBottomRightCornerResizer = true;
    options.componentToCentreAround = this;
    if (auto* window = options.launchAsync())
        window->setResizeLimits(520, 360, 1400, 1100);
}

void Gary4juceAudioProcessorEditor::saveYueyWorkingScore(const juce::String& abc)
{
    if (!hasYueyScore() || abc.trim().isEmpty() || abc == yueyScore.workingAbc)
        return;

    yueyScore.workingAbc = abc;
    yueyScore.workingTempo = readAbcTempo(abc);
    yueyScore.bars = countYueyScoreBars(abc);
    // Once they have edited it by hand the tempo is theirs, not something we
    // rewrote from the host.
    yueyScore.syncedToHost = false;
    persistYueyScore();
}

juce::String Gary4juceAudioProcessorEditor::yueyScorePrompt() const
{
    if (yueyScore.aceMusic)
        return aceMusicUI != nullptr ? aceMusicUI->getCreatePrompt() : juce::String();
    return currentYueyCreatePrompt.trim();
}

void Gary4juceAudioProcessorEditor::saveYueyScorePrompt(const juce::String& prompt)
{
    if (prompt.trim() == yueyScorePrompt())
        return;
    if (yueyScore.aceMusic)
    {
        setAceMusicPrompt(prompt.trim());
        return;
    }

    // It is the yuey tab's prompt, so what the window shows and what the tab
    // shows never disagree.
    setYueyPrompt(prompt);
    updateYueyEnablementSnapshot();
}

void Gary4juceAudioProcessorEditor::renderYueyScore(const juce::String& abc, bool fullScore,
                                                     const juce::String& prompt)
{
    if (abc.trim().isEmpty())
    {
        showStatusMessage("the score is empty - nothing to render", 3000);
        return;
    }
    const bool aceMusic = yueyScore.aceMusic;
    const auto model = yueyScore.modelName();
    if (!isServiceReachable(aceMusic ? ServiceType::AceMusic : ServiceType::Yuey))
    {
        showStatusMessage(model + " not reachable - check connection first", 4000);
        return;
    }
    if (isGenerating)
    {
        showStatusMessage(model + " is already working on something", 3000);
        return;
    }

    saveYueyWorkingScore(abc);
    saveYueyScorePrompt(prompt);
    if (aceMusic)
    {
        renderEditedAceMusicScore(abc);
        return;
    }

    // Rendering a score is a yuey job, so put the user where the progress and
    // the result are going to appear.
    if (currentTab != ModelTab::Yuey)
        switchToTab(ModelTab::Yuey);

    // The score carries the notes; the prompt still carries the sound. Worth
    // saying, but not worth refusing over: the score is the point here.
    if (currentYueyCreatePrompt.trim().isEmpty())
        showStatusMessage("rendering the score with no style prompt", 4000);

    const bool instrumental = currentYueyCreateInstrumental;
    auto payload = makeYueySongPayload(currentYueyCreatePrompt, currentCareyLyrics, instrumental,
        yueyAcceptsFlac ? "flac" : "wav");
    payload->setProperty("abc", abc);
    // With a score the server defaults to melody, which leaves a chord edit
    // advisory. Say which one the user picked rather than relying on that.
    payload->setProperty("symbolic_mode", fullScore ? "full" : "melody");
    payload->setProperty("seed", yueyUI != nullptr ? yueyUI->getSeed() : -1);
    // A score render is a create-style job whichever sub-tab is showing.
    addYueyStyle(*payload, true);
    addYueySampling(*payload, false);

    submitSongJson("/generate", juce::JSON::toString(juce::var(payload.get())),
                   ActiveOp::YueyGenerate, "rendering the edited score");
    editedScoreTempo = readAbcTempo(abc);
}

void Gary4juceAudioProcessorEditor::renderEditedAceMusicScore(const juce::String& edited)
{
    const auto abc = yuey::withPlayableTempo(edited);
    if (!aceMusicUI)
        return;
    // Put the user where the progress and the result are going to appear.
    if (currentTab != ModelTab::Carey || !careyShowsAceMusic)
    {
        careyShowsAceMusic = true;
        if (currentTab == ModelTab::Carey)
        {
            showCareySubTab(true);
            resized();
        }
        else
            switchToTab(ModelTab::Carey);
    }

    readAceMusicJob(YueyUI::SubTab::Create);
    if (aceMusicJob.prompt.isEmpty())
    {
        showStatusMessage("add a style prompt to render this score", 4000);
        return;
    }
    // At the score's own tempo, unlike a remix: it is what they edited.
    const double seconds = yuey::readScoreShape(abc).seconds();
    if (seconds <= 0.0 || seconds > kAceMusicMaximumSeconds)
    {
        showStatusMessage("use a score with a tempo, a meter and complete bars, up to 10 minutes", 5000);
        return;
    }
    auto payload = makeAceMusicPayload();
    payload->setProperty("abc", abc);
    setAceMusicLength(*payload, seconds);
    submitSongJson("/generate", juce::JSON::toString(juce::var(payload.get())),
                   ActiveOp::AceMusicGenerate, "rendering the edited score");
    editedScoreTempo = readAbcTempo(abc);
}

void Gary4juceAudioProcessorEditor::recordYueyLastSeed(juce::DynamicObject* completedResponse,
                                                       bool aceMusic)
{
    if (completedResponse == nullptr)
        return;

    // The seed the render actually used: the one the user held, or the one the
    // backend picked for a -1. The status carries it at the top level; meta
    // carries it too, for a backend that only puts it there.
    auto seed = completedResponse->getProperty("seed");
    if (seed.isVoid())
        if (auto* meta = completedResponse->getProperty("meta").getDynamicObject())
            seed = meta->getProperty("seed");
    const auto text = seed.toString().trim();
    if (text.isEmpty())
        return;

    if (aceMusic)
    {
        if (aceMusicUI)
            aceMusicUI->setLastSeed(text);
        return;
    }
    currentYueyLastSeed = text;
    if (yueyUI != nullptr)
        yueyUI->setLastSeed(text);
}

void Gary4juceAudioProcessorEditor::reportYueyWarnings(juce::DynamicObject* completedResponse)
{
    if (completedResponse == nullptr)
        return;

    // The backend already says when a render ran out of semantic budget before
    // the model ended the song. Without surfacing it, a truncated result is
    // indistinguishable from a short one that simply finished.
    const auto warnings = completedResponse->getProperty("warnings");
    const auto* entries = warnings.getArray();
    if (entries == nullptr || entries->isEmpty())
        return;

    juce::StringArray notable;
    for (const auto& entry : *entries)
    {
        const auto text = entry.toString().trim();
        // The best-effort instrumental note fires on every instrumental job and
        // says nothing about this one, so it stays out of the status line.
        if (text.isEmpty() || text.containsIgnoreCase("best-effort"))
            continue;
        notable.add(text);
    }

    if (notable.isEmpty())
        return;

    showStatusMessage("yuey: " + notable.joinIntoString("; "), 9000);
    DBG("Yuey warnings: " + notable.joinIntoString(" | "));
}
