// SPDX-FileCopyrightText: 2025-2026 Kevin Griffing
// SPDX-License-Identifier: AGPL-3.0-only

#pragma once

#include "MidiParts.h"

// The tempo of a recording, for the standalone app, where no project gives one.
namespace midi_parts
{
    // The tempo the notes were played at, or 0 if there are too few to tell. It can be half or double
    // what a listener would tap.
    double tempoOf(const std::vector<Part>& parts);

    // The tempo a generation asked for, from what gary keeps about an output (GenerationMetadata.h), or 0.
    // Modes that start from audio send one too, and it need not be the audio's.
    double requestedTempo(const juce::var& metadata);

    // The one to write midi at. What was asked for is a round number and settles half or double, so it
    // stands unless the notes were plainly played at another tempo.
    double chooseTempo(double heard, double requested, double otherwise);
}
