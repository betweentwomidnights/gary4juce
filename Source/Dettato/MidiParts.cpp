// SPDX-FileCopyrightText: 2025-2026 Kevin Griffing
// SPDX-License-Identifier: AGPL-3.0-only

#include "MidiParts.h"

#include <algorithm>

namespace midi_parts
{
    juce::MemoryBlock writeFile(const Part& part, double bpm, double seconds, bool trackOfItsOwn)
    {
        constexpr int ticksPerBeat = 960;
        const double ticksPerSecond = ticksPerBeat * bpm / 60.0;
        const int channel = part.isDrum ? 10 : 1;

        struct Event { juce::int64 tick; bool on; int pitch, velocity; };
        std::vector<Event> events;
        juce::int64 end = juce::roundToInt(seconds * ticksPerSecond);
        for (size_t i = 0; i < part.notes.size(); ++i)
        {
            const auto& note = part.notes[i];
            const auto on = (juce::int64) std::llround(juce::jmax(0.0, note.onset) * ticksPerSecond);
            auto off = (juce::int64) std::llround(note.offset * ticksPerSecond);
            // The key has to come up before it goes down again, or the second note loses its end.
            bool repeated = false;
            for (size_t j = i + 1; j < part.notes.size() && part.notes[j].onset < note.offset; ++j)
                if (part.notes[j].pitch == note.pitch)
                {
                    const auto next = (juce::int64) std::llround(part.notes[j].onset * ticksPerSecond);
                    repeated = next <= on;
                    off = juce::jmin(off, next);
                    break;
                }
            if (repeated)
                continue;
            off = juce::jmax(off, on + 1);
            events.push_back({ on, true, note.pitch, juce::jlimit(1, 127, note.velocity) });
            events.push_back({ off, false, note.pitch, 0 });
            end = juce::jmax(end, off);
        }
        std::stable_sort(events.begin(), events.end(), [](const Event& a, const Event& b)
        {
            return a.tick != b.tick ? a.tick < b.tick : (!a.on && b.on);
        });

        juce::MidiMessageSequence track;
        track.addEvent(juce::MidiMessage::textMetaEvent(3, part.name));
        const auto tempo = juce::MidiMessage::tempoMetaEvent(juce::roundToInt(60000000.0 / bpm));
        if (!trackOfItsOwn)
            track.addEvent(tempo);
        for (const auto& event : events)
            track.addEvent(event.on ? juce::MidiMessage::noteOn(channel, event.pitch, (juce::uint8) event.velocity)
                                    : juce::MidiMessage::noteOff(channel, event.pitch), (double) event.tick);
        track.addEvent(juce::MidiMessage::endOfTrack(), (double) end);

        juce::MidiFile file;
        file.setTicksPerQuarterNote(ticksPerBeat);
        if (trackOfItsOwn)
        {
            juce::MidiMessageSequence conductor;
            // REAPER names the track it makes after the first one in the file.
            conductor.addEvent(juce::MidiMessage::textMetaEvent(3, part.name));
            conductor.addEvent(tempo);
            conductor.addEvent(juce::MidiMessage::endOfTrack(), (double) end);
            file.addTrack(conductor);
        }
        file.addTrack(track);
        juce::MemoryOutputStream out;
        file.writeTo(out, trackOfItsOwn ? 1 : 0);
        return out.getMemoryBlock();
    }

    Part readFile(const juce::String& name, const juce::MemoryBlock& bytes)
    {
        Part part;
        part.name = name;
        part.file = bytes;
        juce::MemoryInputStream in(bytes, false);
        juce::MidiFile file;
        if (!file.readFrom(in))
            return part;
        file.convertTimestampTicksToSeconds();
        for (int t = 0; t < file.getNumTracks(); ++t)
        {
            juce::MidiMessageSequence track(*file.getTrack(t));
            track.updateMatchedPairs();
            for (const auto* event : track)
                if (event->message.isNoteOn())
                {
                    const double onset = event->message.getTimeStamp();
                    const double offset = event->noteOffObject != nullptr
                        ? event->noteOffObject->message.getTimeStamp() : onset + 0.1;
                    part.notes.push_back({ onset, offset, event->message.getNoteNumber(),
                                           event->message.getVelocity() });
                }
        }
        std::stable_sort(part.notes.begin(), part.notes.end(),
                         [](const Note& a, const Note& b) { return a.onset < b.onset; });
        return part;
    }
}
