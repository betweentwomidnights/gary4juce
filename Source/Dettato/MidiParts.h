// SPDX-FileCopyrightText: 2025-2026 Kevin Griffing
// SPDX-License-Identifier: AGPL-3.0-only

#pragma once

#include <JuceHeader.h>

#include <vector>

// The notes of a recording, one part per instrument, and the MIDI files they are dragged out as.
namespace midi_parts
{
    struct Note
    {
        double onset = 0.0, offset = 0.0;   // seconds from the start of the audio
        int pitch = 60, velocity = 100;
    };

    struct Part
    {
        juce::String name;                  // "electric bass", "drums"
        bool isDrum = false;
        std::vector<Note> notes;            // by onset
        juce::MemoryBlock file;             // a part that came as a MIDI file (a score's lane) is dragged as it is
    };

    // A MIDI file that lines up with the audio when both start at the same place in a project at bpm:
    // the notes stay where they were played, and the clip is as long as the audio.
    // For a file that is dropped along with others, trackOfItsOwn keeps the tempo in a track apart from the
    // notes, as in the scores yuey and ACE Music send: Live gives each of those files a track, and lays
    // single-track files out one after another on the same one.
    juce::MemoryBlock writeFile(const Part& part, double bpm, double seconds, bool trackOfItsOwn = false);

    // A MIDI file as a part, to draw it. No notes if it cannot be read.
    Part readFile(const juce::String& name, const juce::MemoryBlock& file);
}
