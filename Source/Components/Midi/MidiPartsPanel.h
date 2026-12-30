// SPDX-FileCopyrightText: 2025-2026 Kevin Griffing
// SPDX-License-Identifier: AGPL-3.0-only

/*
  ==============================================================================
    MidiPartsPanel.h

    The small panel under a "midi" handle: the parts that were heard, each with
    its notes drawn, to drag into the DAW one by one or together. It either
    waits for a dettato transcription, showing its progress, or opens on parts
    that already exist (the lanes of the score an output was rendered from).
  ==============================================================================
*/

#pragma once

#include <JuceHeader.h>
#include "../Base/CustomButton.h"
#include "../../Dettato/DettatoRuntime.h"

#include <memory>

class MidiPartsPanel : public juce::Component,
                       private juce::Timer
{
    friend struct MidiPartsTest;

public:
    struct Host
    {
        std::function<void(const std::vector<midi_parts::Part>&, double, juce::Component*)> drag;   // parts, seconds
        std::function<double()> tempo;      // the project's, for the hint
        std::function<void()> close;
    };

    // Waits for service's transcription named key, whose job the editor has started, or shows it at
    // once if it is done.
    MidiPartsPanel(const juce::String& title, std::shared_ptr<dettato::DettatoService> service,
                   const juce::String& key, Host host);
    // Shows these. alignment says how they sit in a project, since they carry their own timing.
    MidiPartsPanel(const juce::String& title, std::vector<midi_parts::Part> parts, double seconds,
                   const juce::String& alignment, Host host);
    ~MidiPartsPanel() override;

    static constexpr int kWidth = 344;
    int preferredHeight() const;
    std::function<void()> onHeightChanged;

    void paint(juce::Graphics& g) override;
    void resized() override;
    bool keyPressed(const juce::KeyPress& key) override;

private:
    class Row;

    void setup(const juce::String& title);
    void timerCallback() override;
    void showParts(std::vector<midi_parts::Part> newParts, double newSeconds);
    bool waiting() const { return service != nullptr && parts.empty() && message.isEmpty(); }

    std::shared_ptr<dettato::DettatoService> service;   // null for parts that came with the panel
    juce::String jobKey;
    Host host;
    std::vector<midi_parts::Part> parts;
    double seconds = 0.0;
    juce::String alignment, message;

    juce::Label title, hint;
    CustomButton closeButton;
    juce::Component rowsContent;
    juce::Viewport rowsViewport;
    std::vector<std::unique_ptr<Row>> rows;
    double progressValue = -1.0;
    juce::ProgressBar progressBar { progressValue };
    juce::Label status;
    double startedMs = 0.0;

    JUCE_DECLARE_NON_COPYABLE_WITH_LEAK_DETECTOR(MidiPartsPanel)
};
