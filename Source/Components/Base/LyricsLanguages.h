// SPDX-FileCopyrightText: 2025-2026 Kevin Griffing
// SPDX-License-Identifier: AGPL-3.0-only

#pragma once

#include "CustomComboBox.h"

// The languages ACE-Step and ACE Music take for lyrics, offered in the lyrics
// windows of both. The choice is shared, as the lyrics are.
namespace lyrics_languages
{
struct Language { const char* code; const char* name; };

inline constexpr Language kLanguages[] = {
    { "en", "English" }, { "ar", "Arabic" }, { "az", "Azerbaijani" }, { "bn", "Bengali" },
    { "bg", "Bulgarian" }, { "yue", "Cantonese" }, { "ca", "Catalan" }, { "zh", "Chinese" },
    { "hr", "Croatian" }, { "cs", "Czech" }, { "da", "Danish" }, { "nl", "Dutch" },
    { "fi", "Finnish" }, { "fr", "French" }, { "de", "German" }, { "el", "Greek" },
    { "ht", "Haitian Creole" }, { "he", "Hebrew" }, { "hi", "Hindi" }, { "hu", "Hungarian" },
    { "is", "Icelandic" }, { "id", "Indonesian" }, { "it", "Italian" }, { "ja", "Japanese" },
    { "ko", "Korean" }, { "la", "Latin" }, { "lt", "Lithuanian" }, { "ms", "Malay" },
    { "ne", "Nepali" }, { "no", "Norwegian" }, { "fa", "Persian" }, { "pl", "Polish" },
    { "pt", "Portuguese" }, { "pa", "Punjabi" }, { "ro", "Romanian" }, { "ru", "Russian" },
    { "sa", "Sanskrit" }, { "sr", "Serbian" }, { "sk", "Slovak" }, { "es", "Spanish" },
    { "sw", "Swahili" }, { "sv", "Swedish" }, { "tl", "Tagalog" }, { "ta", "Tamil" },
    { "te", "Telugu" }, { "th", "Thai" }, { "tr", "Turkish" }, { "uk", "Ukrainian" },
    { "ur", "Urdu" }, { "vi", "Vietnamese" },
};

// Fills the menu and picks `code`, or English when it isn't one of these.
inline void fill(CustomComboBox& combo, const juce::String& code)
{
    int selected = 1;
    for (int i = 0; i < (int) std::size(kLanguages); ++i)
    {
        combo.addItem(kLanguages[i].name, i + 1);
        if (code == kLanguages[i].code)
            selected = i + 1;
    }
    combo.setSelectedId(selected, juce::dontSendNotification);
}

inline juce::String selectedCode(const CustomComboBox& combo)
{
    const int index = combo.getSelectedId() - 1;
    return index >= 0 && index < (int) std::size(kLanguages) ? kLanguages[index].code : "en";
}
}
