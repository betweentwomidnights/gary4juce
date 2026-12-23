// SPDX-FileCopyrightText: 2025-2026 Kevin Griffing
// SPDX-License-Identifier: AGPL-3.0-only

#pragma once

#include <JuceHeader.h>

#include "../Base/BpmControl.h"
#include "../Base/CustomButton.h"
#include "../Base/CustomComboBox.h"
#include "../Base/CustomSlider.h"
#include "../Base/CustomTextEditor.h"
#include "YueyMidiSlot.h"
#include "../../Utils/CustomLookAndFeel.h"
#include "../../Utils/ScrollingPanel.h"
#include "../../Utils/Theme.h"

#include <functional>
#include <memory>
#include <vector>

// The tab for the models that render from a score: yuey (YuE2), and ACE Music
// under carey. Both create, remix and continue through the same two-voice ABC,
// so they share every control here; the model decides the names shown and the
// few rows only one of them has.
class YueyUI final : public juce::Component
{
public:
    enum class Model { Yuey, AceMusic };
    enum class SubTab { Create = 0, Remix, Continue };
    // The longest source ACE Music's audio continuation takes. An older server takes less
    // and is asked before each render.
    static constexpr double kAceMusicMaximumAudioSourceSeconds = 240.0;
    enum class ContinuationMethod { Score = 0, Audio };

    explicit YueyUI(Model model = Model::Yuey);
    ~YueyUI() override;

    void paint(juce::Graphics&) override;
    void resized() override;
    int getPreferredHeight(int width);

    void setVisibleForTab(bool visible) { setVisible(visible); }
    juce::Rectangle<int> getTitleBounds() const { return titleBounds; }

    SubTab getCurrentSubTab() const { return currentSubTab; }
    void setCurrentSubTab(SubTab tab);
    ContinuationMethod getContinuationMethod() const { return continuationMethod; }
    void setContinuationMethod(ContinuationMethod method);

    juce::String getCreatePrompt() const { return createPromptEditor.getText().trim(); }
    juce::String getRemixPrompt() const { return remixPromptEditor.getText().trim(); }
    juce::String getContinuePrompt() const { return continuePromptEditor.getText().trim(); }
    void setCreatePrompt(const juce::String& text);
    void setRemixPrompt(const juce::String& text);
    void setContinuePrompt(const juce::String& text);

    juce::String getLyricsText() const { return lyricsText; }
    void setLyricsText(const juce::String& text);
    // ACE Music sings in a named language; yuey takes none and doesn't show it.
    juce::String getLyricsLanguage() const { return lyricsLanguage; }
    void setLyricsLanguage(const juce::String& code) { lyricsLanguage = code; }

    bool getCreateInstrumental() const { return createInstrumental; }
    // Off means we write the score ourselves and the model never plans one.
    bool getCreateLetYueyPlan() const { return createLetYueyPlan; }
    void setCreateLetYueyPlan(bool enabled);
    bool getRemixInstrumental() const { return remixInstrumental; }
    void setCreateInstrumental(bool enabled);
    void setRemixInstrumental(bool enabled);

    double getBpm() const { return isStandalone ? bpmControl.getValue() : hostBpm; }
    void setBpm(double bpm);
    void setIsStandalone(bool standalone);
    juce::String getKey() const;
    bool isKeyNone() const;
    void setKey(const juce::String& key);
    juce::String getMeter() const;
    void setMeter(const juce::String& meter);

    // -1 unless "use seed" is on, which the backend reads as "pick one".
    juce::int64 getSeed() const;
    bool getUseSeedEnabled() const { return useSeedToggle.getToggleState(); }
    juce::String getSeedText() const { return seedEditor.getText().trim(); }
    void setSeedState(bool enabled, const juce::String& seedText);
    juce::String getLastSeed() const { return lastSeed; }
    void setLastSeed(const juce::String& seed);

    // A trained yuey style: one LoRA shared by all three sub-tabs, as the
    // prompt and seed are. `names` go back to the backend; `labels` are what
    // the dropdown shows, in the same order. `forcesInstrumental` says, per
    // style, whether it was trained on the frozen instrumental companion
    // (missing entries count as yes). While such a style applies the
    // instrumental toggle reads on and cannot be changed; the user's own
    // choice is kept underneath. A style trained without it leaves the
    // toggle alone.
    void setAvailableLoras(const juce::StringArray& names, const juce::StringArray& labels,
                           const juce::Array<bool>& forcesInstrumental = {});
    bool getUseLora() const { return useLoraToggle.getToggleState() && !loraOptionValues.isEmpty(); }
    void setUseLora(bool enabled);
    juce::String getSelectedLora() const;
    void setSelectedLora(const juce::String& name);
    double getLoraStrength() const { return loraStrengthSlider.getValue(); }
    void setLoraStrength(double strength);
    // On, and the current sub-tab can send one. Audio continuation cannot.
    bool loraApplies() const;
    // A style applies and it needs an instrumental request.
    bool loraForcesInstrumental() const;

    // How yuey samples every render. The defaults are yue2-server's own; the
    // editor sends only values moved off them, so the server keeps its say on
    // the rest (its guidance differs by mode, for one).
    struct Sampling
    {
        double temperature = 1.0;
        double topP = 0.95;
        int topK = 100;
        double repetitionPenalty = 1.2;
        int odeSteps = 32;
        double guidance = 1.0;
        // The score planner's own sampler, used only while yuey writes the score.
        double scoreTemperature = 0.7;
        double scoreTopP = 0.9;
        int scoreTopK = 30;
    };
    // "default" is the server's; "balanced", "focused" and "exploratory" are a
    // YuE2 LoRA author's tested profiles (sv-billie); "custom" is anything else.
    static Sampling samplingPreset(const juce::String& profile);
    static bool sameSampling(const Sampling& a, const Sampling& b);
    Sampling getSampling() const;
    juce::String getSamplingProfile() const;
    void setSampling(const Sampling& sampling, const juce::String& profile);
    bool getAdvancedOpen() const { return advancedOpen; }
    void setAdvancedOpen(bool open);
    // Yuey writes the score itself: create with "let yuey plan", or a score
    // continuation. Only then does the score planner's sampling apply.
    bool scorePlanningApplies() const;

    bool getCreateFixedBars() const { return createFixedBars; }
    // "let ... choose" is on offer and picked, so the model decides the length.
    bool createsNaturalLength() const { return createLengthIsAChoice() && !createFixedBars; }
    int getCreateBars() const;
    void setCreateLength(bool fixedBars, int bars);

    bool getContinueFixedBars() const { return continueFixedBars; }
    int getContinueBars() const;
    void setContinueLength(bool fixedBars, int bars);

    juce::String getTranscriptionMode() const;
    void setTranscriptionMode(const juce::String& mode);

    bool getAudioSourceRecording() const { return audioSourceRecording; }
    void setAudioSourceRecording(bool recording);
    void setAudioSourceAvailability(bool recordingAvailable, bool outputAvailable);

    // MIDI as a third source beside recording and output, for remix and continue. It is yuey's
    // own choice: the recording/output state is shared with the other models and stays theirs.
    // The editor reads the files; this only shows what it found.
    enum class MidiLane { Melody = 0, Chords };
    bool getMidiSourceSelected() const { return midiSourceSelected; }
    void setMidiSourceSelected(bool selected);  // no notification, for restoring state
    void showMidiEmpty(MidiLane lane);
    void showMidiLoaded(MidiLane lane, const juce::File& file, const juce::String& summary);
    void showMidiInvalid(MidiLane lane, const juce::File& file, const juce::String& error);
    // One line under both slots, for what only the pair can say, like different lengths.
    void setMidiNote(const juce::String& text);

    void setGenerateButtonEnabled(bool canCreate, bool canRemix, bool canContinue,
                                  bool generating);
    // adoptTempo is false inside a host: the project owns the tempo, and the
    // score is retimed to it rather than the other way round.
    void applyPlanMetadata(const juce::String& abc, bool adoptTempo);

    // The backend holds a planner-chosen score to a ceiling. Seconds, where 0
    // means that backend is unbounded and a negative value means we have not
    // heard back yet. It only reaches the tooltips: the buttons are 128px and
    // "let yuey choose" already fills them.
    void setNaturalLengthCeiling(double seconds);

    std::function<void(SubTab)> onSubTabChanged;
    std::function<void()> onLayoutHeightChanged;
    std::function<void(ContinuationMethod)> onContinuationMethodChanged;
    std::function<void(SubTab, const juce::String&)> onPromptChanged;
    std::function<void(const juce::String&)> onLyricsChanged;
    std::function<void(const juce::String&)> onLyricsLanguageChanged;
    std::function<void(bool)> onAudioSourceChanged;
    std::function<void(bool)> onMidiSourceChanged;
    std::function<void(MidiLane, const juce::File&)> onMidiFile;  // dropped or picked
    std::function<void(MidiLane)> onMidiCleared;
    std::function<void()> onPlanningChanged;
    std::function<void()> onLoraChanged;  // toggle, choice or strength
    std::function<void()> onSamplingChanged;  // a profile, a slider or the advanced toggle
    // Which tab asked. The editor owns the pool and the prompt fields, so it
    // decides what a roll means; this only reports that one happened.
    std::function<void(SubTab)> onDice;
    std::function<void()> onCreate;
    std::function<void()> onRemix;
    std::function<void()> onContinue;

    // The dice, drawn here so the score window's matches the one beside the prompt.
    static void drawDiceIcon(juce::Graphics& g, juce::Rectangle<float> bounds,
                             bool isHovered, bool isPressed);

private:
    enum class PromptTarget { Create = 0, Remix, Continue };

    const Model model;
    bool isAceMusic() const { return model == Model::AceMusic; }
    juce::String modelName() const { return isAceMusic() ? "ACE Music" : "yuey"; }

    void addToContent(juce::Component& component);
    int layoutContent(int width);
    // Everything outside the scrolling content: title, tabs, tempo rows and the
    // footer that holds the action button.
    int chromeHeight() const
    {
        return (isAceMusic() ? 0 : kTitleHeight) + (currentSubTab == SubTab::Create ? 92 : 76)
            + ScrollingPanel::kFooterHeight;
    }
    // ACE Music's sub-tab under carey already names it.
    static constexpr int kTitleHeight = 28;
    int preferredHeight = 0;
    void updateSubTabState();
    void updateLengthState();
    void updateInfoLabel();
    void updateInstrumentalState();
    void updateLoraState();
    void updateAdvancedState();
    void samplingEdited();
    void updateSourceState();
    // The midi slots show on remix and continue while "midi" is the source; create is unchanged.
    bool midiActive() const { return midiSourceSelected && currentSubTab != SubTab::Create; }
    // Appending to the source audio itself: its tempo is the source's.
    bool continuesAudio() const
    {
        return currentSubTab == SubTab::Continue && continuationMethod == ContinuationMethod::Audio && !midiActive();
    }
    // Without a score of our own there is no bar count to hold it to: yuey when
    // it plans, ACE Music also when it writes freely with no key.
    bool createLengthIsAChoice() const { return createLetYueyPlan || (isAceMusic() && isKeyNone()); }
    YueyMidiSlot& slotFor(MidiLane lane) { return lane == MidiLane::Melody ? melodySlot : chordsSlot; }
    void selectMidiSource(bool notify);
    void openPromptPopout(PromptTarget target);
    void openLyricsPopout();
    void updateLyricsButton();
    void closeAuxiliaryWindows();
    void drawPopoutIcon(juce::Graphics& g, juce::Rectangle<float> bounds,
                        bool isHovered, bool isPressed);
    void selectCreateLength(bool fixedBars, bool notify);
    void selectContinueLength(bool fixedBars, bool notify);
    static int selectedNumber(const CustomComboBox& combo, int fallback);

    std::unique_ptr<juce::Component> contentComponent;
    std::unique_ptr<juce::Viewport> contentViewport;
    CustomLookAndFeel customLookAndFeel;

    juce::Label titleLabel;
    juce::Rectangle<int> titleBounds;
    CustomButton createSubTabButton;
    CustomButton remixSubTabButton;
    CustomButton continueSubTabButton;
    SubTab currentSubTab = SubTab::Create;

    juce::Label promptLabel;
    CustomTextEditor createPromptEditor;
    CustomTextEditor remixPromptEditor;
    CustomTextEditor continuePromptEditor;
    CustomButton createPromptPopoutButton;
    CustomButton remixPromptPopoutButton;
    CustomButton continuePromptPopoutButton;
    CustomButton createDiceButton;
    CustomButton remixDiceButton;
    CustomButton continueDiceButton;

    CustomButton lyricsButton;
    juce::ToggleButton instrumentalToggle;
    juce::ToggleButton letYueyPlanToggle;
    juce::String lyricsText;
    juce::String lyricsLanguage = "en";
    bool createInstrumental = false;
    bool createLetYueyPlan = false;
    bool remixInstrumental = true;
    // Their transcription-mode pick, kept while the instrumental adapter
    // overrides the box so toggling instrumental does not lose it.
    int chosenTranscriptionModeId = 1;

    juce::Label planningLabel;
    CustomComboBox keyRootComboBox;
    CustomComboBox keyModeComboBox;
    CustomComboBox meterComboBox;
    BpmControl bpmControl;
    juce::Label hostBpmLabel;
    juce::Label tempoLabel;
    bool isStandalone = juce::JUCEApplicationBase::isStandaloneApp();
    double hostBpm = 120.0;

    juce::Label lengthLabel;
    CustomButton naturalLengthButton;
    CustomButton fixedLengthButton;
    CustomComboBox createBarsComboBox;
    bool createFixedBars = false;

    juce::Label sourceLabel;
    juce::ToggleButton recordingSourceButton;
    juce::ToggleButton outputSourceButton;
    juce::ToggleButton midiSourceButton;
    bool midiSourceSelected = false;
    YueyMidiSlot melodySlot { "melody" };
    YueyMidiSlot chordsSlot { "chords" };
    juce::Label midiNoteLabel;
    juce::String midiNote;
    bool audioSourceRecording = false;
    bool recordingSourceAvailable = false;
    bool outputSourceAvailable = false;

    juce::Label continuationMethodLabel;
    CustomButton scoreContinuationButton;
    CustomButton audioContinuationButton;
    ContinuationMethod continuationMethod = ContinuationMethod::Score;

    juce::Label transcriptionLabel;
    CustomComboBox transcriptionModeComboBox;

    juce::Label continueLengthLabel;
    CustomButton continueNaturalButton;
    CustomButton continueFixedButton;
    CustomComboBox continueBarsComboBox;
    bool continueFixedBars = false;
    double naturalLengthCeiling = -1.0;

    // As in carey, the toggle stands alone; ticking it reveals the choice and
    // its strength underneath.
    juce::ToggleButton useLoraToggle;
    juce::Label loraLabel;
    CustomComboBox loraComboBox;
    juce::Label loraStrengthLabel;
    CustomSlider loraStrengthSlider;
    juce::StringArray loraOptionValues;
    juce::Array<bool> loraOptionForcesInstrumental;

    // Advanced sampling, shared by every render, collapsed by default.
    CustomButton advancedToggle;
    bool advancedOpen = false;
    juce::Label samplingProfileLabel;
    CustomComboBox samplingProfileComboBox;
    struct SamplingRow
    {
        juce::Label label;
        CustomSlider slider;
    };
    SamplingRow temperatureRow, topPRow, topKRow, repetitionRow, odeStepsRow, guidanceRow;
    juce::Label scorePlanningLabel;
    SamplingRow scoreTemperatureRow, scoreTopPRow, scoreTopKRow;
    // While a profile is being applied, slider changes aren't the user's.
    bool applyingSampling = false;

    // Shared by all three sub-tabs: a seed means the same thing to each.
    juce::ToggleButton useSeedToggle;
    CustomTextEditor seedEditor;
    juce::Label lastSeedLabel;
    juce::String lastSeed;

    CustomButton actionButton;
    juce::Label infoLabel;
    bool canCreate = false;
    bool canRemix = false;
    bool canContinue = false;
    bool generating = false;

    std::vector<juce::Component::SafePointer<juce::DialogWindow>> auxiliaryWindows;

    JUCE_DECLARE_NON_COPYABLE_WITH_LEAK_DETECTOR(YueyUI)
};
