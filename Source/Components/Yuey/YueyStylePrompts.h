// SPDX-FileCopyrightText: 2025-2026 Kevin Griffing
// SPDX-License-Identifier: AGPL-3.0-only

#pragma once

#include <JuceHeader.h>

// A trained yuey style's dice prompt, from one of its training captions.
// Those read "<trigger>. <style>." (before yuey v0.3.6, "<trigger>.
// Instrumental music. <style>."). The trigger is the user's to type, like a
// spell, so the dice roll the style alone. The trigger is dropped only as a
// whole word at the start, followed by punctuation.
inline juce::String yueyStyleDicePrompt(const juce::String& caption, const juce::String& trigger)
{
    auto prompt = caption.trim();
    const auto word = trigger.trim();
    if (word.isNotEmpty() && prompt.startsWithIgnoreCase(word))
    {
        const auto rest = prompt.substring(word.length());
        if (rest.isEmpty())
            return {};
        if (juce::String(".,:;").containsChar(rest[0]))
            prompt = rest.substring(1).trimStart();
    }
    constexpr const char* boilerplate = "Instrumental music.";
    if (prompt.startsWithIgnoreCase(boilerplate))
        prompt = prompt.substring((int) std::strlen(boilerplate)).trimStart();
    return prompt;
}
