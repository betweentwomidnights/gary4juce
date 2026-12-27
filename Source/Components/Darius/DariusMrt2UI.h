// SPDX-FileCopyrightText: 2025-2026 Kevin Griffing
// SPDX-License-Identifier: AGPL-3.0-only

#pragma once

#include <JuceHeader.h>

#include "../Base/BpmControl.h"
#include "../Base/CustomButton.h"
#include "../Base/CustomComboBox.h"
#include "../Base/CustomSlider.h"
#include "../Base/CustomTextEditor.h"
#include "../Yuey/YueyMidiSlot.h"
#include "DariusRender.h"
#include "DariusStyles.h"
#include "../../Utils/CustomLookAndFeel.h"
#include "../../Yuey/YueyMidiImport.h"

#include <functional>

// MRT2 plays the notes it is given in the styles it is given, where MRT3 accompanies a
// recording. Like MRT3 it runs in the darius server that gary4local starts, through POST /generate.
class DariusMrt2UI : public juce::Component
{
public:
    // The same two files the yuey tab takes, and that yuey and ace export. A file with
    // everything in it can go in either.
    enum class Lane { Melody = 0, Chords };
    // Where the notes come from. darius writes out the melody and chords of a recording or an
    // output, and MRT2 plays those. It doesn't hear the audio itself.
    enum class Source { Midi = 0, Recording, Output };

    DariusMrt2UI();
    ~DariusMrt2UI() override;

    void resized() override;

    // The server and where it is, for the status line. A non-empty problem
    // explains why rendering is off.
    void setServerStatus(const juce::String& problem, const juce::String& location);
    // The MRT2 checkpoints the server found, from /health's generateModels.
    void setModels(const juce::var& models);
    // Why darius can't write out audio, or empty when it can.
    void setAudioProblem(const juce::String& problem);
    // How long each one is, or 0 for none.
    void setAudioSources(double recordingSeconds, double outputSeconds);
    Source getSource() const { return source; }
    // The longest audio darius takes, and whether it can change styles over a render.
    void setServerLimits(int maxAudioSeconds, bool takesCurves);

    // For the automation panel beside the plugin: the lanes, and the time they cover.
    DariusStyles& getStyles() { return styles; }
    const DariusRender::Meter& getMeter() const { return meter; }
    double getRangeSeconds() const; // of the next render, or 0 before there is anything to play
    // The host's tempo in quarter notes and in its meter's beats, and the meter's numerator.
    void setHostTempo(double quarterBpm, double beatBpm, int beatsPerBar);
    // The standalone app has no host, so the tempo is set here, in 4/4.
    void setStandalone(bool isStandalone);
    void setStandaloneBpm(double bpm);
    void setGenerating(bool generating);
    void setVisibleForTab(bool visible);

    void loadMidi(Lane lane, const juce::File& file);
    void clearMidi(Lane lane);
    // What /generate needs, less the notes and the length when they come from audio:
    // DariusRender::addHeard puts those in. Unless "use seed" is on, this rolls a new seed and shows it, as on
    // the MRT3 tab.
    juce::var makeRequest();
    bool canGenerate() const { return blocker().isEmpty(); }
    juce::Rectangle<int> getTitleBounds() const { return titleBounds; }

    juce::String serializeState() const;
    void restoreState(const juce::String& json);

    std::function<void(double)> onBpmChanged;       // standalone only
    std::function<void()> onGenerate;
    std::function<void()> onStateChanged;

private:
    struct MidiLane
    {
        explicit MidiLane(const juce::String& name) : slot(name) {}
        YueyMidiSlot slot;
        juce::File file;
        yueymidi::ReadResult midi;
        bool refused() const { return file != juce::File() && !midi.ok; }
    };
    MidiLane& laneFor(Lane lane) { return lane == Lane::Melody ? melody : chords; }
    bool plays(const MidiLane& lane) const;
    int midiBars() const; // the longer of the two, so parts rendered alone line up
    void setupBox(CustomComboBox& box, const juce::StringArray& items, int selected, const juce::String& tip);
    void setupSoundSlider(CustomSlider& slider, juce::Label& label, const juce::String& name,
                          double min, double max, double step, double fallback, const juce::String& tip);
    void setAdvancedOpen(bool open);
    void resetSound();
    void updateSeedEditor();
    void setSource(Source next);
    void updateSource();
    double audioSeconds() const { return source == Source::Recording ? recordingSeconds : outputSeconds; }
    void updateMidiSlots();
    void updateTempo();
    void updateEnablement();
    bool drumsOff() const;
    void stateChanged();
    juce::String blocker() const; // why generate is off, or empty
    int layoutContent(int width);
    static juce::Label& styleLabel(juce::Label& label, const juce::String& text);

    // Laid out like the MRT3 tab: title and status on top, generate at the
    // bottom, and everything between them scrolls when the panel is short.
    CustomLookAndFeel scrollLookAndFeel;
    juce::Component content;
    juce::Viewport viewport;
    juce::Label titleLabel;
    juce::Label statusLabel;

    juce::Label sourceLabel;
    juce::ToggleButton midiButton, recordingButton, outputButton;
    juce::Label audioLabel; // in place of the midi slots
    MidiLane melody { "melody" }, chords { "chords" };
    juce::Label playLabel;
    CustomComboBox playBox; // both parts or one, when there are two
    juce::Label lengthLabel;
    juce::Label tempoLabel;
    BpmControl bpmControl;
    juce::Label modelLabel;
    CustomComboBox modelBox;
    juce::Label notesLabel;
    CustomComboBox notesBox;
    juce::Label drumsLabel;
    CustomComboBox drumsBox;
    juce::Label pulseLabel;
    CustomComboBox pulseBox;
    juce::Label countInLabel;
    CustomComboBox countInBox;
    DariusStyles styles;

    CustomButton advancedButton;
    CustomButton defaultsButton;
    juce::Label seedLabel;
    CustomTextEditor seedEditor;
    juce::ToggleButton useSeedToggle;
    juce::Label attackLabel;
    CustomComboBox attackBox;
    juce::Label styleGuidanceLabel, noteGuidanceLabel, drumGuidanceLabel, temperatureLabel, topKLabel;
    CustomSlider styleGuidanceSlider, noteGuidanceSlider, drumGuidanceSlider, temperatureSlider, topKSlider;
    bool advancedOpen = false;
    CustomButton generateButton;
    juce::Label hintLabel;

    DariusRender::Meter meter;
    juce::StringArray modelIds;
    juce::String wantedModel; // the saved choice, kept while the server is away
    juce::String serverProblem { "checking gary4local..." };
    juce::String serverLocation;
    juce::String audioProblem;
    double recordingSeconds = 0.0, outputSeconds = 0.0;
    int maxAudioSeconds = 600;
    bool serverTakesCurves = false;
    Source source = Source::Midi;
    bool standalone = false;
    bool generating = false;
    juce::Rectangle<int> titleBounds;
};
