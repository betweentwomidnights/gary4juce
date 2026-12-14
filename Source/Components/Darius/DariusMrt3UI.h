// SPDX-FileCopyrightText: 2025-2026 Kevin Griffing
// SPDX-License-Identifier: AGPL-3.0-only

#pragma once

#include <JuceHeader.h>

#include "../Base/CustomButton.h"
#include "../Base/CustomComboBox.h"
#include "../Base/CustomSlider.h"
#include "../Base/CustomTextEditor.h"
#include "../../Utils/CustomLookAndFeel.h"

#include <functional>
#include <vector>

// MRT3 renders an accompaniment for a whole recording in one request to the
// darius server that gary4local runs. Unlike MRT1 there's no backend to set
// up and no model to warm: gary4local starts the server and holds the model.
class DariusMrt3UI : public juce::Component
{
public:
    DariusMrt3UI();
    ~DariusMrt3UI() override;

    void paint(juce::Graphics&) override;
    void resized() override;

    // The server and where it is, for the status line. A non-empty problem
    // explains why rendering is off.
    void setServerStatus(const juce::String& problem, const juce::String& location);
    // Tempo and meter from the host, for priming. Zero means the host hasn't
    // given them, as in the standalone app.
    void setHostTempo(double beatBpm, int beatsPerBar);
    void setAudioSourceRecording(bool useRecording);
    void setAudioSourceAvailability(bool recordingAvailable, bool outputAvailable);
    void setGenerating(bool generating);
    void setVisibleForTab(bool visible);

    bool getAudioSourceRecording() const { return audioSourceRecording; }
    juce::String getRole() const;
    int getPrimeBars() const;
    juce::Array<juce::var> getStyles() const;
    // Adds the seed, sampling and guidance to a render request. Unless "use seed"
    // is on, this rolls a new seed and shows it greyed out, so ticking "use seed"
    // repeats that take.
    void addSoundSettings(juce::DynamicObject& request);
    juce::Rectangle<int> getTitleBounds() const { return titleBounds; }

    juce::String serializeState() const;
    void restoreState(const juce::String& json);

    std::function<void(bool)> onAudioSourceChanged; // true = recording, false = output
    std::function<void()> onGenerate;
    std::function<void()> onStateChanged;

private:
    struct StyleRow
    {
        std::unique_ptr<CustomTextEditor> text;
        std::unique_ptr<CustomSlider> weight;
        std::unique_ptr<CustomButton> dice;
        std::unique_ptr<CustomButton> remove;
        int diceCategory = 0; // instrument, mood, genre in turn
    };

    void addStyleRow(const juce::String& text, double weight);
    void rollStyle(CustomTextEditor* editor);
    void setupSoundSlider(CustomSlider& slider, juce::Label& label, const juce::String& name,
                          double min, double max, double step, double fallback, const juce::String& tip);
    void setAdvancedOpen(bool open);
    void resetSound();
    void updateSeedEditor();
    void removeStyleRow(int index);
    void updateSourceButtons();
    void updateEnablement();
    void stateChanged();
    int layoutContent(int width);
    static void drawDice(juce::Graphics& g, juce::Rectangle<float> bounds, bool hovered, bool pressed);
    static juce::Label& styleLabel(juce::Label& label, const juce::String& text);

    // Title and status stay on top and the generate button stays at the
    // bottom. Everything between them scrolls when the panel is short.
    CustomLookAndFeel scrollLookAndFeel;
    juce::Component content;
    juce::Viewport viewport;
    juce::Label titleLabel;
    juce::Label statusLabel;
    juce::Label sourceLabel;
    juce::ToggleButton recordingButton;
    juce::ToggleButton outputButton;
    juce::Label roleLabel;
    CustomComboBox roleBox;
    juce::Label primingLabel;
    CustomComboBox primingBox;
    juce::Label tempoLabel;
    juce::Label stylesLabel;
    CustomButton addStyleButton;
    std::vector<StyleRow> styleRows;

    // Seed, sampling and guidance for sound design, folded away by default.
    CustomButton advancedButton;
    CustomButton defaultsButton;
    juce::Label seedLabel;
    CustomTextEditor seedEditor;
    juce::ToggleButton useSeedToggle;
    juce::Label styleGuidanceLabel, audioGuidanceLabel, roleGuidanceLabel, temperatureLabel, topKLabel;
    CustomSlider styleGuidanceSlider, audioGuidanceSlider, roleGuidanceSlider, temperatureSlider, topKSlider;
    bool advancedOpen = false;
    CustomButton generateButton;
    juce::Label hintLabel;

    juce::String serverProblem { "checking gary4local..." };
    juce::String serverLocation;
    double hostBeatBpm = 0.0;
    int hostBeatsPerBar = 0;
    bool audioSourceRecording = true;
    bool recordingAvailable = false;
    bool outputAvailable = false;
    bool generating = false;
    juce::Rectangle<int> titleBounds;

    static constexpr int maxStyles = 4;
};
