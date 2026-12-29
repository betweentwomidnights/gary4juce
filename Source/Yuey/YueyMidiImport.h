// SPDX-FileCopyrightText: 2025-2026 Kevin Griffing
// SPDX-License-Identifier: AGPL-3.0-only

// Reads MIDI or a saved MIDI Live Clip into the plain ticks YueyMidiScore works from. Everything that can only
// be known from the file itself is decided here: more than one part, drums, bends and
// controllers, a meter that changes. Whatever isn't clean enough to write down exactly comes
// back as a short error, not as a quietly thinned-out clip.
//
// MRT2 on the darius tab reads the same files for their notes alone. It plays whatever it is
// given, so ReadFor::Notes takes what a score can't hold.

#pragma once

#include <JuceHeader.h>

#include "YueyMidiScore.h"

namespace yueymidi
{
struct ReadResult
{
    bool ok = false;
    juce::String error;
    Clip clip;
    int drumNotes = 0;  // left out of the clip; only ReadFor::Notes gets this far with any
};

enum class ReadFor
{
    Score,  // one part, exactly as a score can write it, or an error
    Notes   // every pitched note: all tracks and channels together, any timing, the sustain pedal
            // as longer notes. Bends and other controllers are ignored and drums are counted.
};

ReadResult readMidiFile(const juce::File& file, ReadFor purpose = ReadFor::Score);
// Notes from one saved Ableton Live Clip; devices are never instantiated.
ReadResult readAbletonClip(const juce::File& file, ReadFor purpose = ReadFor::Score);
ReadResult readInputFile(const juce::File& file, ReadFor purpose = ReadFor::Score); // .alc or standard MIDI

// "10 bars · 20s at 120 BPM", the one line a slot shows under a loaded file.
juce::String summaryText(const Score& score, int bpm);
}
