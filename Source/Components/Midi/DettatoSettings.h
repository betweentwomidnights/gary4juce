// SPDX-FileCopyrightText: 2025-2026 Kevin Griffing
// SPDX-License-Identifier: AGPL-3.0-only

/*
  ==============================================================================
    DettatoSettings.h

    Settings panel for audio to MIDI: install or remove dettato, choose GPU or
    CPU, and try it. Shown in a DialogWindow from the settings menu, and by a
    "midi" handle until dettato is installed.
  ==============================================================================
*/

#pragma once

#include <JuceHeader.h>
#include "../Base/CustomButton.h"
#include "../../Dettato/DettatoRuntime.h"

#include <memory>

class DettatoSettings : public juce::Component,
                        private juce::Timer
{
    friend struct MidiPartsTest;

public:
    static constexpr auto kUseGpuPreference = "dettatoUseGpu";

    DettatoSettings(std::shared_ptr<dettato::DettatoService> service, juce::PropertiesFile& preferences);
    ~DettatoSettings() override;

    void paint(juce::Graphics& g) override;
    void resized() override;

private:
    void timerCallback() override;
    void refresh();

    std::shared_ptr<dettato::DettatoService> service;
    juce::PropertiesFile& preferences;

    juce::Label title, subtitle, installStatus, licence, gpuHint, jobStatus, storage;
    CustomButton installButton { "install" }, testButton { "test" }, cancelButton { "cancel" };
#if JUCE_MAC
    juce::ToggleButton gpuToggle { "use the GPU (Metal)" };
#else
    juce::ToggleButton gpuToggle { "use the GPU (Vulkan)" };
#endif
    double progressValue = 0.0;
    juce::ProgressBar progressBar { progressValue };
    bool renderedRunning = false;   // whether the last refresh() drew a running job
    juce::String lastMessage;
    bool lastMessageIsError = false;

    JUCE_DECLARE_NON_COPYABLE_WITH_LEAK_DETECTOR(DettatoSettings)
};
