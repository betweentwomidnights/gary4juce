// SPDX-FileCopyrightText: 2025-2026 Kevin Griffing
// SPDX-License-Identifier: AGPL-3.0-only

// Draws the MRT3 tab offscreen, so a change to the parts it shares with the MRT2 tab can be
// compared with how it looked before. Usage: mrt3_snapshot.exe OUTPUT_FOLDER

#include "../../Source/Components/Darius/DariusMrt3UI.h"

#include "snapshot.h"

int main(int argc, char** argv)
{
    juce::ScopedJuceInitialiser_GUI gui;
    const juce::File folder(juce::File::getCurrentWorkingDirectory().getChildFile(argc > 1 ? argv[1] : "."));
    folder.createDirectory();
    DariusMrt3UI ui;
    bool drawn = true;
    ui.setServerStatus({}, "localhost:8008");
    ui.setAudioSourceAvailability(true, true);
    ui.setHostTempo(84.0, 4);
    drawn &= saveSnapshot(ui, folder.getChildFile("mrt3-1-default.png"), 400, 420);
    ui.restoreState(R"({"role":"drums","primingBars":4,"styles":[{"text":"Brush kit","weight":1.0},{"text":"Dub reggae","weight":0.4},{"text":"","weight":0.0}],"advancedOpen":true,"seed":"7","useSeed":true,"temperature":0.8})");
    drawn &= saveSnapshot(ui, folder.getChildFile("mrt3-2-styles-advanced.png"), 400, 700);
    drawn &= saveSnapshot(ui, folder.getChildFile("mrt3-3-short.png"), 340, 300);
    std::cout << ui.serializeState() << "\n";
    return drawn ? 0 : 1;
}
