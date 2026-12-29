// SPDX-FileCopyrightText: 2025-2026 Kevin Griffing
// SPDX-License-Identifier: AGPL-3.0-only

#pragma once

#include <JuceHeader.h>

#include <map>
#include <vector>

#include "YueyScoreTempo.h"

// ACE Music plays a score marked M:7/8 in 4/4. It plays sevens when each bar is
// written as a 4/4 bar and a 3/4 bar at twice the tempo, an eighth as a quarter,
// over a 2+2+3 bass line. "Paired sevens" below means a score written that way.
namespace yuey
{
struct ScoreShape
{
    double quarters = 0.0;  // the longest voice, in quarter notes as written
    double bpm = 0.0;       // quarter notes a minute as written; 0 without a Q:
    int bars = 0;           // as written, so two for each bar of paired sevens
    bool pairedSevens = false;
    juce::String written;   // the meter the full bars share, or empty

    // As a player would count it: "4/4", "7/8", or empty when the bars differ.
    juce::String meter() const { return pairedSevens ? juce::String("7/8") : written; }
    double seconds() const { return bpm > 0.0 ? 60.0 * quarters / bpm : 0.0; }
    int musicalBars() const { return pairedSevens ? (bars + 1) / 2 : bars; }
    double musicalBpm() const { return pairedSevens ? bpm / 2.0 : bpm; }
};

inline ScoreShape readScoreShape(const juce::String& abc)
{
    const auto fraction = [](const juce::String& text)
    {
        const auto parts = juce::StringArray::fromTokens(text.trim(), "/", "");
        if (parts.size() != 2 || parts[0].getIntValue() <= 0 || parts[1].getIntValue() <= 0)
            return 0.0;
        return static_cast<double>(parts[0].getIntValue()) / parts[1].getIntValue();
    };
    struct Voice { juce::String meter; juce::StringArray bars; };
    ScoreShape shape;
    juce::String headerMeter;
    bool inBody = false;
    juce::String name;
    std::map<juce::String, Voice> voices;
    juce::StringArray lines;
    lines.addLines(abc);
    for (const auto& raw : lines)
    {
        const auto line = raw.upToFirstOccurrenceOf("%", false, false).trim();
        if (line.isEmpty())
            continue;
        if (line.startsWith("M:"))
        {
            // A meter in the body belongs to the voice it is written under.
            if (inBody) voices[name].meter = line.substring(2).trim();
            else headerMeter = line.substring(2).trim();
        }
        else if (line.startsWith("Q:"))
            shape.bpm = 4.0 * fraction(line.substring(2).upToFirstOccurrenceOf("=", false, false))
                * line.fromFirstOccurrenceOf("=", false, false).getDoubleValue();
        else if (line.startsWith("V:"))
        {
            name = line.substring(2).trim().upToFirstOccurrenceOf(" ", false, false);
            inBody = inBody || line == "V: " + name;
        }
        else if (line.length() < 2 || line[1] != ':')
        {
            // SheetSage2 and the MIDI importer write one completed measure per barline.
            // Count each voice separately and treat a double barline as one boundary.
            auto& voice = voices[name];
            bool inBarline = true;
            for (const auto c : line)
            {
                if (c == '|')
                {
                    if (!inBarline)
                        voice.bars.add(voice.meter.isNotEmpty() ? voice.meter : headerMeter);
                    inBarline = true;
                }
                else if (juce::CharacterFunctions::isLetter(c))
                    inBarline = false;
            }
        }
    }
    for (const auto& [key, voice] : voices)
    {
        double quarters = 0.0;
        for (const auto& bar : voice.bars)
            quarters += 4.0 * fraction(bar);
        shape.quarters = juce::jmax(shape.quarters, quarters);
        if (voice.bars.size() <= shape.bars)
            continue;
        shape.bars = voice.bars.size();
        shape.pairedSevens = shape.bars > 1;
        // The opening bar can be a pickup, in a meter of its own.
        shape.written = voice.bars[voice.bars.size() - 1];
        for (int i = 0; i < voice.bars.size(); ++i)
        {
            shape.pairedSevens = shape.pairedSevens && voice.bars[i] == (i % 2 == 0 ? "4/4" : "3/4");
            if (voice.bars[i] != shape.written && (i > 0 || fraction(voice.bars[i]) >= 0.75))
                shape.written.clear();
        }
    }
    return shape;
}

// The Q: for paired sevens at a project's tempo. ACE Music only plays them in
// seven at a whole tempo: at 236, 239 and 240 every take did, at 236.4 and 239.4
// none did. So a project at 119.7 gets 119.5.
inline double sevensTempoFor(double projectBpm)
{
    return (double) juce::roundToInt(2.0 * projectBpm);
}

// The Q: that puts a score on a project's grid.
inline double projectTempoFor(const juce::String& abc, double projectBpm)
{
    return readScoreShape(abc).pairedSevens ? sevensTempoFor(projectBpm) : projectBpm;
}

// Paired sevens at a whole tempo, and any other score as it is.
inline juce::String withPlayableTempo(const juce::String& abc)
{
    const auto shape = readScoreShape(abc);
    const double whole = (double) juce::roundToInt(shape.bpm);
    return shape.pairedSevens && shape.bpm != whole ? retimeAbcTempo(abc, whole, true) : abc;
}

// The MIDI of paired sevens, back at the project's note values: every note half
// as long, the tempo halved with it, and the bars marked 7/8.
inline juce::MemoryBlock midiFromPairedSevens(const juce::MemoryBlock& bytes)
{
    juce::MemoryInputStream input(bytes, false);
    juce::MidiFile source;
    if (!source.readFrom(input) || source.getTimeFormat() <= 0 || source.getTimeFormat() > 0x3fff)
        return bytes;
    juce::MidiFile result;
    result.setTicksPerQuarterNote(2 * source.getTimeFormat());
    for (int index = 0; index < source.getNumTracks(); ++index)
    {
        juce::MidiMessageSequence track;
        bool marked = false;
        for (const auto* event : *source.getTrack(index))
        {
            auto message = event->message;
            const double at = message.getTimeStamp();
            if (message.isTimeSignatureMetaEvent())
            {
                if (std::exchange(marked, true)) continue;
                message = juce::MidiMessage::timeSignatureMetaEvent(7, 8);
            }
            else if (message.isTempoMetaEvent())
                message = juce::MidiMessage::tempoMetaEvent(
                    juce::roundToInt(2.0e6 * message.getTempoSecondsPerQuarterNote()));
            message.setTimeStamp(at);
            track.addEvent(message);
        }
        result.addTrack(track);
    }
    juce::MemoryBlock out;
    juce::MemoryOutputStream stream(out, false);
    if (!result.writeTo(stream, source.getNumTracks() == 1 ? 0 : 1))
        return bytes;
    stream.flush();
    return out;
}

// One bar of the bass line under paired sevens, in L:1/16: the chord's root low
// where a group starts and an octave up on the other eighths.
inline juce::String sevensBacking(const juce::String& chord, bool firstHalf)
{
    const auto letter = chord.substring(0, 1);
    const juce::String accidental = chord[1] == '#' ? "^" : chord[1] == 'b' ? "_" : "=";
    const bool belowMiddleC = letter == "A" || letter == "B";
    const auto low = accidental + letter + (belowMiddleC ? "," : "") + "4";
    const auto high = accidental + (belowMiddleC ? letter : letter.toLowerCase()) + "4";
    return firstHalf ? low + high + low + high + "|" : low + high + high + "|";
}
} // namespace yuey
