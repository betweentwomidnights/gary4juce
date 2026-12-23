// SPDX-FileCopyrightText: 2025-2026 Kevin Griffing
// SPDX-License-Identifier: AGPL-3.0-only

#pragma once

#include <JuceHeader.h>

namespace yuey
{
// yuey's scores carry whole tempos; ACE Music's keep a project's decimals.
inline juce::String abcTempoText(double bpm, bool fractional)
{
    return fractional ? juce::String(bpm, 3).trimCharactersAtEnd("0").trimCharactersAtEnd(".")
                      : juce::String(juce::roundToInt(bpm));
}

// Replace the header tempo, preserving the beat unit, notes and line endings.
inline juce::String retimeAbcTempo(const juce::String& abc, double bpm, bool fractional = false)
{
    if (!std::isfinite(bpm) || bpm <= 0.0)
        return abc;
    for (int start = 0; start < abc.length();)
    {
        const int newline = abc.indexOfChar(start, '\n');
        const int end = newline < 0 ? abc.length() : newline;
        const auto line = abc.substring(start, end);
        const int equals = line.indexOfChar('=');
        if (line.trimStart().startsWith("Q:") && equals >= 0)
        {
            const int valueEnd = line.endsWithChar('\r') ? end - 1 : end;
            return abc.substring(0, start + equals + 1)
                + abcTempoText(bpm, fractional) + abc.substring(valueEnd);
        }
        start = end + 1;
    }
    return abc;
}
} // namespace yuey
