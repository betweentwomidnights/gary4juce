// SPDX-FileCopyrightText: 2025-2026 Kevin Griffing
// SPDX-License-Identifier: AGPL-3.0-only

/*
  ==============================================================================
    This file contains the basic framework code for a JUCE plugin editor.
  ==============================================================================
*/
#include "PluginProcessor.h"
#include "PluginEditor.h"
#include "Yuey/AceMusicPrompts.h"
#include "Utils/GenerationMetadata.h"
#include "PluginEditorJerryHelpers.h"
#include "PluginEditorTerryHelpers.h"
#include "PluginEditorTextHelpers.h"
#include "./Utils/BarTrim.h"
#if JUCE_MAC
#include "./Utils/MacDockIcon.h"
#endif
#include "./Components/Base/CustomComboBox.h"
#include "./Stems/StemsRuntime.h"
#include <limits>

using plugin_editor_detail::loopTypeIndexToString;
using plugin_editor_detail::loopTypeStringToIndex;
using plugin_editor_detail::getTerryVariationNames;
using plugin_editor_detail::stripAnsiAndControlChars;

namespace
{
    constexpr int kStartupNetworkGraceMs = 750;
    constexpr int kCompactEditorWidth = 400;
    constexpr int kCompactEditorHeight = 850;
    constexpr int kWideEditorWidth = 1040;
    constexpr int kWideEditorHeight = 720;
    constexpr int kWideInputSectionHeight = 440;
    constexpr int kWideLeftColumnWidth = 470;
    constexpr int kWideColumnGap = 10;
    constexpr int kLanePanelWidth = 480;
    constexpr int kStemsPanelWidth = 480;
   #if JUCE_LINUX
    constexpr bool kExternalAudioDragCanMove = false;
   #else
    constexpr bool kExternalAudioDragCanMove = true;
   #endif
    constexpr auto kRecordingBufferFileChooserDirectoryKey = "recordingBufferFileChooserDirectory";
}

juce::String Gary4juceAudioProcessorEditor::serializePersistentState() const
{
    auto state = std::make_unique<juce::DynamicObject>();
    state->setProperty("version", 4);
    state->setProperty("layoutMode", static_cast<int>(editorLayoutMode));
    state->setProperty("modelTab", static_cast<int>(currentTab));
    state->setProperty("jerrySubTab", static_cast<int>(jerrySubTab));
    state->setProperty("dariusSubTab", static_cast<int>(dariusSubTab));
    state->setProperty("careyShowsAceMusic", careyShowsAceMusic);
    state->setProperty("aceMusic", saveAceMusicState());
    state->setProperty("inputSourceFile", lastDraggedAudioFile.getFullPathName());
    state->setProperty("standaloneBpm", currentStandaloneBpm);

    state->setProperty("garyPromptDuration", currentPromptDuration);
    state->setProperty("garyModelPath",
        garyUI != nullptr && !garyModelList.empty() ? getSelectedGaryModelPath() : preferredGaryModelPath);
    state->setProperty("garyTopK", currentGaryTopK);
    state->setProperty("garyCfg", currentGaryCfg);
    state->setProperty("garyDescription", currentGaryDescription);
    state->setProperty("garyAdvancedOpen", currentGaryAdvancedOpen);
    state->setProperty("garyLastSeed",
        garyUI != nullptr ? garyUI->getLastSeed() : currentGaryLastSeed);
    state->setProperty("garyUseSeed",
        garyUI != nullptr ? garyUI->getUseSeedEnabled() : currentGaryUseSeed);
    state->setProperty("garySeedText",
        garyUI != nullptr ? garyUI->getSeedText() : currentGarySeedText);

    state->setProperty("jerryPrompt", currentJerryPrompt);
    state->setProperty("jerryCfg", currentJerryCfg);
    state->setProperty("jerrySteps", currentJerrySteps);
    state->setProperty("jerryManualBpm", currentStandaloneBpm);
    state->setProperty("jerrySmartLoop", generateAsLoop);
    state->setProperty("jerryLoopType", currentLoopType);
    state->setProperty("jerryModelKey", currentJerryModelKey);
    state->setProperty("jerryModelType", currentJerryModelType);
    state->setProperty("jerryFinetuneRepo", currentJerryFinetuneRepo);
    state->setProperty("jerryFinetuneCheckpoint", currentJerryFinetuneCheckpoint);
    state->setProperty("jerryIsFinetune", currentJerryIsFinetune);
    state->setProperty("jerrySampler", currentJerrySamplerType);

    state->setProperty("sa3Prompt", currentSA3Prompt);
    state->setProperty("sa3ManualBpm", currentStandaloneBpm);
    state->setProperty("sa3Duration", currentSA3DurationSeconds);
    state->setProperty("sa3Loop", currentSA3LoopEnabled);
    state->setProperty("sa3Bars", currentSA3Bars);
    state->setProperty("sa3Steps", currentSA3Steps);
    state->setProperty("sa3Cfg", currentSA3Cfg);
    state->setProperty("sa3Shift", currentSA3Shift);
    state->setProperty("sa3KeyScale", currentSA3KeyScale);
    state->setProperty("sa3NegativePrompt", currentSA3NegativePrompt);
    state->setProperty("sa3TransformPrompt", currentSA3TransformPrompt);
    state->setProperty("sa3TransformStrength", currentSA3TransformStrength);
    state->setProperty("sa3ContinuePrompt", currentSA3ContinuePrompt);
    state->setProperty("sa3ContinueAddSeconds", currentSA3ContinueAddSeconds);
    state->setProperty("sa3ContinueLatentPrefix", currentSA3ContinueLatentPrefix);
    state->setProperty("sa3GenerateKeepsGoing", currentSA3GenerateKeepsGoing);
    state->setProperty("sa3ContinueKeepsGoing", currentSA3ContinueKeepsGoing);
    state->setProperty("sa3SubTab", static_cast<int>(
        sa3UI != nullptr ? sa3UI->getCurrentSubTab() : currentSA3SubTab));
    state->setProperty("sa3AdvancedOpen",
        sa3UI != nullptr ? sa3UI->getAdvancedOpen() : currentSA3AdvancedOpen);
    state->setProperty("sa3LastSeed",
        sa3UI != nullptr ? sa3UI->getLastSeed() : currentSA3LastSeed);
    state->setProperty("sa3UseSeed",
        sa3UI != nullptr ? sa3UI->getUseSeedEnabled() : currentSA3UseSeed);
    state->setProperty("sa3SeedText",
        sa3UI != nullptr ? sa3UI->getSeedText() : currentSA3SeedText);
    state->setProperty("sa3UseLora",
        sa3UI != nullptr ? sa3UI->getUseLoraEnabled() : currentSA3UseLora);

    juce::Array<juce::var> sa3Loras;
    const auto loraSelections = sa3UI != nullptr
        ? sa3UI->getLoraSelections() : currentSA3LoraSelections;
    for (const auto& selection : loraSelections)
    {
        auto lora = std::make_unique<juce::DynamicObject>();
        lora->setProperty("name", selection.name);
        lora->setProperty("strength", selection.strength);
        sa3Loras.add(juce::var(lora.release()));
    }
    state->setProperty("sa3Loras", sa3Loras);
    state->setProperty("sa3Lanes", sa3lanes::toVar(sa3Lanes));

    state->setProperty("terryVariation", currentTerryVariation);
    state->setProperty("terryCustomPrompt", currentTerryCustomPrompt);
    state->setProperty("terryFlowstep", currentTerryFlowstep);
    state->setProperty("terryMidpoint", useMidpointSolver);
    state->setProperty("transformRecording", transformRecording);
    state->setProperty("terryLastSeed",
        terryUI != nullptr ? terryUI->getLastSeed() : currentTerryLastSeed);
    state->setProperty("terryUseSeed",
        terryUI != nullptr ? terryUI->getUseSeedEnabled() : currentTerryUseSeed);
    state->setProperty("terrySeedText",
        terryUI != nullptr ? terryUI->getSeedText() : currentTerrySeedText);

    state->setProperty("careySubTab", static_cast<int>(
        careyUI != nullptr ? careyUI->getCurrentSubTab() : currentCareySubTab));
    state->setProperty("careyLegoAdvanced", careyUI != nullptr
        ? careyUI->getLegoAdvancedOpen() : currentCareyLegoAdvancedOpen);
    state->setProperty("careyCompleteAdvanced", careyUI != nullptr
        ? careyUI->getCompleteAdvancedOpen() : currentCareyCompleteAdvancedOpen);
    state->setProperty("careyCoverAdvanced", careyUI != nullptr
        ? careyUI->getCoverAdvancedOpen() : currentCareyCoverAdvancedOpen);
    state->setProperty("careyExtractAdvanced", careyUI != nullptr
        ? careyUI->getExtractAdvancedOpen() : currentCareyExtractAdvancedOpen);
    state->setProperty("careyArrangeAdvanced", careyUI != nullptr
        ? careyUI->getArrangeAdvancedOpen() : currentCareyArrangeAdvancedOpen);
    state->setProperty("careyArrangeTracks", currentCareyArrangeTracks.joinIntoString(","));
    state->setProperty("careyArrangeCaption", currentCareyArrangeCaption);
    state->setProperty("careyArrangeLora", currentCareyArrangeLora);
    state->setProperty("careyArrangeUseLora", currentCareyArrangeUseLora);
    state->setProperty("careyArrangeLoraScale", currentCareyArrangeLoraScale);
    state->setProperty("careyArrangeSteps", currentCareyArrangeSteps);
    state->setProperty("careyArrangeCfg", currentCareyArrangeCfg);
    state->setProperty("careyArrangeStrength", currentCareyArrangeStrength);
    state->setProperty("careyArrangeLoopAssist", currentCareyArrangeLoopAssistEnabled);
    state->setProperty("careyArrangeTrimToInput", currentCareyArrangeTrimToInputEnabled);
    state->setProperty("careyLastSeed",
        careyUI != nullptr ? careyUI->getLastSeed() : currentCareyLastSeed);
    state->setProperty("careyUseSeed",
        careyUI != nullptr ? careyUI->getUseSeedEnabled() : currentCareyUseSeed);
    state->setProperty("careySeedText",
        careyUI != nullptr ? careyUI->getSeedText() : currentCareySeedText);
    state->setProperty("careyCaption", currentCareyCaption);
    state->setProperty("careyTrack", currentCareyTrackName);
    state->setProperty("careySteps", currentCareySteps);
    state->setProperty("careyLegoCfg", currentLegoCfg);
    state->setProperty("careyLegoLora", currentCareyLegoLora);
    state->setProperty("careyLegoUseLora", currentCareyLegoUseLora);
    state->setProperty("careyLegoLoraScale", currentCareyLegoLoraScale);
    state->setProperty("careyLoopAssist", currentCareyLoopAssistEnabled);
    state->setProperty("careyTrimToInput", currentCareyTrimToInputEnabled);
    state->setProperty("careyExtractTrack", currentCareyExtractTrackName);
    state->setProperty("careyExtractBpm", currentCareyExtractBpm);
    state->setProperty("careyExtractSteps", currentCareyExtractSteps);
    state->setProperty("careyExtractCfg", currentCareyExtractCfg);
    state->setProperty("careyCompleteCaption", currentCareyCompleteCaption);
    state->setProperty("careyCompleteLora", currentCareyCompleteLora);
    state->setProperty("careyCompleteModel", currentCareyCompleteModel);
    state->setProperty("careyXl", currentCareyXl);
    state->setProperty("careyCompleteBpm", currentStandaloneBpm);
    state->setProperty("careyCompleteSteps", currentCareyCompleteSteps);
    state->setProperty("careyCompleteCfg", currentCompleteCfg);
    state->setProperty("careyCompleteDuration", currentCareyCompleteDurationSeconds);
    state->setProperty("careyCompleteUseLora", currentCareyCompleteUseLora);
    state->setProperty("careyCompleteLoraScale", currentCareyCompleteLoraScale);
    state->setProperty("careyCompleteUseSrcRef", currentCompleteUseSrcAsRef);
    state->setProperty("careyCoverCaption", currentCoverCaption);
    state->setProperty("careyCoverModel", currentCoverModel);
    state->setProperty("careyCoverLora", currentCoverLora);
    state->setProperty("careyCoverNoise", currentCoverNoiseStrength);
    state->setProperty("careyCoverAudio", currentCoverAudioStrength);
    state->setProperty("careyCoverSteps", currentCoverSteps);
    state->setProperty("careyCoverCfg", currentCoverCfg);
    state->setProperty("careyCoverUseLora", currentCoverUseLora);
    state->setProperty("careyCoverLoraScale", currentCoverLoraScale);
    state->setProperty("careyCoverUseSrcRef", currentCoverUseSrcAsRef);
    state->setProperty("careyCoverLoopAssist", currentCoverLoopAssistEnabled);
    state->setProperty("careyCoverTrimToInput", currentCoverTrimToInputEnabled);
    state->setProperty("careyKeyScale", currentCareyKeyScale);
    state->setProperty("careyTimeSig", currentCareyTimeSig);

    state->setProperty("yueySubTab", static_cast<int>(
        yueyUI != nullptr ? yueyUI->getCurrentSubTab() : currentYueySubTab));
    // Retain the legacy nested task field so older builds reopen Continue
    // sessions sensibly if this state is moved backwards.
    state->setProperty("yueyRemixMode", currentYueySubTab == YueyUI::SubTab::Continue ? 1 : 0);
    state->setProperty("yueyContinuationMethod", static_cast<int>(
        yueyUI != nullptr ? yueyUI->getContinuationMethod() : currentYueyContinuationMethod));
    state->setProperty("yueyCreatePrompt", currentYueyCreatePrompt);
    state->setProperty("yueyRemixPrompt", currentYueyRemixPrompt);
    state->setProperty("yueyContinuePrompt", currentYueyContinuePrompt);
    // The two MIDI files are remembered by path and read again on restore.
    state->setProperty("yueyMidiSelected", currentYueyMidiSelected);
    state->setProperty("yueyMidiMelody", yueyMidiMelody.file.getFullPathName());
    state->setProperty("yueyMidiChords", yueyMidiChords.file.getFullPathName());
    state->setProperty("yueyCreateInstrumental", currentYueyCreateInstrumental);
    state->setProperty("yueyRemixInstrumental", currentYueyRemixInstrumental);
    state->setProperty("yueyBpm", currentYueyBpm);
    state->setProperty("yueyKey", currentYueyKey);
    state->setProperty("yueyLastSeed",
        yueyUI != nullptr ? yueyUI->getLastSeed() : currentYueyLastSeed);
    state->setProperty("yueyUseSeed",
        yueyUI != nullptr ? yueyUI->getUseSeedEnabled() : currentYueyUseSeed);
    state->setProperty("yueySeedText",
        yueyUI != nullptr ? yueyUI->getSeedText() : currentYueySeedText);
    state->setProperty("yueyMeter", currentYueyMeter);
    state->setProperty("yueyFixedBars", currentYueyFixedBars);
    state->setProperty("yueyBars", currentYueyBars);
    state->setProperty("yueyContinueFixedBars", currentYueyContinueFixedBars);
    state->setProperty("yueyContinueBars", currentYueyContinueBars);
    state->setProperty("yueyTranscriptionMode", currentYueyTranscriptionMode);
    state->setProperty("yueyUseLora", currentYueyUseLora);
    state->setProperty("yueyLora", currentYueyLora);
    state->setProperty("yueyLoraStrength", currentYueyLoraStrength);
    state->setProperty("yueySamplingProfile", currentYueySamplingProfile);
    state->setProperty("yueyAdvancedOpen", currentYueyAdvancedOpen);
    state->setProperty("yueyTemperature", currentYueySampling.temperature);
    state->setProperty("yueyTopP", currentYueySampling.topP);
    state->setProperty("yueyTopK", currentYueySampling.topK);
    state->setProperty("yueyRepetitionPenalty", currentYueySampling.repetitionPenalty);
    state->setProperty("yueyOdeSteps", currentYueySampling.odeSteps);
    state->setProperty("yueyGuidance", currentYueySampling.guidance);
    state->setProperty("yueyScoreTemperature", currentYueySampling.scoreTemperature);
    state->setProperty("yueyScoreTopP", currentYueySampling.scoreTopP);
    state->setProperty("yueyScoreTopK", currentYueySampling.scoreTopK);

    state->setProperty("dariusState",
        dariusUI != nullptr ? dariusUI->serializeState() : pendingDariusState);
    state->setProperty("dariusMrt3State",
        dariusMrt3UI != nullptr ? dariusMrt3UI->serializeState() : pendingDariusMrt3State);
    state->setProperty("dariusMrt2State",
        dariusMrt2UI != nullptr ? dariusMrt2UI->serializeState() : pendingDariusMrt2State);

    return juce::JSON::toString(juce::var(state.release()), false);
}

void Gary4juceAudioProcessorEditor::restorePersistentState(const juce::String& json)
{
    if (json.trim().isEmpty())
        return;

    auto parsed = juce::JSON::parse(json);
    auto* state = parsed.getDynamicObject();
    if (state == nullptr)
    {
        DBG("Ignoring invalid editor state JSON");
        return;
    }

    const auto has = [state](const char* name) { return state->hasProperty(name); };
    const auto get = [state](const char* name) { return state->getProperty(name); };
    const auto readString = [&has, &get](const char* name, const juce::String& fallback)
    {
        return has(name) ? get(name).toString() : fallback;
    };
    const auto readInt = [&has, &get](const char* name, int fallback)
    {
        return has(name) ? static_cast<int>(get(name)) : fallback;
    };
    const auto readDouble = [&has, &get](const char* name, double fallback)
    {
        return has(name) ? static_cast<double>(get(name)) : fallback;
    };
    const auto readBool = [&has, &get](const char* name, bool fallback)
    {
        return has(name) ? static_cast<bool>(get(name)) : fallback;
    };

    editorLayoutMode = static_cast<EditorLayoutMode>(
        juce::jlimit(0, 1, readInt("layoutMode", 0)));
    initialTab = static_cast<ModelTab>(juce::jlimit(0, 5,
        readInt("modelTab", static_cast<int>(ModelTab::Jerry))));
    jerrySubTab = static_cast<JerrySubTab>(juce::jlimit(0, 2,
        readInt("jerrySubTab", static_cast<int>(JerrySubTab::SA3))));
    dariusSubTab = static_cast<DariusSubTab>(juce::jlimit(0, 2,
        readInt("dariusSubTab", static_cast<int>(DariusSubTab::MRT3))));
    careyShowsAceMusic = readBool("careyShowsAceMusic", false);
    if (has("aceMusic"))
        restoreAceMusicState(get("aceMusic"));
    const auto inputSourcePath = readString("inputSourceFile", {});
    if (inputSourcePath.isNotEmpty())
        lastDraggedAudioFile = juce::File(inputSourcePath);

    currentPromptDuration = static_cast<float>(
        juce::jlimit(1.0, 30.0, readDouble("garyPromptDuration", currentPromptDuration)));
    preferredGaryModelPath = readString("garyModelPath", preferredGaryModelPath);
    currentGaryTopK = juce::jlimit(50, 300, readInt("garyTopK", currentGaryTopK));
    currentGaryCfg = static_cast<float>(
        juce::jlimit(1.0, 5.0, readDouble("garyCfg", currentGaryCfg)));
    currentGaryDescription = readString("garyDescription", currentGaryDescription);
    currentGaryAdvancedOpen = readBool("garyAdvancedOpen", currentGaryAdvancedOpen);
    currentGaryLastSeed = readString("garyLastSeed", currentGaryLastSeed);
    currentGaryUseSeed = readBool("garyUseSeed", currentGaryUseSeed);
    currentGarySeedText = readString("garySeedText", currentGarySeedText);

    currentJerryPrompt = readString("jerryPrompt", currentJerryPrompt);
    currentJerryCfg = static_cast<float>(readDouble("jerryCfg", currentJerryCfg));
    currentJerrySteps = readInt("jerrySteps", currentJerrySteps);
    currentJerryManualBpm = juce::jlimit(20, 300, readInt("jerryManualBpm", currentJerryManualBpm));
    generateAsLoop = readBool("jerrySmartLoop", generateAsLoop);
    currentLoopType = readString("jerryLoopType", currentLoopType);
    currentJerryModelKey = readString("jerryModelKey", currentJerryModelKey);
    currentJerryModelType = readString("jerryModelType", currentJerryModelType);
    currentJerryFinetuneRepo = readString("jerryFinetuneRepo", currentJerryFinetuneRepo);
    currentJerryFinetuneCheckpoint = readString("jerryFinetuneCheckpoint", currentJerryFinetuneCheckpoint);
    currentJerryIsFinetune = readBool("jerryIsFinetune", currentJerryIsFinetune);
    // Older projects can hold a finetune saved with the standard model's pingpong.
    currentJerrySamplerType = JerryUI::samplerForModel(
        readString("jerrySampler", currentJerrySamplerType), currentJerryIsFinetune);
    preferredJerryModelKey = currentJerryModelKey;
    preferredJerryFinetuneRepo = currentJerryFinetuneRepo;
    preferredJerryFinetuneCheckpoint = currentJerryFinetuneCheckpoint;

    currentSA3Prompt = readString("sa3Prompt", currentSA3Prompt);
    currentSA3Bpm = juce::jlimit(40.0, 300.0,
        readDouble("sa3ManualBpm", currentSA3Bpm));
    currentSA3DurationSeconds = juce::jlimit(1, SA3UI::kLocalMaximumDurationSeconds,
        readInt("sa3Duration", currentSA3DurationSeconds));
    currentSA3LoopEnabled = readBool("sa3Loop", currentSA3LoopEnabled);
    currentSA3Bars = readInt("sa3Bars", currentSA3Bars);
    currentSA3Steps = juce::jlimit(1, 50, readInt("sa3Steps", currentSA3Steps));
    currentSA3Cfg = juce::jlimit(0.5, 2.0, readDouble("sa3Cfg", currentSA3Cfg));
    currentSA3Shift = readString("sa3Shift", currentSA3Shift);
    currentSA3KeyScale = readString("sa3KeyScale", currentSA3KeyScale);
    currentSA3NegativePrompt = readString("sa3NegativePrompt", currentSA3NegativePrompt);
    currentSA3TransformPrompt = readString("sa3TransformPrompt", currentSA3TransformPrompt);
    currentSA3TransformStrength = juce::jlimit(
        0.01, 1.0, readDouble("sa3TransformStrength", currentSA3TransformStrength));
    currentSA3ContinuePrompt = readString("sa3ContinuePrompt", currentSA3ContinuePrompt);
    currentSA3ContinueAddSeconds = juce::jlimit(
        1, SA3UI::kLocalMaximumDurationSeconds, readInt("sa3ContinueAddSeconds",
            readInt("sa3ContinueSeconds", currentSA3ContinueAddSeconds)));
    currentSA3ContinueLatentPrefix = readBool(
        "sa3ContinueLatentPrefix", currentSA3ContinueLatentPrefix);
    currentSA3GenerateKeepsGoing = readBool(
        "sa3GenerateKeepsGoing", currentSA3GenerateKeepsGoing);
    currentSA3ContinueKeepsGoing = readBool(
        "sa3ContinueKeepsGoing", currentSA3ContinueKeepsGoing);
    currentSA3SubTab = static_cast<SA3UI::SubTab>(
        juce::jlimit(0, 2, readInt("sa3SubTab", 0)));
    currentSA3AdvancedOpen = readBool("sa3AdvancedOpen", currentSA3AdvancedOpen);
    currentSA3LastSeed = readString("sa3LastSeed", currentSA3LastSeed);
    currentSA3UseSeed = readBool("sa3UseSeed", currentSA3UseSeed);
    currentSA3SeedText = readString("sa3SeedText", currentSA3SeedText);
    currentSA3UseLora = readBool("sa3UseLora", currentSA3UseLora);
    currentSA3LoraSelections.clear();
    if (auto* loras = get("sa3Loras").getArray())
    {
        for (const auto& item : *loras)
        {
            if (auto* lora = item.getDynamicObject())
            {
                const auto name = lora->getProperty("name").toString().trim();
                if (name.isNotEmpty())
                {
                    currentSA3LoraSelections.push_back({
                        name,
                        juce::jlimit(0.0, 2.0, static_cast<double>(lora->getProperty("strength")))
                    });
                }
            }
        }
    }
    if (has("sa3Lanes"))
        sa3Lanes = sa3lanes::fromVar(get("sa3Lanes"));

    currentTerryVariation = readInt("terryVariation", currentTerryVariation);
    currentTerryCustomPrompt = readString("terryCustomPrompt", currentTerryCustomPrompt);
    currentTerryFlowstep = static_cast<float>(readDouble("terryFlowstep", currentTerryFlowstep));
    useMidpointSolver = readBool("terryMidpoint", useMidpointSolver);
    transformRecording = readBool("transformRecording", transformRecording);
    currentTerryLastSeed = readString("terryLastSeed", currentTerryLastSeed);
    currentTerryUseSeed = readBool("terryUseSeed", currentTerryUseSeed);
    currentTerrySeedText = readString("terrySeedText", currentTerrySeedText);

    currentCareySubTab = static_cast<CareyUI::SubTab>(
        juce::jlimit(0, 5, readInt("careySubTab", 0)));
    if (currentCareySubTab == CareyUI::SubTab::Extract && ! CareyUI::kExtractTabVisible)
        currentCareySubTab = CareyUI::SubTab::Lego;
    currentCareyLegoAdvancedOpen = readBool("careyLegoAdvanced", currentCareyLegoAdvancedOpen);
    currentCareyCompleteAdvancedOpen = readBool(
        "careyCompleteAdvanced", currentCareyCompleteAdvancedOpen);
    currentCareyCoverAdvancedOpen = readBool("careyCoverAdvanced", currentCareyCoverAdvancedOpen);
    currentCareyArrangeAdvancedOpen = readBool("careyArrangeAdvanced", currentCareyArrangeAdvancedOpen);
    if (has("careyArrangeTracks"))
        currentCareyArrangeTracks = juce::StringArray::fromTokens(readString("careyArrangeTracks", {}), ",", {});
    currentCareyArrangeCaption = readString("careyArrangeCaption", currentCareyArrangeCaption);
    currentCareyArrangeLora = readString("careyArrangeLora", currentCareyArrangeLora);
    currentCareyArrangeUseLora = readBool("careyArrangeUseLora", currentCareyArrangeUseLora);
    currentCareyArrangeLoraScale = readDouble("careyArrangeLoraScale", currentCareyArrangeLoraScale);
    currentCareyArrangeSteps = readInt("careyArrangeSteps", currentCareyArrangeSteps);
    currentCareyArrangeCfg = readDouble("careyArrangeCfg", currentCareyArrangeCfg);
    currentCareyArrangeStrength = readDouble("careyArrangeStrength", currentCareyArrangeStrength);
    currentCareyArrangeLoopAssistEnabled = readBool("careyArrangeLoopAssist", currentCareyArrangeLoopAssistEnabled);
    currentCareyArrangeTrimToInputEnabled = readBool("careyArrangeTrimToInput", currentCareyArrangeTrimToInputEnabled);
    currentCareyExtractAdvancedOpen = readBool(
        "careyExtractAdvanced", currentCareyExtractAdvancedOpen);
    currentCareyLastSeed = readString("careyLastSeed", currentCareyLastSeed);
    currentCareyUseSeed = readBool("careyUseSeed", currentCareyUseSeed);
    currentCareySeedText = readString("careySeedText", currentCareySeedText);
    currentCareyCaption = readString("careyCaption", currentCareyCaption);
    currentCareyTrackName = readString("careyTrack", currentCareyTrackName);
    currentCareySteps = readInt("careySteps", currentCareySteps);
    currentLegoCfg = readDouble("careyLegoCfg", currentLegoCfg);
    currentCareyLegoLora = readString("careyLegoLora", currentCareyLegoLora);
    currentCareyLegoUseLora = readBool("careyLegoUseLora", currentCareyLegoUseLora);
    currentCareyLegoLoraScale = readDouble("careyLegoLoraScale", currentCareyLegoLoraScale);
    currentCareyLoopAssistEnabled = readBool("careyLoopAssist", currentCareyLoopAssistEnabled);
    currentCareyTrimToInputEnabled = readBool("careyTrimToInput", currentCareyTrimToInputEnabled);
    currentCareyExtractTrackName = readString("careyExtractTrack", currentCareyExtractTrackName);
    currentCareyExtractBpm = readInt("careyExtractBpm", currentCareyExtractBpm);
    currentCareyExtractSteps = readInt("careyExtractSteps", currentCareyExtractSteps);
    currentCareyExtractCfg = readDouble("careyExtractCfg", currentCareyExtractCfg);
    currentCareyCompleteCaption = readString("careyCompleteCaption", currentCareyCompleteCaption);
    currentCareyCompleteLora = readString("careyCompleteLora", currentCareyCompleteLora);
    currentCareyCompleteModel = readString("careyCompleteModel", currentCareyCompleteModel);
    // Before v5.1 the size followed the backend: XL on the remote one, 2B locally.
    currentCareyXl = readBool("careyXl", false);
    currentCareyCompleteBpm = readInt("careyCompleteBpm", currentCareyCompleteBpm);
    double legacyStandaloneBpm = currentJerryManualBpm;
    if (initialTab == ModelTab::Jerry && jerrySubTab == JerrySubTab::SA3)
        legacyStandaloneBpm = currentSA3Bpm;
    else if (!has("standaloneBpm")
             && initialTab == ModelTab::Jerry
             && jerrySubTab == JerrySubTab::Foundation)
    {
        auto legacyFoundationState = juce::JSON::parse(audioProcessor.getFoundationState());
        if (auto* foundationState = legacyFoundationState.getDynamicObject())
            if (foundationState->hasProperty("standaloneBpm"))
                legacyStandaloneBpm = static_cast<double>(foundationState->getProperty("standaloneBpm"));
    }
    else if (initialTab == ModelTab::Carey && currentCareySubTab == CareyUI::SubTab::Continue)
        legacyStandaloneBpm = currentCareyCompleteBpm;

    currentStandaloneBpm = juce::jlimit(40.0, 240.0,
        readDouble("standaloneBpm", legacyStandaloneBpm));
    currentJerryManualBpm = juce::roundToInt(currentStandaloneBpm);
    currentSA3Bpm = currentStandaloneBpm;
    currentCareyCompleteBpm = juce::roundToInt(currentStandaloneBpm);
    currentCareyCompleteSteps = readInt("careyCompleteSteps", currentCareyCompleteSteps);
    currentCompleteCfg = readDouble("careyCompleteCfg", currentCompleteCfg);
    currentCareyCompleteDurationSeconds = readInt(
        "careyCompleteDuration", currentCareyCompleteDurationSeconds);
    currentCareyCompleteUseLora = readBool("careyCompleteUseLora", currentCareyCompleteUseLora);
    currentCareyCompleteLoraScale = readDouble(
        "careyCompleteLoraScale", currentCareyCompleteLoraScale);
    currentCompleteUseSrcAsRef = readBool(
        "careyCompleteUseSrcRef", currentCompleteUseSrcAsRef);
    currentCoverCaption = readString("careyCoverCaption", currentCoverCaption);
    currentCoverModel = readString("careyCoverModel", currentCoverModel);
    currentCoverLora = readString("careyCoverLora", currentCoverLora);
    currentCoverNoiseStrength = readDouble("careyCoverNoise", currentCoverNoiseStrength);
    currentCoverAudioStrength = readDouble("careyCoverAudio", currentCoverAudioStrength);
    currentCoverSteps = readInt("careyCoverSteps", currentCoverSteps);
    currentCoverCfg = readDouble("careyCoverCfg", currentCoverCfg);
    currentCoverUseLora = readBool("careyCoverUseLora", currentCoverUseLora);
    currentCoverLoraScale = readDouble("careyCoverLoraScale", currentCoverLoraScale);
    currentCoverUseSrcAsRef = readBool("careyCoverUseSrcRef", currentCoverUseSrcAsRef);
    currentCoverLoopAssistEnabled = readBool(
        "careyCoverLoopAssist", currentCoverLoopAssistEnabled);
    currentCoverTrimToInputEnabled = readBool(
        "careyCoverTrimToInput", currentCoverTrimToInputEnabled);
    currentCareyKeyScale = readString("careyKeyScale", currentCareyKeyScale);
    currentCareyTimeSig = readString("careyTimeSig", currentCareyTimeSig);

    const int storedYueySubTab = juce::jlimit(0, 2, readInt("yueySubTab", 0));
    const int legacyYueyRemixMode = juce::jlimit(0, 1, readInt("yueyRemixMode", 0));
    currentYueySubTab = static_cast<YueyUI::SubTab>(
        storedYueySubTab == 1 && legacyYueyRemixMode == 1 ? 2 : storedYueySubTab);
    currentYueyContinuationMethod = static_cast<YueyUI::ContinuationMethod>(
        juce::jlimit(0, 1, readInt("yueyContinuationMethod", 0)));
    // Create, remix and continue share one prompt now. A session saved before that can hold
    // three; the one on the tab they were last looking at is the one they'd call current.
    const juce::String storedYueyPrompts[] = {
        readString("yueyCreatePrompt", currentYueyCreatePrompt),
        readString("yueyRemixPrompt", currentYueyRemixPrompt),
        readString("yueyContinuePrompt", currentYueyContinuePrompt)
    };
    juce::String sharedYueyPrompt = storedYueyPrompts[static_cast<int>(currentYueySubTab)];
    if (sharedYueyPrompt.trim().isEmpty())
        for (const auto& stored : storedYueyPrompts)
            if (stored.trim().isNotEmpty())
            {
                sharedYueyPrompt = stored;
                break;
            }
    currentYueyCreatePrompt = currentYueyRemixPrompt = currentYueyContinuePrompt = sharedYueyPrompt;
    currentYueyMidiSelected = readBool("yueyMidiSelected", false);
    yueyMidiMelody.file = juce::File(readString("yueyMidiMelody", juce::String()));
    yueyMidiChords.file = juce::File(readString("yueyMidiChords", juce::String()));
    currentYueyCreateInstrumental = readBool(
        "yueyCreateInstrumental", currentYueyCreateInstrumental);
    currentYueyRemixInstrumental = readBool(
        "yueyRemixInstrumental", currentYueyRemixInstrumental);
    currentYueyBpm = juce::jlimit(40.0, 300.0,
        readDouble("yueyBpm", currentYueyBpm));
    currentYueyKey = readString("yueyKey", currentYueyKey);
    currentYueyLastSeed = readString("yueyLastSeed", currentYueyLastSeed);
    currentYueyUseSeed = readBool("yueyUseSeed", currentYueyUseSeed);
    currentYueySeedText = readString("yueySeedText", currentYueySeedText);
    currentYueyMeter = readString("yueyMeter", currentYueyMeter);
    currentYueyFixedBars = readBool("yueyFixedBars", currentYueyFixedBars);
    currentYueyBars = readInt("yueyBars", currentYueyBars);
    currentYueyContinueFixedBars = readBool(
        "yueyContinueFixedBars", currentYueyContinueFixedBars);
    currentYueyContinueBars = readInt("yueyContinueBars", currentYueyContinueBars);
    currentYueyTranscriptionMode = readString(
        "yueyTranscriptionMode", currentYueyTranscriptionMode);
    currentYueyUseLora = readBool("yueyUseLora", currentYueyUseLora);
    currentYueyLora = readString("yueyLora", currentYueyLora);
    currentYueyLoraStrength = juce::jlimit(0.0, 1.0,
        readDouble("yueyLoraStrength", currentYueyLoraStrength));
    // Kept to the sliders' ranges, so a saved value always shows as itself.
    currentYueySamplingProfile = readString("yueySamplingProfile", currentYueySamplingProfile);
    currentYueyAdvancedOpen = readBool("yueyAdvancedOpen", currentYueyAdvancedOpen);
    auto& sampling = currentYueySampling;
    sampling.temperature = juce::jlimit(0.5, 1.3, readDouble("yueyTemperature", sampling.temperature));
    sampling.topP = juce::jlimit(0.8, 1.0, readDouble("yueyTopP", sampling.topP));
    sampling.topK = juce::jlimit(20, 250, readInt("yueyTopK", sampling.topK));
    sampling.repetitionPenalty = juce::jlimit(1.0, 1.4, readDouble("yueyRepetitionPenalty", sampling.repetitionPenalty));
    sampling.odeSteps = juce::jlimit(16, 128, readInt("yueyOdeSteps", sampling.odeSteps));
    sampling.guidance = juce::jlimit(1.0, 2.5, readDouble("yueyGuidance", sampling.guidance));
    sampling.scoreTemperature = juce::jlimit(0.5, 1.1, readDouble("yueyScoreTemperature", sampling.scoreTemperature));
    sampling.scoreTopP = juce::jlimit(0.8, 1.0, readDouble("yueyScoreTopP", sampling.scoreTopP));
    sampling.scoreTopK = juce::jlimit(10, 80, readInt("yueyScoreTopK", sampling.scoreTopK));
    pendingDariusState = readString("dariusState", pendingDariusState);
    pendingDariusMrt3State = readString("dariusMrt3State", pendingDariusMrt3State);
    pendingDariusMrt2State = readString("dariusMrt2State", pendingDariusMrt2State);

    DBG("Restored versioned editor state");
}

void Gary4juceAudioProcessorEditor::applyProcessorStateToEditor()
{
    if (applyingProcessorState)
        return;

    const juce::ScopedValueSetter<bool> applyingState(applyingProcessorState, true);
    restoreStemsCoveredControls();

    restorePersistentState(audioProcessor.getEditorState());
    savedSamples = audioProcessor.getSavedSamples();
    transformRecording = audioProcessor.getTransformRecording();
    currentCareyLyrics = audioProcessor.getCareyLyrics();
    currentCareyLanguage = audioProcessor.getCareyLanguage();
    isUsingLocalhost = audioProcessor.getIsUsingLocalhost();

    applyEditorSize();

    if (garyUI != nullptr)
    {
        garyUI->setPromptDuration(currentPromptDuration);
        garyUI->setTopK(currentGaryTopK);
        garyUI->setCfgCoef(currentGaryCfg);
        garyUI->setDescription(currentGaryDescription);
        garyUI->setAdvancedOpen(currentGaryAdvancedOpen);
        garyUI->setLastSeed(currentGaryLastSeed);
        garyUI->setSeedState(currentGaryUseSeed, currentGarySeedText);

        if (auto* modelComboBox = dynamic_cast<CustomComboBox*>(&garyUI->getModelComboBox()))
        {
            for (size_t i = 0; i < garyModelList.size(); ++i)
            {
                if (garyModelList[i].fullPath == preferredGaryModelPath)
                {
                    modelComboBox->setSelectedId(
                        garyModelList[i].dropdownId, juce::dontSendNotification);
                    currentModelIndex = static_cast<int>(i);
                    break;
                }
            }
        }
    }

    if (jerryUI != nullptr)
    {
        jerryUI->selectModelByIdentity(currentJerryModelKey,
                                       currentJerryFinetuneRepo,
                                       currentJerryFinetuneCheckpoint);
        jerryUI->setSelectedSamplerType(currentJerrySamplerType);
        jerryUI->setPromptText(currentJerryPrompt);
        jerryUI->setCfg(currentJerryCfg);
        jerryUI->setSteps(currentJerrySteps);
        jerryUI->setSmartLoop(generateAsLoop);
        jerryUI->setLoopType(loopTypeStringToIndex(currentLoopType));
        jerryUI->setManualBpm(juce::roundToInt(currentStandaloneBpm));
    }

    if (sa3UI != nullptr)
    {
        sa3UI->setMaximumDurationSeconds(getSA3MaximumDurationSeconds());
        sa3UI->setBpm(juce::JUCEApplicationBase::isStandaloneApp()
            ? currentStandaloneBpm : audioProcessor.getCurrentBPM());
        sa3UI->setPromptText(currentSA3Prompt);
        sa3UI->setTransformPromptText(currentSA3TransformPrompt);
        sa3UI->setTransformStrength(currentSA3TransformStrength);
        sa3UI->setContinuePromptText(currentSA3ContinuePrompt);
        sa3UI->setContinueAddSeconds(currentSA3ContinueAddSeconds);
        sa3UI->setContinueLatentPrefixEnabled(currentSA3ContinueLatentPrefix);
        sa3UI->setGenerateKeepsGoing(currentSA3GenerateKeepsGoing);
        sa3UI->setContinueKeepsGoing(currentSA3ContinueKeepsGoing);
        sa3UI->setDurationSeconds(currentSA3DurationSeconds);
        sa3UI->setLoopEnabled(currentSA3LoopEnabled);
        sa3UI->setBars(currentSA3Bars);
        sa3UI->setSteps(currentSA3Steps);
        sa3UI->setCfgScale(currentSA3Cfg);
        sa3UI->setShift(currentSA3Shift);
        sa3UI->setKeyScale(currentSA3KeyScale);
        sa3UI->setNegativePromptText(currentSA3NegativePrompt);
        sa3UI->setCurrentSubTab(currentSA3SubTab);
        sa3UI->setAdvancedOpen(currentSA3AdvancedOpen);
        sa3UI->setLastSeed(currentSA3LastSeed);
        sa3UI->setSeedState(currentSA3UseSeed, currentSA3SeedText);
        sa3UI->setLoraState(currentSA3UseLora, currentSA3LoraSelections);
        sa3UI->setAutomationOpen(sa3Lanes.open);
        sa3UI->setRemoteAvailable(isServiceReachable(ServiceType::SA3));
        if (sa3LaneEditor != nullptr)
            sa3LaneEditor->lanesReplaced();
        updateLanePanel();
    }

    if (terryUI != nullptr)
    {
        terryUI->setVariations(terryVariationNames, currentTerryVariation);
        terryUI->setCustomPrompt(currentTerryCustomPrompt);
        terryUI->setFlowstep(currentTerryFlowstep);
        terryUI->setUseMidpointSolver(useMidpointSolver);
        terryUI->setLastSeed(currentTerryLastSeed);
        terryUI->setSeedState(currentTerryUseSeed, currentTerrySeedText);
    }

    if (dariusMrt3UI != nullptr)
        dariusMrt3UI->restoreState(pendingDariusMrt3State);
    if (dariusMrt2UI != nullptr)
    {
        dariusMrt2UI->setStandaloneBpm(currentStandaloneBpm);
        dariusMrt2UI->restoreState(pendingDariusMrt2State);
    }

    if (dariusUI != nullptr)
    {
        dariusUI->restoreState(pendingDariusState);
        dariusBackendUrl = dariusUI->getBackendUrl();
        dariusUseBaseModel = dariusUI->getUsingBaseModel();
        dariusFinetuneRepo = dariusUI->getFinetuneRepo();
        dariusSelectedStepStr = dariusUI->getSelectedCheckpointStep();
        dariusCentroidWeights = dariusUI->getCentroidWeights();
    }

    if (careyUI != nullptr)
    {
        careyUI->setCaptionText(currentCareyCaption);
        careyUI->setTrackName(currentCareyTrackName);
        careyUI->setSteps(currentCareySteps);
        careyUI->setLegoCfg(currentLegoCfg);
        careyUI->setLoopAssistEnabled(currentCareyLoopAssistEnabled);
        careyUI->setTrimToInputEnabled(currentCareyTrimToInputEnabled);
        careyUI->setExtractTrackName(currentCareyExtractTrackName);
        careyUI->setExtractBpm(currentCareyExtractBpm);
        careyUI->setExtractSteps(currentCareyExtractSteps);
        careyUI->setExtractCfg(currentCareyExtractCfg);
        careyUI->setCompleteCaptionText(currentCareyCompleteCaption);
        careyUI->setCompleteModel(currentCareyCompleteModel);
        careyUI->setCompleteBpm(juce::roundToInt(currentStandaloneBpm));
        careyUI->setCompleteSteps(currentCareyCompleteSteps);
        careyUI->setCompleteCfg(currentCompleteCfg);
        careyUI->setCompleteMaximumDurationSeconds(audioProcessor.getIsUsingLocalhost()
            ? CareyUI::kLocalMaximumDurationSeconds
            : CareyUI::kRemoteMaximumDurationSeconds);
        careyUI->setCompleteDurationSeconds(currentCareyCompleteDurationSeconds);
        careyUI->setCompleteUseSrcAsRef(currentCompleteUseSrcAsRef);
        careyUI->setCoverCaptionText(currentCoverCaption);
        careyUI->setCoverModel(currentCoverModel);
        careyUI->setCoverNoiseStrength(currentCoverNoiseStrength);
        careyUI->setCoverAudioStrength(currentCoverAudioStrength);
        careyUI->setCoverSteps(currentCoverSteps);
        careyUI->setCoverCfg(currentCoverCfg);
        careyUI->setCoverUseSrcAsRef(currentCoverUseSrcAsRef);
        careyUI->setCoverLoopAssistEnabled(currentCoverLoopAssistEnabled);
        careyUI->setCoverTrimToInputEnabled(currentCoverTrimToInputEnabled);
        careyUI->setKeyScale(currentCareyKeyScale);
        careyUI->setTimeSig(currentCareyTimeSig);
        careyUI->setCurrentSubTab(currentCareySubTab);
        careyUI->setLegoAdvancedOpen(currentCareyLegoAdvancedOpen);
        careyUI->setCompleteAdvancedOpen(currentCareyCompleteAdvancedOpen);
        careyUI->setCoverAdvancedOpen(currentCareyCoverAdvancedOpen);
        careyUI->setExtractAdvancedOpen(currentCareyExtractAdvancedOpen);
        careyUI->setArrangeAdvancedOpen(currentCareyArrangeAdvancedOpen);
        careyUI->setArrangeTracks(currentCareyArrangeTracks);
        careyUI->setArrangeCaptionText(currentCareyArrangeCaption);
        careyUI->setArrangeSteps(currentCareyArrangeSteps);
        careyUI->setArrangeCfg(currentCareyArrangeCfg);
        careyUI->setArrangeStrength(currentCareyArrangeStrength);
        careyUI->setArrangeLoopAssistEnabled(currentCareyArrangeLoopAssistEnabled);
        careyUI->setArrangeTrimToInputEnabled(currentCareyArrangeTrimToInputEnabled);
        careyUI->setLastSeed(currentCareyLastSeed);
        careyUI->setSeedState(currentCareyUseSeed, currentCareySeedText);
        setSharedLyrics(currentCareyLyrics);
        setSharedLyricsLanguage(currentCareyLanguage);
        syncCareyLoraUi();
    }

    if (aceMusicUI != nullptr)
        aceMusicUI->setAudioSourceRecording(transformRecording);

    if (yueyUI != nullptr)
    {
        yueyUI->setCurrentSubTab(currentYueySubTab);
        yueyUI->setContinuationMethod(currentYueyContinuationMethod);
        yueyUI->setCreatePrompt(currentYueyCreatePrompt);
        yueyUI->setRemixPrompt(currentYueyRemixPrompt);
        yueyUI->setContinuePrompt(currentYueyContinuePrompt);
        yueyUI->setLyricsText(currentCareyLyrics);
        yueyUI->setCreateInstrumental(currentYueyCreateInstrumental);
        yueyUI->setRemixInstrumental(currentYueyRemixInstrumental);
        yueyUI->setBpm(juce::JUCEApplicationBase::isStandaloneApp()
            ? currentYueyBpm
            : (audioProcessor.getCurrentBPM() > 0.0 ? audioProcessor.getCurrentBPM() : currentYueyBpm));
        yueyUI->setKey(currentYueyKey);
        yueyUI->setMeter(currentYueyMeter);
        yueyUI->setLastSeed(currentYueyLastSeed);
        yueyUI->setSeedState(currentYueyUseSeed, currentYueySeedText);
        yueyUI->setSampling(currentYueySampling, currentYueySamplingProfile);
        yueyUI->setAdvancedOpen(currentYueyAdvancedOpen);
        yueyUI->setCreateLength(currentYueyFixedBars, currentYueyBars);
        yueyUI->setContinueLength(currentYueyContinueFixedBars, currentYueyContinueBars);
        yueyUI->setTranscriptionMode(currentYueyTranscriptionMode);
        yueyUI->setAudioSourceRecording(transformRecording);
        yueyUI->setMidiSourceSelected(currentYueyMidiSelected);
        restoreYueyMidi();
        syncYueyStyleUi();
    }

    if (foundationUI != nullptr)
    {
        const auto foundationState = audioProcessor.getFoundationState();
        if (foundationState.isNotEmpty())
            foundationUI->restoreState(foundationState);

        foundationUI->setBpm(juce::JUCEApplicationBase::isStandaloneApp()
            ? currentStandaloneBpm
            : (audioProcessor.getCurrentBPM() > 0.0
                ? audioProcessor.getCurrentBPM() : 120.0));
    }

    setTerryAudioSource(transformRecording);
    updateBackendToggleButton();
    updateCareyTabAvailability();
    updateAllGenerationButtonStates();

    const auto restoredTab = initialTab;
    currentTab = restoredTab == ModelTab::Gary ? ModelTab::Terry : ModelTab::Gary;
    switchToTab(restoredTab);

    DBG("Applied host-loaded state to open editor");
}

void Gary4juceAudioProcessorEditor::persistEditorState()
{
    if (applyingProcessorState)
        return;

    const auto hostStateRevision = audioProcessor.getHostStateRevision();
    if (hostStateRevision != lastAppliedHostStateRevision)
    {
        lastAppliedHostStateRevision = hostStateRevision;
        applyProcessorStateToEditor();
        return;
    }

    if (foundationUI != nullptr)
        audioProcessor.setFoundationState(foundationUI->serializeState());

    audioProcessor.setEditorState(serializePersistentState());
}

void Gary4juceAudioProcessorEditor::showGarySettingsMenu()
{
    enum MenuItem
    {
        compactLayout = 1,
        wideLayout,
        audioStorage,
        stemSeparator,
        midiTranscription,
        localHost
    };

    juce::PopupMenu menu;
    menu.setLookAndFeel(&CustomLookAndFeel::popupLookAndFeel());
    menu.addSectionHeader("layout");
    menu.addItem(compactLayout, "compact", true,
        !usingWideLayout());
    menu.addItem(wideLayout, "wide", true,
        usingWideLayout());
    menu.addSeparator();
    menu.addItem(audioStorage,
        usingGaryDataFallback ? "audio storage (recovery)..." : "audio storage...");
    menu.addItem(stemSeparator, "stem separator...");
    if (getDettatoService().isAvailableForPlatform())
        menu.addItem(midiTranscription, "midi transcription...");
    menu.addItem(localHost, "gary4local host...");

    juce::Component::SafePointer<Gary4juceAudioProcessorEditor> safeThis(this);
    menu.showMenuAsync(
        juce::PopupMenu::Options()
            .withTargetComponent(&settingsButton)
            .withMinimumWidth(190),
        [safeThis](int result)
        {
            if (safeThis == nullptr || result == 0)
                return;

            if (result == compactLayout)
                safeThis->setEditorLayoutMode(EditorLayoutMode::Compact);
            else if (result == wideLayout)
                safeThis->setEditorLayoutMode(EditorLayoutMode::Wide);
            else if (result == audioStorage)
                safeThis->showStorageSettings();
            else if (result == stemSeparator)
                safeThis->showStemsSettings();
            else if (result == midiTranscription)
                safeThis->showDettatoSettings();
            else if (result == localHost)
                safeThis->showLocalHostSettings();
        });
}

bool Gary4juceAudioProcessorEditor::usingWideLayout() const
{
    return editorLayoutMode == EditorLayoutMode::Wide && !lanesForcedCompact;
}

bool Gary4juceAudioProcessorEditor::lanePanelFits(int width) const
{
    const auto& displays = juce::Desktop::getInstance().getDisplays();
    const auto* display = isShowing() ? displays.getDisplayForRect(getScreenBounds()) : displays.getPrimaryDisplay();
    return display == nullptr || width <= display->userArea.getWidth();
}

void Gary4juceAudioProcessorEditor::applyEditorSize()
{
    const bool wide = usingWideLayout();
    const int width = (wide ? kWideEditorWidth : kCompactEditorWidth)
        + (lanePanelShown() ? kLanePanelWidth : 0)
        + (stemsPanel != nullptr && !wide ? kStemsPanelWidth : 0);
    const int height = wide ? kWideEditorHeight : kCompactEditorHeight;
    if (getWidth() == width && getHeight() == height)
        resized();   // the panel may still have to show or hide
    else
        setSize(width, height);
}

// Shows or hides the automation lanes panel for the current tab, resizing the editor around it.
// The wide layout gives way to the compact one while the panel is open, if both don't fit on the
// screen, and comes back when the panel hides.
void Gary4juceAudioProcessorEditor::updateLanePanel()
{
    if (lanePanelShown())
    {
        if (editorLayoutMode == EditorLayoutMode::Wide && !lanesForcedCompact
            && !lanePanelFits(kWideEditorWidth + kLanePanelWidth))
        {
            lanesForcedCompact = true;
            showStatusMessage("compact layout while automation is open: no room beside the wide one", 3000);
        }
        updateLaneBackdrops();
    }
    else
        lanesForcedCompact = false;

    if (sa3LanePanelShown())
    {
        syncSA3Lanes();
        checkSA3LaneSupport(getServiceUrl(ServiceType::SA3, "/health"));
        updateSA3LaneTimeline();
    }
    else
        updateSA3LoraAutomation();
    if (dariusLanePanelShown())
        updateDariusLaneTimeline();
    applyEditorSize();
}

void Gary4juceAudioProcessorEditor::setEditorLayoutMode(EditorLayoutMode mode)
{
    if (editorLayoutMode == mode && !lanesForcedCompact)
        return;

    editorLayoutMode = mode;
    // An explicit choice replaces the compact layout the lanes panel asked for. If the panel
    // doesn't fit beside the wide layout, it closes rather than running off the screen.
    lanesForcedCompact = false;
    if (lanePanelShown() && mode == EditorLayoutMode::Wide
        && !lanePanelFits(kWideEditorWidth + kLanePanelWidth))
    {
        if (dariusLanePanelShown())
            dariusMrt2UI->getStyles().setAutomationOpen(false);
        else
        {
            sa3Lanes.open = false;
            if (sa3UI != nullptr)
                sa3UI->setAutomationOpen(false);
        }
        showStatusMessage("automation closed: no room beside the wide layout on this screen", 3000);
    }
    applyEditorSize();
    persistEditorState();
    showStatusMessage(mode == EditorLayoutMode::Wide
        ? "wide layout" : "compact layout", 1500);
    repaint();
}

void Gary4juceAudioProcessorEditor::setStandaloneBpm(double bpm)
{
    currentStandaloneBpm = juce::jlimit(40.0, 240.0, bpm);
    currentJerryManualBpm = juce::roundToInt(currentStandaloneBpm);
    currentSA3Bpm = currentStandaloneBpm;
    currentCareyCompleteBpm = juce::roundToInt(currentStandaloneBpm);

    if (!juce::JUCEApplicationBase::isStandaloneApp())
        return;

    if (jerryUI != nullptr)
        jerryUI->setManualBpm(currentJerryManualBpm);
    if (sa3UI != nullptr)
        sa3UI->setBpm(currentSA3Bpm);
    if (careyUI != nullptr)
        careyUI->setCompleteBpm(currentCareyCompleteBpm);
    if (foundationUI != nullptr)
        foundationUI->setBpm(currentStandaloneBpm);
    if (dariusMrt2UI != nullptr)
        dariusMrt2UI->setStandaloneBpm(currentStandaloneBpm);
}

//==============================================================================
Gary4juceAudioProcessorEditor::Gary4juceAudioProcessorEditor(Gary4juceAudioProcessor& p)
    : AudioProcessorEditor(&p), audioProcessor(p),
    cropButton("Crop", juce::DrawableButton::ImageFitted),
    yueyMidiButton("YueyMidi", juce::DrawableButton::ImageFitted),
    yueyScoreButton("YueyScore", juce::DrawableButton::ImageFitted),
    stemsButton("Stems", juce::DrawableButton::ImageFitted),
    stemsInputButton("StemsInput", juce::DrawableButton::ImageFitted),
    midiInputButton("MidiInput", juce::DrawableButton::ImageFitted),
    garyHelpButton("gary help", juce::DrawableButton::ImageFitted),
    jerryHelpButton("jerry help", juce::DrawableButton::ImageFitted),
    sa3HelpButton("sa3 help", juce::DrawableButton::ImageFitted),
    terryHelpButton("terry help", juce::DrawableButton::ImageFitted),
    dariusHelpButton("darius help", juce::DrawableButton::ImageFitted),
    yueyHelpButton("yuey help", juce::DrawableButton::ImageFitted),
    aceMusicHelpButton("ace music help", juce::DrawableButton::ImageFitted),
    foundationHelpButton("foundation help", juce::DrawableButton::ImageFitted),
    uploadButton("Upload", juce::DrawableButton::ImageFitted)

{
    editorCreatedAtMs = juce::Time::getCurrentTime().toMilliseconds();
    transformRecording = audioProcessor.getTransformRecording();
    restorePersistentState(audioProcessor.getEditorState());
    lastAppliedHostStateRevision = audioProcessor.getHostStateRevision();
    audioProcessor.setTransformRecording(transformRecording);

    applyEditorSize();

#if JUCE_MAC
    applyStandaloneDockIconIfAvailable();
#endif
    audioProcessor.addChangeListener(this);

    // Check initial backend connection status
    isConnected = audioProcessor.isBackendConnected();
    DBG("Editor created, backend connection status: " + juce::String(isConnected ? "Connected" : "Disconnected"));

    // ========== TAB BUTTONS SETUP ==========
    garyTabButton.setButtonText("gary");
    garyTabButton.setButtonStyle(CustomButton::ButtonStyle::Gary);
    garyTabButton.onClick = [this]() { switchToTab(ModelTab::Gary); };
    addAndMakeVisible(garyTabButton);

    jerryTabButton.setButtonText("jerry");
    jerryTabButton.setButtonStyle(CustomButton::ButtonStyle::Jerry);
    jerryTabButton.onClick = [this]()
        {
            const bool wasJerry = (currentTab == ModelTab::Jerry);
            switchToTab(ModelTab::Jerry);

            // If we were already on Jerry, still allow a SAOS prompt refresh.
            if (wasJerry)
                maybeFetchJerryPrompts();
        };
    addAndMakeVisible(jerryTabButton);

    terryTabButton.setButtonText("terry");
    terryTabButton.setButtonStyle(CustomButton::ButtonStyle::Terry);
    terryTabButton.onClick = [this]() { switchToTab(ModelTab::Terry); };
    // terryTabButton.setEnabled(false);  // Disabled until implemented
    addAndMakeVisible(terryTabButton);

    careyTabButton.setButtonText("carey");
    careyTabButton.setButtonStyle(CustomButton::ButtonStyle::Inactive);
    careyTabButton.onClick = [this]()
        {
            if (!isCareyTabAvailable())
            {
                showStatusMessage("carey is remote-only for now. switch backend to remote.", 3000);
                return;
            }
            switchToTab(ModelTab::Carey);
        };
    addAndMakeVisible(careyTabButton);
    careySubTabStep.setButtonText("ACE-Step");
    careySubTabMusic.setButtonText("ACE Music");
    careySubTabStep.onClick = [this]
    {
        careyShowsAceMusic = false;
        showCareySubTab(true);
        refreshCareyAvailableLoras(true);
        updateAllGenerationButtonStates();
        resized();
        repaint();
        persistEditorState();
    };
    careySubTabMusic.onClick = [this]
    {
        careyShowsAceMusic = true;
        showCareySubTab(true);
        updateAllGenerationButtonStates();
        resized();
        repaint();
        persistEditorState();
    };
    addChildComponent(careySubTabStep);
    addChildComponent(careySubTabMusic);

    yueyTabButton.setButtonText("yuey");
    yueyTabButton.setButtonStyle(CustomButton::ButtonStyle::Inactive);
    yueyTabButton.onClick = [this]() { switchToTab(ModelTab::Yuey); };
    addAndMakeVisible(yueyTabButton);

    dariusTabButton.setButtonText("darius");
    dariusTabButton.setButtonStyle(CustomButton::ButtonStyle::Darius);
    dariusTabButton.onClick = [this]() { switchToTab(ModelTab::Darius); };
    addAndMakeVisible(dariusTabButton);

    // Jerry sub-tab buttons (shown when Jerry main tab is active)
    jerrySubTabSA3.setButtonText("sa3");
    jerrySubTabSA3.setButtonStyle(CustomButton::ButtonStyle::Inactive);
    jerrySubTabSA3.onClick = [this]() { switchJerrySubTab(JerrySubTab::SA3); };
    addAndMakeVisible(jerrySubTabSA3);
    jerrySubTabSA3.setVisible(false);

    jerrySubTabSAOS.setButtonText("jerry (SAOS)");
    jerrySubTabSAOS.setButtonStyle(CustomButton::ButtonStyle::Jerry);
    jerrySubTabSAOS.onClick = [this]() { switchJerrySubTab(JerrySubTab::SAOS); };
    addAndMakeVisible(jerrySubTabSAOS);
    jerrySubTabSAOS.setVisible(false);

    dariusSubTabMRT3.setButtonText("MRT3");
    dariusSubTabMRT3.setTooltip("magenta-realtime 3, run by gary4local");
    dariusSubTabMRT3.onClick = [this]() { switchDariusSubTab(DariusSubTab::MRT3); };
    addChildComponent(dariusSubTabMRT3);
    dariusSubTabMRT2.setButtonText("MRT2");
    dariusSubTabMRT2.setTooltip("magenta-realtime 2, run by gary4local");
    dariusSubTabMRT2.onClick = [this]() { switchDariusSubTab(DariusSubTab::MRT2); };
    addChildComponent(dariusSubTabMRT2);
    dariusSubTabMRT1.setButtonText("MRT1");
    dariusSubTabMRT1.setTooltip("magenta-realtime 1, on a backend you set up");
    dariusSubTabMRT1.onClick = [this]() { switchDariusSubTab(DariusSubTab::MRT1); };
    addChildComponent(dariusSubTabMRT1);

    jerrySubTabFoundation.setButtonText("foundation-1");
    jerrySubTabFoundation.setButtonStyle(CustomButton::ButtonStyle::Inactive);
    jerrySubTabFoundation.onClick = [this]() { switchJerrySubTab(JerrySubTab::Foundation); };
    addAndMakeVisible(jerrySubTabFoundation);
    jerrySubTabFoundation.setVisible(false);

    garyUI = std::make_unique<GaryUI>();
    addAndMakeVisible(*garyUI);

    garyUI->onPromptDurationChanged = [this](float seconds)
    {
        currentPromptDuration = seconds;
        updateAllGenerationButtonStates();
    };

    garyUI->onModelChanged = [this](int index)
    {
        currentModelIndex = index;
        if (juce::isPositiveAndBelow(index, static_cast<int>(garyModelList.size())))
            preferredGaryModelPath = garyModelList[static_cast<size_t>(index)].fullPath;
    };

    garyUI->onSendToGary = [this]()
    {
        sendToGary();
    };

    garyUI->onContinue = [this]()
    {
        continueMusic();
    };

    garyUI->onRetry = [this]()
    {
        retryLastContinuation();
    };

    garyUI->onTopKChanged = [this](int value)
    {
        currentGaryTopK = value;
    };

    garyUI->onCfgChanged = [this](double value)
    {
        currentGaryCfg = static_cast<float>(value);
    };

    garyUI->onDescriptionChanged = [this](const juce::String& text)
    {
        currentGaryDescription = text;
    };

    garyUI->onLayoutHeightChanged = [this]()
    {
        currentGaryAdvancedOpen = garyUI->getAdvancedOpen();
        resized();
        repaint();
    };

    garyUI->setPromptDuration(currentPromptDuration);
    garyUI->setTopK(currentGaryTopK);
    garyUI->setCfgCoef(currentGaryCfg);
    garyUI->setDescription(currentGaryDescription);
    garyUI->setAdvancedOpen(currentGaryAdvancedOpen);
    garyUI->setLastSeed(currentGaryLastSeed);
    garyUI->setSeedState(currentGaryUseSeed, currentGarySeedText);

    // Fetch available models from backend (will populate dropdown when response arrives)
    if (isConnected)
        fetchGaryAvailableModels();

    // ========== JERRY CONTROLS SETUP ==========
    jerryUI = std::make_unique<JerryUI>();
    addAndMakeVisible(*jerryUI);

    // Configure for standalone or plugin mode
    jerryUI->setIsStandalone(juce::JUCEApplicationBase::isStandaloneApp());

    // Handle manual BPM changes in standalone mode
    jerryUI->onManualBpmChanged = [this](int newBpm)
    {
        setStandaloneBpm(newBpm);
        DBG("Manual BPM changed to: " + juce::String(newBpm));
        // The BPM will be retrieved via jerryUI->getManualBpm() when generating
    };

    jerryUI->onPromptChanged = [this](const juce::String& text)
    {
        currentJerryPrompt = text;
        updateAllGenerationButtonStates();
    };

    jerryUI->onCfgChanged = [this](float value)
    {
        currentJerryCfg = value;
    };

    jerryUI->onStepsChanged = [this](int value)
    {
        currentJerrySteps = value;
    };

    jerryUI->onSmartLoopToggled = [this](bool enabled)
    {
        generateAsLoop = enabled;
        updateAllGenerationButtonStates();
    };

    jerryUI->onLoopTypeChanged = [this](int index)
    {
        currentLoopType = loopTypeIndexToString(index);
    };

    jerryUI->onGenerate = [this]()
    {
        sendToJerry();
    };

    jerryUI->onModelChanged = [this](int index, bool isFinetune)
        {
            DBG("Jerry model changed to index " + juce::String(index) +
                " (isFinetune: " + juce::String(isFinetune ? "true" : "false") + ")");

            currentJerryModelIndex = index;
            currentJerryIsFinetune = isFinetune;

            if (jerryUI)
            {
                currentJerryModelKey = jerryUI->getSelectedModelKey();
                currentJerryModelType = jerryUI->getSelectedModelType();
                currentJerryFinetuneRepo = jerryUI->getSelectedFinetuneRepo();
                currentJerryFinetuneCheckpoint = jerryUI->getSelectedFinetuneCheckpoint();
                currentJerrySamplerType = jerryUI->getSelectedSamplerType();
                preferredJerryModelKey = currentJerryModelKey;
                preferredJerryFinetuneRepo = currentJerryFinetuneRepo;
                preferredJerryFinetuneCheckpoint = currentJerryFinetuneCheckpoint;

                DBG("Selected model components:");
                DBG("  Type: " + currentJerryModelType);
                DBG("  Repo: " + currentJerryFinetuneRepo);
                DBG("  Checkpoint: " + currentJerryFinetuneCheckpoint);
                DBG("  Sampler: " + currentJerrySamplerType);
            }
            // Avoid hammering the backend, but fetch the bank whenever the
            // selection changes, on localhost as on the remote backend.
            if (isFinetune
                && currentJerryFinetuneRepo.isNotEmpty()
                && currentJerryFinetuneCheckpoint.isNotEmpty())
            {
                DBG("[prompts] onModelChanged -> fetching by repo+ckpt: "
                    + currentJerryFinetuneRepo + " | " + currentJerryFinetuneCheckpoint);
                fetchJerryPrompts(currentJerryFinetuneRepo, currentJerryFinetuneCheckpoint);
            }
            else
            {
                // Either standard model or we don't have repo/ckpt yet—ask backend for the active finetune.
                DBG("[prompts] onModelChanged -> using prefer=finetune (TTL guarded)");
                maybeFetchJerryPrompts(); // will no-op if TTL/in-flight/cache says so
            }
        };

    jerryUI->onSamplerTypeChanged = [this](const juce::String& samplerType)
        {
            currentJerrySamplerType = samplerType;
            DBG("Jerry sampler type changed to: " + samplerType);
        };

    jerryUI->setPromptText(currentJerryPrompt);
    jerryUI->setCfg(currentJerryCfg);
    jerryUI->setSteps(currentJerrySteps);
    jerryUI->setSmartLoop(generateAsLoop);
    jerryUI->setLoopType(loopTypeStringToIndex(currentLoopType));
    jerryUI->setBpm((int)audioProcessor.getCurrentBPM());
    jerryUI->setManualBpm(juce::roundToInt(currentStandaloneBpm));
    jerryUI->setButtonsEnabled(false, isServiceReachable(ServiceType::Jerry), isGenerating);

    // ========== SA3 CONTROLS SETUP ==========
    sa3UI = std::make_unique<SA3UI>();
    addAndMakeVisible(*sa3UI);
    sa3UI->setMaximumDurationSeconds(getSA3MaximumDurationSeconds());
    const bool isStandaloneApp = juce::JUCEApplicationBase::isStandaloneApp();
    sa3UI->setIsStandalone(isStandaloneApp);
    sa3UI->onBpmChanged = [this](double bpm)
    {
        setStandaloneBpm(bpm);
    };

    sa3UI->onPromptChanged = [this](const juce::String& text)
    {
        currentSA3Prompt = text;
        updateSA3EnablementSnapshot();
    };
    sa3UI->onDurationChanged = [this](int seconds)
    {
        currentSA3DurationSeconds = juce::jlimit(1, getSA3MaximumDurationSeconds(), seconds);
    };
    sa3UI->onLoopChanged = [this](bool enabled)
    {
        currentSA3LoopEnabled = enabled;
        updateSA3EnablementSnapshot();
    };
    sa3UI->onGenerateKeepsGoingChanged = [this](bool keepsGoing)
    {
        currentSA3GenerateKeepsGoing = keepsGoing;
    };
    sa3UI->onContinueKeepsGoingChanged = [this](bool keepsGoing)
    {
        currentSA3ContinueKeepsGoing = keepsGoing;
    };
    sa3UI->onBarsChanged = [this](int bars)
    {
        currentSA3Bars = bars;
    };
    sa3UI->onStepsChanged = [this](int steps)
    {
        currentSA3Steps = juce::jlimit(1, 50, steps);
    };
    sa3UI->onCfgChanged = [this](double value)
    {
        currentSA3Cfg = juce::jlimit(0.5, 2.0, value);
    };
    sa3UI->onShiftChanged = [this](const juce::String& shift)
    {
        currentSA3Shift = shift.trim().toLowerCase();
        if (currentSA3Shift.isEmpty())
            currentSA3Shift = "logsnr";
    };
    sa3UI->onKeyScaleChanged = [this](const juce::String& keyScale)
    {
        currentSA3KeyScale = keyScale.trim();
    };
    sa3UI->onNegativePromptChanged = [this](const juce::String& text)
    {
        currentSA3NegativePrompt = text.trim();
    };
    sa3UI->onSubTabChanged = [this](SA3UI::SubTab subTab)
    {
        currentSA3SubTab = subTab;
        updateSA3EnablementSnapshot();
    };
    sa3UI->onLayoutHeightChanged = [this]()
    {
        resized();
        repaint();
    };
    sa3UI->onGenerate = [this]() { sendToSA3(); };
    sa3UI->onGenerateDiceRequested = [this]() { requestSA3DicePrompt(SA3UI::SubTab::Generate); };
    sa3UI->onTransformPromptChanged = [this](const juce::String& text)
    {
        currentSA3TransformPrompt = text;
        updateSA3EnablementSnapshot();
    };
    sa3UI->onTransformStrengthChanged = [this](double value)
    {
        currentSA3TransformStrength = juce::jlimit(0.01, 1.0, value);
    };
    sa3UI->onTransformAudioSourceChanged = [this](bool useRecording)
    {
        setTerryAudioSource(useRecording);
    };
    sa3UI->onTransform = [this]() { sendSA3Transform(); };
    sa3UI->onTransformDiceRequested = [this]() { requestSA3DicePrompt(SA3UI::SubTab::Transform); };
    sa3UI->onContinuePromptChanged = [this](const juce::String& text)
    {
        currentSA3ContinuePrompt = text;
        updateSA3EnablementSnapshot();
    };
    sa3UI->onContinueAddSecondsChanged = [this](int seconds)
    {
        currentSA3ContinueAddSeconds = juce::jlimit(1, getSA3MaximumDurationSeconds(), seconds);
    };
    sa3UI->onContinueLatentPrefixChanged = [this](bool enabled)
    {
        currentSA3ContinueLatentPrefix = enabled;
    };
    sa3UI->onContinueAudioSourceChanged = [this](bool useRecording)
    {
        setTerryAudioSource(useRecording);
    };
    sa3UI->onContinue = [this]() { sendSA3Continue(); };
    sa3UI->onContinueDiceRequested = [this]() { requestSA3DicePrompt(SA3UI::SubTab::Continue); };
    sa3UI->onLoraSelectionChanged = [this]()
    {
        sa3PromptRequestNonce.fetch_add(1);
        updateSA3EnablementSnapshot();
        syncSA3Lanes();
    };
    sa3UI->onAutomationToggled = [this](bool open)
    {
        sa3Lanes.open = open;
        updateLanePanel();
        persistEditorState();
    };

    {
        SA3LaneEditor::Host laneHost;
        laneHost.isMissing = [this](const gary::SA3Lane& lane)
        {
            return sa3UI == nullptr || !sa3lanes::isActive(lane, sa3UI->getActiveLoras());
        };
        laneHost.resetStrength = [this](const gary::SA3Lane& lane)
        {
            return sa3UI == nullptr ? 0.f : (float)sa3lanes::strengthOf(lane, sa3UI->getActiveLoras());
        };
        laneHost.rollPrompt = [this](size_t laneIndex) { rollSA3LanePrompt(laneIndex); };
        laneHost.notify = [this](const juce::String& message) { showStatusMessage(message, 2500); };
        laneHost.changed = [this]()
        {
            updateSA3LoraAutomation();
            persistEditorState();
        };
        sa3LaneEditor = std::make_unique<SA3LaneEditor>(sa3Lanes, std::move(laneHost));
        addChildComponent(*sa3LaneEditor);
    }

    sa3UI->setBpm(isStandaloneApp ? currentStandaloneBpm : audioProcessor.getCurrentBPM());
    sa3UI->setPromptText(currentSA3Prompt);
    sa3UI->setTransformPromptText(currentSA3TransformPrompt);
    sa3UI->setTransformStrength(currentSA3TransformStrength);
    sa3UI->setContinuePromptText(currentSA3ContinuePrompt);
    sa3UI->setContinueAddSeconds(currentSA3ContinueAddSeconds);
    sa3UI->setContinueLatentPrefixEnabled(currentSA3ContinueLatentPrefix);
    sa3UI->setGenerateKeepsGoing(currentSA3GenerateKeepsGoing);
    sa3UI->setContinueKeepsGoing(currentSA3ContinueKeepsGoing);
    sa3UI->setTransformAudioSourceRecording(transformRecording);
    sa3UI->setTransformAudioSourceAvailability(savedSamples > 0, hasOutputAudio);
    sa3UI->setContinueAudioSourceRecording(transformRecording);
    sa3UI->setContinueAudioSourceAvailability(savedSamples > 0, hasOutputAudio);
    sa3UI->setDurationSeconds(currentSA3DurationSeconds);
    sa3UI->setLoopEnabled(currentSA3LoopEnabled);
    sa3UI->setBars(currentSA3Bars);
    sa3UI->setSteps(currentSA3Steps);
    sa3UI->setCfgScale(currentSA3Cfg);
    sa3UI->setShift(currentSA3Shift);
    sa3UI->setKeyScale(currentSA3KeyScale);
    sa3UI->setNegativePromptText(currentSA3NegativePrompt);
    sa3UI->setCurrentSubTab(currentSA3SubTab);
    sa3UI->setAdvancedOpen(currentSA3AdvancedOpen);
    sa3UI->setLastSeed(currentSA3LastSeed);
    sa3UI->setSeedState(currentSA3UseSeed, currentSA3SeedText);
    sa3UI->setLoraState(currentSA3UseLora, currentSA3LoraSelections);
    sa3UI->setAutomationOpen(sa3Lanes.open);
    sa3UI->setRemoteAvailable(isServiceReachable(ServiceType::SA3));
    sa3UI->setGenerateButtonEnabled(false, false);
    sa3UI->setDiceButtonsEnabled(false);
    sa3UI->setVisibleForTab(false);

    // ========== TERRY UI SETUP ==========
    terryUI = std::make_unique<TerryUI>();
    addAndMakeVisible(*terryUI);

    terryVariationNames = getTerryVariationNames();

    terryUI->setVariations(terryVariationNames, currentTerryVariation);
    terryUI->setCustomPrompt(currentTerryCustomPrompt);
    terryUI->setFlowstep(currentTerryFlowstep);
    terryUI->setUseMidpointSolver(useMidpointSolver);
    terryUI->setAudioSourceRecording(transformRecording);
    terryUI->setVisibleForTab(false);

    terryUI->onVariationChanged = [this](int index)
    {
        currentTerryVariation = index;
        if (currentTerryVariation >= 0)
            currentTerryCustomPrompt = "";
        updateTerryEnablementSnapshot();
    };

    terryUI->onCustomPromptChanged = [this](const juce::String& text)
    {
        currentTerryCustomPrompt = text;
        if (!currentTerryCustomPrompt.trim().isEmpty())
            currentTerryVariation = -1;
        updateTerryEnablementSnapshot();
    };

    terryUI->onFlowstepChanged = [this](float value)
    {
        currentTerryFlowstep = value;
    };

    terryUI->onSolverChanged = [this](bool useMidpointValue)
    {
        useMidpointSolver = useMidpointValue;
    };

    terryUI->onAudioSourceChanged = [this](bool useRecording)
    {
        setTerryAudioSource(useRecording);
    };

    terryUI->onTransform = [this]()
    {
        sendToTerry();
    };

    terryUI->onUndo = [this]()
    {
        undoTerryTransform();
    };

    updateTerryEnablementSnapshot();

    // ========== DARIUS UI ==========
    dariusMrt3UI = std::make_unique<DariusMrt3UI>();
    addChildComponent(*dariusMrt3UI);
    dariusMrt3UI->onAudioSourceChanged = [this](bool useRecording) { setTerryAudioSource(useRecording); };
    dariusMrt3UI->onGenerate = [this]() { onClickDariusMrt3Generate(); };
    dariusMrt3UI->onStateChanged = [this]() { persistEditorState(); };
    dariusMrt3UI->setAudioSourceAvailability(savedSamples > 0, hasOutputAudio);
    dariusMrt3UI->setAudioSourceRecording(audioProcessor.getTransformRecording());
    dariusMrt3UI->restoreState(pendingDariusMrt3State);

    dariusMrt2UI = std::make_unique<DariusMrt2UI>();
    addChildComponent(*dariusMrt2UI);
    dariusMrt2UI->setStandalone(juce::JUCEApplicationBase::isStandaloneApp());
    dariusMrt2UI->setStandaloneBpm(currentStandaloneBpm);
    dariusMrt2UI->onBpmChanged = [this](double bpm) { setStandaloneBpm(bpm); persistEditorState(); };
    dariusMrt2UI->onGenerate = [this]() { onClickDariusMrt2Generate(); };
    dariusMrt2UI->onStateChanged = [this]()
    {
        if (dariusLanePanelShown())
            dariusLaneEditor->repaint(); // a flat lane follows its slider
        persistEditorState();
    };
    {
        auto& styles = dariusMrt2UI->getStyles();
        SA3LaneEditor::Host laneHost;
        laneHost.resetStrength = [&styles](const gary::SA3Lane& lane) { return styles.weightOf(lane); };
        laneHost.notify = [this](const juce::String& message) { showStatusMessage(message, 2500); };
        laneHost.changed = [&styles]() { styles.lanesEdited(); };
        SA3LaneEditor::Look look;
        look.maxAmount = 1.f;
        look.blend = false;
        look.prompts = false;
        look.accent = Theme::Colors::Darius;
        dariusLaneEditor = std::make_unique<SA3LaneEditor>(styles.getLanes(), std::move(laneHost), std::move(look));
        addChildComponent(*dariusLaneEditor);
        styles.onLanesReplaced = [this]() { if (dariusLaneEditor != nullptr) dariusLaneEditor->lanesReplaced(); };
        styles.onAutomationToggled = [this]() { updateLanePanel(); };
    }
    dariusMrt2UI->restoreState(pendingDariusMrt2State);

    dariusUI = std::make_unique<DariusUI>();
    addAndMakeVisible(*dariusUI);

    dariusUI->onUrlChanged = [this](const juce::String& newUrl)
    {
        dariusBackendUrl = newUrl;
    };

    dariusUI->onHealthCheckRequested = [this]()
    {
        checkDariusHealth();
    };

    dariusUI->onRefreshConfigRequested = [this]()
    {
        clearDariusSteeringAssets();
        fetchDariusConfig();
    };

    dariusUI->onFetchCheckpointsRequested = [this]()
    {
        if (dariusIsFetchingCheckpoints)
            return;
        if (!dariusConnected)
            return;
        if (!dariusUI)
            return;
        if (dariusUI->getUsingBaseModel())
            return;

        syncDariusRepoFromField();
        dariusUI->requestOpenCheckpointMenuAfterFetch();
        dariusIsFetchingCheckpoints = true;
        dariusUI->setIsFetchingCheckpoints(true);
        fetchDariusCheckpoints(dariusFinetuneRepo, dariusFinetuneRevision);
    };

    dariusUI->onApplyWarmRequested = [this]()
    {
        beginDariusApplyAndWarm();
    };

    dariusUI->onGenerateRequested = [this]()
    {
        onClickGenerate();
    };

    dariusUI->onUseBaseModelToggled = [this](bool useBase)
    {
        dariusUseBaseModel = useBase;
        dariusUI->setUsingBaseModel(useBase);
        if (useBase)
        {
            dariusSelectedStepStr = "latest";
            clearDariusSteeringAssets();
        }
        updateDariusModelConfigUI();
    };

    dariusUI->onFinetuneRepoChanged = [this](const juce::String& repoText)
    {
        auto trimmed = repoText.trim();
        if (trimmed.isEmpty())
            trimmed = "thepatch/magenta-ft";
        dariusFinetuneRepo = trimmed;
        dariusUI->setFinetuneRepo(dariusFinetuneRepo);
    };

    dariusUI->onCheckpointSelected = [this](const juce::String& step)
    {
        dariusSelectedStepStr = step;
        updateDariusModelControlsEnabled();
    };

    dariusUI->onAudioSourceChanged = [this](bool useRecording)
    {
        DBG("darius generation source set to " + juce::String(useRecording ? "Recording" : "Output"));
        setTerryAudioSource(useRecording);
    };

    dariusUI->setBackendUrl(dariusBackendUrl);
    dariusUI->setConnectionStatusText("not checked");
    dariusUI->setUsingBaseModel(dariusUseBaseModel);
    dariusUI->setFinetuneRepo(dariusFinetuneRepo);
    dariusUI->setCheckpointSteps(dariusCheckpointSteps);
    dariusUI->setSelectedCheckpointStep(dariusSelectedStepStr);
    dariusUI->setConnected(dariusConnected);
    dariusUI->setSavedRecordingAvailable(savedSamples > 0);
    dariusUI->setOutputAudioAvailable(hasOutputAudio);
    dariusUI->setAudioSourceRecording(audioProcessor.getTransformRecording());
    dariusUI->setBpm(audioProcessor.getCurrentBPM());
    dariusUI->setSteeringAssets(dariusAssetsMeanAvailable, dariusAssetsCentroidCount, dariusCentroidWeights);
    dariusUI->restoreState(pendingDariusState);
    dariusBackendUrl = dariusUI->getBackendUrl();
    dariusUseBaseModel = dariusUI->getUsingBaseModel();
    dariusFinetuneRepo = dariusUI->getFinetuneRepo();
    dariusSelectedStepStr = dariusUI->getSelectedCheckpointStep();
    dariusCentroidWeights = dariusUI->getCentroidWeights();
    setTerryAudioSource(transformRecording);

    // ========== CAREY UI ==========
    careyUI = std::make_unique<CareyUI>();
    addAndMakeVisible(*careyUI);
    setupAceMusicUI();

    careyUI->onSubTabChanged = [this](CareyUI::SubTab tab)
    {
        currentCareySubTab = tab;
        if (tab == CareyUI::SubTab::Lego
            || tab == CareyUI::SubTab::Continue
            || tab == CareyUI::SubTab::Generate
            || tab == CareyUI::SubTab::Complete
            || tab == CareyUI::SubTab::Cover)
            refreshCareyAvailableLoras(true);
        resized();
        repaint();
    };
    careyUI->onLayoutHeightChanged = [this]()
    {
        resized();
        repaint();
    };
    careyUI->onCaptionChanged = [this](const juce::String& text) { currentCareyCaption = text; };
    careyUI->onTrackChanged = [this](const juce::String& track) { currentCareyTrackName = track.trim().toLowerCase(); };
    careyUI->onStepsChanged = [this](int steps) { currentCareySteps = juce::jlimit(32, 100, steps); };
    careyUI->onLegoCfgChanged = [this](double val) { currentLegoCfg = juce::jlimit(3.0, 10.0, val); };
    careyUI->onLegoUseLoraChanged = [this](bool enabled)
    {
        currentCareyLegoUseLora = enabled && !availableCareyLoras.isEmpty();
        if (currentCareyLegoUseLora && currentCareyLegoLora.isEmpty() && !availableCareyLoras.isEmpty())
        {
            currentCareyLegoLora = availableCareyLoras[0];
            syncCareyLoraUi();
        }
    };
    careyUI->onLegoLoraChanged = [this](const juce::String& loraName)
    {
        currentCareyLegoLora = loraName.trim();
    };
    careyUI->onLegoLoraScaleChanged = [this](double value)
    {
        currentCareyLegoLoraScale = juce::jlimit(0.0, 1.0, value);
    };
    careyUI->onLoopAssistChanged = [this](bool enabled) { currentCareyLoopAssistEnabled = enabled; };
    careyUI->onTrimToInputChanged = [this](bool enabled) { currentCareyTrimToInputEnabled = enabled; };
    careyUI->onLyricsChanged = [this](const juce::String& text) { setSharedLyrics(text); };
    careyUI->onLyricsLanguageChanged = [this](const juce::String& lang) { setSharedLyricsLanguage(lang); };
    careyUI->onGenerate = [this]() { sendToCarey(); };

    careyUI->onExtractTrackChanged = [this](const juce::String& track) { currentCareyExtractTrackName = track.trim().toLowerCase(); };
    careyUI->onExtractBpmChanged = [this](int bpm) { currentCareyExtractBpm = juce::jlimit(20, 300, bpm); };
    careyUI->onExtractStepsChanged = [this](int steps) { currentCareyExtractSteps = juce::jlimit(32, 100, steps); };
    careyUI->onExtractCfgChanged = [this](double val) { currentCareyExtractCfg = juce::jlimit(3.0, 10.0, val); };
    careyUI->onExtractGenerate = [this]() { sendToCareyExtract(); };

    careyUI->onCompleteCaptionChanged = [this](const juce::String& text) { currentCareyCompleteCaption = text; };
    careyUI->onCompleteCaptionDiceRequested = [this]() { requestCareyCompleteCaption(); };
    careyUI->onCompleteUseLoraChanged = [this](bool enabled)
    {
        currentCareyCompleteUseLora = enabled && !availableCareyLoras.isEmpty();
        if (currentCareyCompleteUseLora && currentCareyCompleteLora.isEmpty() && !availableCareyLoras.isEmpty())
        {
            currentCareyCompleteLora = availableCareyLoras[0];
            syncCareyLoraUi();
        }
    };
    careyUI->onCompleteLoraChanged = [this](const juce::String& loraName)
    {
        currentCareyCompleteLora = loraName.trim();
    };
    careyUI->onCompleteLoraScaleChanged = [this](double value)
    {
        currentCareyCompleteLoraScale = juce::jlimit(0.0, 1.0, value);
    };
    careyUI->onCompleteModelChanged = [this](const juce::String& model)
    {
        currentCareyCompleteModel = model.trim().toLowerCase();
    };
    careyUI->onCompleteBpmChanged = [this](int bpm) { setStandaloneBpm(bpm); };
    careyUI->onCompleteStepsChanged = [this](int steps) { currentCareyCompleteSteps = juce::jlimit(8, 100, steps); };
    careyUI->onCompleteCfgChanged = [this](double val) { currentCompleteCfg = juce::jlimit(1.0, 10.0, val); };
    careyUI->onCompleteDurationChanged = [this](int seconds)
    {
        const int maximumSeconds = audioProcessor.getIsUsingLocalhost()
            ? CareyUI::kLocalMaximumDurationSeconds
            : CareyUI::kRemoteMaximumDurationSeconds;
        currentCareyCompleteDurationSeconds = juce::jlimit(30, maximumSeconds, seconds);
    };
    careyUI->onCompleteGenerate = [this]() { sendToCareyComplete(); };
    careyUI->onGenerateGenerate = [this]() { sendToCareyGenerate(); };

    careyUI->onArrangeTracksChanged = [this](const juce::StringArray& tracks) { currentCareyArrangeTracks = tracks; };
    careyUI->onArrangeCaptionChanged = [this](const juce::String& text) { currentCareyArrangeCaption = text; };
    careyUI->onArrangeCaptionDiceRequested = [this]() { requestCareyArrangeCaption(); };
    careyUI->onArrangeUseLoraChanged = [this](bool enabled)
    {
        currentCareyArrangeUseLora = enabled && !availableCareyLoras.isEmpty();
        if (currentCareyArrangeUseLora && currentCareyArrangeLora.isEmpty() && !availableCareyLoras.isEmpty())
        {
            currentCareyArrangeLora = availableCareyLoras[0];
            syncCareyLoraUi();
        }
    };
    careyUI->onArrangeLoraChanged = [this](const juce::String& loraName) { currentCareyArrangeLora = loraName.trim(); };
    careyUI->onArrangeLoraScaleChanged = [this](double value) { currentCareyArrangeLoraScale = juce::jlimit(0.0, 1.0, value); };
    careyUI->onArrangeStepsChanged = [this](int steps) { currentCareyArrangeSteps = juce::jlimit(32, 100, steps); };
    careyUI->onArrangeCfgChanged = [this](double value) { currentCareyArrangeCfg = juce::jlimit(3.0, 10.0, value); };
    careyUI->onArrangeStrengthChanged = [this](double value) { currentCareyArrangeStrength = juce::jlimit(0.0, 1.0, value); };
    careyUI->onArrangeLoopAssistChanged = [this](bool enabled) { currentCareyArrangeLoopAssistEnabled = enabled; };
    careyUI->onArrangeTrimToInputChanged = [this](bool enabled) { currentCareyArrangeTrimToInputEnabled = enabled; };
    careyUI->onArrangeGenerate = [this]() { sendToCareyArrange(); };
    // onCompleteLyricsChanged removed - lyrics are shared, onLyricsChanged handles all tabs
    careyUI->onCompleteUseSrcAsRefChanged = [this](bool enabled) { currentCompleteUseSrcAsRef = enabled; };

    careyUI->onCoverCaptionChanged = [this](const juce::String& text) { currentCoverCaption = text; };
    careyUI->onCoverCaptionDiceRequested = [this]() { requestCareyCoverCaption(); };
    careyUI->onCoverUseLoraChanged = [this](bool enabled)
    {
        currentCoverUseLora = enabled && !availableCareyLoras.isEmpty();
        if (currentCoverUseLora && currentCoverLora.isEmpty() && !availableCareyLoras.isEmpty())
        {
            currentCoverLora = availableCareyLoras[0];
            syncCareyLoraUi();
        }
    };
    careyUI->onCoverLoraChanged = [this](const juce::String& loraName)
    {
        currentCoverLora = loraName.trim();
    };
    careyUI->onCoverLoraScaleChanged = [this](double value)
    {
        currentCoverLoraScale = juce::jlimit(0.0, 1.0, value);
    };
    careyUI->onCoverModelChanged = [this](const juce::String& model)
    {
        currentCoverModel = model.trim().toLowerCase();
    };
    // onCoverLyricsChanged removed - lyrics are shared, onLyricsChanged handles all tabs
    careyUI->onCoverNoiseStrengthChanged = [this](double val) { currentCoverNoiseStrength = juce::jlimit(0.0, 1.0, val); };
    careyUI->onCoverAudioStrengthChanged = [this](double val) { currentCoverAudioStrength = juce::jlimit(0.0, 1.0, val); };
    careyUI->onCoverStepsChanged = [this](int steps) { currentCoverSteps = juce::jlimit(8, 100, steps); };
    careyUI->onCoverCfgChanged = [this](double val) { currentCoverCfg = juce::jlimit(1.0, 10.0, val); };
    careyUI->onCoverUseSrcAsRefChanged = [this](bool enabled) { currentCoverUseSrcAsRef = enabled; };
    careyUI->onCoverLoopAssistChanged = [this](bool enabled) { currentCoverLoopAssistEnabled = enabled; };
    careyUI->onCoverTrimToInputChanged = [this](bool enabled) { currentCoverTrimToInputEnabled = enabled; };
    careyUI->onCoverGenerate = [this]() { sendToCareyCover(); };

    careyUI->onKeyScaleChanged = [this](const juce::String& ks) { currentCareyKeyScale = ks; };
    careyUI->onTimeSigChanged = [this](const juce::String& ts) { currentCareyTimeSig = ts; };

    careyUI->setCaptionText(currentCareyCaption);
    careyUI->setTrackName(currentCareyTrackName);
    careyUI->setSteps(currentCareySteps);
    careyUI->setLegoCfg(currentLegoCfg);
    careyUI->setLegoLoraScale(currentCareyLegoLoraScale);
    careyUI->setLegoUseLora(currentCareyLegoUseLora);
    careyUI->setLoopAssistEnabled(currentCareyLoopAssistEnabled);
    careyUI->setTrimToInputEnabled(currentCareyTrimToInputEnabled);
    careyUI->setExtractTrackName(currentCareyExtractTrackName);
    careyUI->setExtractBpm(currentCareyExtractBpm);
    careyUI->setExtractSteps(currentCareyExtractSteps);
    careyUI->setExtractCfg(currentCareyExtractCfg);
    careyUI->setCompleteCaptionText(currentCareyCompleteCaption);
    careyUI->setCompleteModel(currentCareyCompleteModel);
    careyUI->setCompleteBpm(juce::roundToInt(currentStandaloneBpm));
    careyUI->setCompleteSteps(currentCareyCompleteSteps);
    careyUI->setCompleteCfg(currentCompleteCfg);
    careyUI->setCompleteMaximumDurationSeconds(audioProcessor.getIsUsingLocalhost()
        ? CareyUI::kLocalMaximumDurationSeconds
        : CareyUI::kRemoteMaximumDurationSeconds);
    careyUI->setCompleteDurationSeconds(currentCareyCompleteDurationSeconds);
    careyUI->setCompleteLoraScale(currentCareyCompleteLoraScale);
    careyUI->setCompleteUseSrcAsRef(currentCompleteUseSrcAsRef);
    careyUI->setCoverModelSelectionEnabled(kCareyCoverModelExperimentEnabled);
    careyUI->setExtractRemoteGenerationEnabled(true);
    careyUI->setModelFamilySelectable(audioProcessor.getIsUsingLocalhost());
    careyUI->setModelFamilyXl(careyUsesXl());
    careyUI->onModelFamilyChanged = [this](bool xl)
    {
        currentCareyXl = xl;
        applyCareyModelFamily();
    };
    careyUI->setCoverModel(currentCoverModel);
    careyUI->setCoverNoiseStrength(currentCoverNoiseStrength);
    careyUI->setCoverAudioStrength(currentCoverAudioStrength);
    careyUI->setCoverSteps(currentCoverSteps);
    careyUI->setCoverCfg(currentCoverCfg);
    careyUI->setCoverLoraScale(currentCoverLoraScale);
    careyUI->setCoverUseLora(currentCoverUseLora);
    careyUI->setCoverUseSrcAsRef(currentCoverUseSrcAsRef);
    careyUI->setCoverCaptionText(currentCoverCaption);
    careyUI->setCoverLoopAssistEnabled(currentCoverLoopAssistEnabled);
    careyUI->setCoverTrimToInputEnabled(currentCoverTrimToInputEnabled);
    careyUI->setKeyScale(currentCareyKeyScale);
    careyUI->setTimeSig(currentCareyTimeSig);
    careyUI->setCurrentSubTab(currentCareySubTab);
    careyUI->setLegoAdvancedOpen(currentCareyLegoAdvancedOpen);
    careyUI->setCompleteAdvancedOpen(currentCareyCompleteAdvancedOpen);
    careyUI->setCoverAdvancedOpen(currentCareyCoverAdvancedOpen);
    careyUI->setExtractAdvancedOpen(currentCareyExtractAdvancedOpen);
    careyUI->setArrangeAdvancedOpen(currentCareyArrangeAdvancedOpen);
    careyUI->setArrangeTracks(currentCareyArrangeTracks);
    careyUI->setArrangeCaptionText(currentCareyArrangeCaption);
    careyUI->setArrangeSteps(currentCareyArrangeSteps);
    careyUI->setArrangeCfg(currentCareyArrangeCfg);
    careyUI->setArrangeStrength(currentCareyArrangeStrength);
    careyUI->setArrangeLoopAssistEnabled(currentCareyArrangeLoopAssistEnabled);
    careyUI->setArrangeTrimToInputEnabled(currentCareyArrangeTrimToInputEnabled);
    careyUI->setLastSeed(currentCareyLastSeed);
    careyUI->setSeedState(currentCareyUseSeed, currentCareySeedText);
    syncCareyLoraUi();
    careyUI->setGenerateButtonEnabled(false, false, false);

    // Restore persisted lyrics + language from processor (shared across all tabs)
    currentCareyLyrics = audioProcessor.getCareyLyrics();
    currentCareyLanguage = audioProcessor.getCareyLanguage();
    DBG("[carey] *** RESTORING SHARED LYRICS: '" + currentCareyLyrics.substring(0, 50) + "' lang=" + currentCareyLanguage + " ***");
    setSharedLyrics(currentCareyLyrics);
    setSharedLyricsLanguage(currentCareyLanguage);

    updateCareyTabAvailability();

    // ========== YUEY UI ==========
    yueyUI = std::make_unique<YueyUI>();
    yueyUI->setIsStandalone(juce::JUCEApplicationBase::isStandaloneApp());
    addAndMakeVisible(*yueyUI);
    yueyUI->onLayoutHeightChanged = [this]()
    {
        if (currentTab == ModelTab::Yuey && usingWideLayout())
        {
            resized();
            repaint();
        }
    };
    yueyUI->onSubTabChanged = [this](YueyUI::SubTab tab)
    {
        currentYueySubTab = tab;
        updateYueyEnablementSnapshot();
        persistEditorState();
    };
    yueyUI->onContinuationMethodChanged = [this](YueyUI::ContinuationMethod method)
    {
        currentYueyContinuationMethod = method;
        persistEditorState();
    };
    yueyUI->onPromptChanged = [this](YueyUI::SubTab, const juce::String& text)
    {
        // One prompt for create, remix and continue, whichever box it came from.
        setYueyPrompt(text);
        updateYueyEnablementSnapshot();
    };
    yueyUI->onLyricsChanged = [this](const juce::String& text)
    {
        setSharedLyrics(text);
    };
    yueyUI->onAudioSourceChanged = [this](bool useRecording)
    {
        setTerryAudioSource(useRecording);
        updateYueyEnablementSnapshot();
    };
    yueyUI->onPlanningChanged = [this]()
    {
        if (!yueyUI) return;
        currentYueyCreateInstrumental = yueyUI->getCreateInstrumental();
        currentYueyRemixInstrumental = yueyUI->getRemixInstrumental();
        currentYueyBpm = yueyUI->getBpm();
        currentYueyKey = yueyUI->getKey();
        currentYueyMeter = yueyUI->getMeter();
        currentYueyFixedBars = yueyUI->getCreateFixedBars();
        currentYueyBars = yueyUI->getCreateBars();
        currentYueyContinueFixedBars = yueyUI->getContinueFixedBars();
        currentYueyContinueBars = yueyUI->getContinueBars();
        currentYueyTranscriptionMode = yueyUI->getTranscriptionMode();
        currentYueyContinuationMethod = yueyUI->getContinuationMethod();
        // The tempo and meter the midi score is written at may have just changed.
        if (currentYueyMidiSelected)
            refreshYueyMidi();
    };
    yueyUI->onMidiSourceChanged = [this](bool selected)
    {
        currentYueyMidiSelected = selected;
        refreshYueyMidi();
        persistEditorState();
    };
    yueyUI->onMidiFile = [this](YueyUI::MidiLane lane, const juce::File& file)
    {
        loadYueyMidiFile(lane, file);
    };
    yueyUI->onMidiCleared = [this](YueyUI::MidiLane lane) { clearYueyMidi(lane); };
    yueyUI->onLoraChanged = [this]()
    {
        if (!yueyUI) return;
        currentYueyUseLora = yueyUI->getUseLora();
        if (yueyUI->getSelectedLora().isNotEmpty())
            currentYueyLora = yueyUI->getSelectedLora();
        currentYueyLoraStrength = yueyUI->getLoraStrength();
    };
    yueyUI->onSamplingChanged = [this]()
    {
        if (!yueyUI) return;
        currentYueySampling = yueyUI->getSampling();
        currentYueySamplingProfile = yueyUI->getSamplingProfile();
        currentYueyAdvancedOpen = yueyUI->getAdvancedOpen();
    };
    yueyUI->onDice = [this](YueyUI::SubTab tab) { rollYueyDicePrompt(tab); };
    yueyUI->onCreate = [this]() { sendToYuey(); };
    yueyUI->onRemix = [this]() { sendToYuey(); };
    yueyUI->onContinue = [this]() { sendToYuey(); };
    yueyUI->setCurrentSubTab(currentYueySubTab);
    yueyUI->setContinuationMethod(currentYueyContinuationMethod);
    yueyUI->setCreatePrompt(currentYueyCreatePrompt);
    yueyUI->setRemixPrompt(currentYueyRemixPrompt);
    yueyUI->setContinuePrompt(currentYueyContinuePrompt);
    yueyUI->setLyricsText(currentCareyLyrics);
    yueyUI->setCreateInstrumental(currentYueyCreateInstrumental);
    yueyUI->setRemixInstrumental(currentYueyRemixInstrumental);
    yueyUI->setBpm(juce::JUCEApplicationBase::isStandaloneApp()
        ? currentYueyBpm
        : (audioProcessor.getCurrentBPM() > 0.0 ? audioProcessor.getCurrentBPM() : currentYueyBpm));
    yueyUI->setKey(currentYueyKey);
    yueyUI->setMeter(currentYueyMeter);
    yueyUI->setLastSeed(currentYueyLastSeed);
    yueyUI->setSeedState(currentYueyUseSeed, currentYueySeedText);
    yueyUI->setSampling(currentYueySampling, currentYueySamplingProfile);
    yueyUI->setAdvancedOpen(currentYueyAdvancedOpen);
    yueyUI->setCreateLength(currentYueyFixedBars, currentYueyBars);
    yueyUI->setContinueLength(currentYueyContinueFixedBars, currentYueyContinueBars);
    yueyUI->setTranscriptionMode(currentYueyTranscriptionMode);
    yueyUI->setAudioSourceRecording(transformRecording);
    yueyUI->setMidiSourceSelected(currentYueyMidiSelected);
    restoreYueyMidi();
    syncYueyStyleUi();
    updateYueyEnablementSnapshot();

    // ========== FOUNDATION CONTROLS SETUP ==========
    foundationUI = std::make_unique<FoundationUI>();
    addAndMakeVisible(*foundationUI);

    foundationUI->setIsStandalone(juce::JUCEApplicationBase::isStandaloneApp());
    foundationUI->setBpm(juce::JUCEApplicationBase::isStandaloneApp()
        ? currentStandaloneBpm
        : (audioProcessor.getCurrentBPM() > 0.0 ? audioProcessor.getCurrentBPM() : 120.0));
    foundationUI->onBpmChanged = [this](double bpm) { setStandaloneBpm(bpm); };

    foundationUI->onGenerate = [this]() { sendToFoundation(); };
    foundationUI->onRandomize = [this]() { randomizeFoundation(); };

    foundationUI->setGenerateButtonEnabled(false, false);

    // Restore persisted Foundation state from processor
    {
        juce::String savedFoundation = audioProcessor.getFoundationState();
        if (savedFoundation.isNotEmpty())
        {
            DBG("[foundation] Restoring saved state (" + juce::String(savedFoundation.length()) + " chars)");
            foundationUI->restoreState(savedFoundation);
        }
    }

    // The editor-wide standalone tempo is authoritative over the legacy BPM
    // value stored inside Foundation's own state object.
    if (juce::JUCEApplicationBase::isStandaloneApp())
        foundationUI->setBpm(currentStandaloneBpm);

    // ========== REMAINING SETUP (unchanged) ==========

    // Set up the "Check Connection" button
    checkConnectionIcon = IconFactory::createCheckConnectionIcon();
    if (checkConnectionIcon)
        checkConnectionButton.setIcon(checkConnectionIcon->createCopy());
    checkConnectionButton.setButtonStyle(CustomButton::ButtonStyle::Standard);
    checkConnectionButton.setTooltip("check backend connection");
    checkConnectionButton.onClick = [this]() {
        DBG("Manual backend health check requested");
        checkConnectionButton.setEnabled(false);
        audioProcessor.checkBackendHealth();
        if (audioProcessor.getIsUsingLocalhost())
            triggerLocalServiceHealthPoll(true);

        juce::Component::SafePointer<Gary4juceAudioProcessorEditor> safeThis(this);
        juce::Timer::callAfterDelay(6000, [safeThis]() {
            if (safeThis == nullptr)
                return;

            safeThis->checkConnectionButton.setEnabled(true);

            // Show popup if remote backend check failed, but throttle it
            if (!safeThis->audioProcessor.isBackendConnected() && !safeThis->audioProcessor.getIsUsingLocalhost())
            {
                auto currentTime = juce::Time::getCurrentTime();
                auto timeSinceLastPopup = currentTime - safeThis->lastBackendDisconnectionPopupTime;

                // Only show popup if it hasn't been shown in the last 10 minutes
                if (timeSinceLastPopup.inMinutes() >= 10)
                {
                    safeThis->handleBackendDisconnection();
                    safeThis->lastBackendDisconnectionPopupTime = currentTime;
                }
                else
                {
                    // Just show a status message instead of the popup
                    safeThis->showStatusMessage("remote backend not responding", 4000);
                    DBG("Manual check failed but popup throttled (last shown " +
                        juce::String(timeSinceLastPopup.inMinutes()) + " minutes ago)");
                }
            }
        });
    };

    checkUpdatesButton.setButtonText("check updates");
    checkUpdatesButton.setButtonStyle(CustomButton::ButtonStyle::Standard);
    checkUpdatesButton.setTooltip("check GitHub Releases for a newer gary4juce build");
    checkUpdatesButton.onClick = [this]()
    {
        checkForPluginUpdates(true, true);
    };

    licenseButton.setButtonText("about");
    licenseButton.setButtonStyle(CustomButton::ButtonStyle::Standard);
    licenseButton.setTooltip("about gary4juce, source, and license");
    licenseButton.onClick = [this]()
    {
        auto* alertWindow = new juce::AlertWindow(
            "gary4juce source and license",
            "gary4juce " + juce::String(ProjectInfo::versionString)
                + "\n\nCopyright (C) 2025-2026 Kevin Griffing."
                + "\nDeveloped and published by the collabage patch, inc."
                + "\n\nLicensed under the GNU Affero General Public License,"
                  " version 3 only."
                + "\nYou may redistribute and modify gary4juce under that license."
                + "\ngary4juce comes with no warranty."
                + "\n\nUse \"view source\" below for the source code and full license.",
            juce::MessageBoxIconType::InfoIcon,
            this);

        alertWindow->addButton("view source", 1);
        alertWindow->addButton("close", 0);
        trackEditorModalWindow(alertWindow);
        alertWindow->enterModalState(true,
            juce::ModalCallbackFunction::create([alertWindow](int result)
        {
            std::unique_ptr<juce::AlertWindow> cleanup(alertWindow);

            if (result == 1)
            {
                juce::URL("https://github.com/betweentwomidnights/gary4juce")
                    .launchInDefaultBrowser();
            }
        }));
    };

    settingsButton.setButtonStyle(CustomButton::ButtonStyle::Standard);
    settingsButton.setIcon(IconFactory::createSettingsIcon());
    settingsButton.setTooltip("gary settings: layout, storage, stem separator & gary4local host");
    settingsButton.onClick = [this]() { showGarySettingsMenu(); };

    // Backend toggle button setup. The gary4local host is restored first: it clears a
    // health snapshot taken against a different machine before it is restored below.
    restoreLocalHostPreference();
    isUsingLocalhost = audioProcessor.getIsUsingLocalhost(); // Sync with processor
    if (isUsingLocalhost)
        restoreLocalServiceHealthSnapshot();
    backendToggleButton.setButtonText("remote");
    backendToggleButton.onClick = [this]() { toggleBackend(); };
    updateBackendToggleButton(); // Set initial state

    // Set up the "Save Buffer" button
    saveBufferButton.setButtonText("save buffer");
    saveBufferButton.setButtonStyle(CustomButton::ButtonStyle::Standard);
    saveBufferButton.onClick = [this]() { saveRecordingBuffer(); };
    saveBufferButton.setEnabled(false); // Initially disabled

    // Compact input-buffer audition controls. These share the host playback
    // engine with the output player, so only one source can play at a time.
    playIcon = IconFactory::createPlayIcon();
    pauseIcon = IconFactory::createPauseIcon();
    stopIcon = IconFactory::createStopIcon();

    playInputButton.setButtonStyle(CustomButton::ButtonStyle::Standard);
    updateInputPlayButtonIcon();
    playInputButton.setTooltip("play recording buffer");
    playInputButton.onClick = [this]() { playInputAudio(); };
    playInputButton.setEnabled(false);

    if (stopIcon)
        stopInputButton.setIcon(stopIcon->createCopy());
    stopInputButton.setButtonStyle(CustomButton::ButtonStyle::Standard);
    stopInputButton.setTooltip("stop recording buffer playback");
    stopInputButton.onClick = [this]() { stopInputPlayback(); };
    stopInputButton.setEnabled(false);

    // Set up the "Clear Buffer" button
    trashIcon = IconFactory::createTrashIcon();
    if (trashIcon)
        clearBufferButton.setIcon(trashIcon->createCopy());
    clearBufferButton.setButtonStyle(CustomButton::ButtonStyle::Standard);
    clearBufferButton.setTooltip("clear buffer");
    clearBufferButton.onClick = [this]() { clearRecordingBuffer(); };

    addAndMakeVisible(checkConnectionButton);
    addAndMakeVisible(checkUpdatesButton);
    addAndMakeVisible(licenseButton);
    addAndMakeVisible(settingsButton);
    addAndMakeVisible(backendToggleButton);

    initializeGaryDataDirectory();
    restoreSavedBufferIntoRecording();

    // Only show save buffer button in plugin mode (not needed in standalone with drag & drop)
    bool isStandalone = juce::JUCEApplicationBase::isStandaloneApp();
    if (!isStandalone)
    {
        addAndMakeVisible(saveBufferButton);
    }

    addAndMakeVisible(clearBufferButton);
    addAndMakeVisible(playInputButton);
    addAndMakeVisible(stopInputButton);

    // Start timer to update recording status (refresh every 50ms for smooth waveform)
    startTimer(50);

    // Initial status update
    updateRecordingStatus();

    // Kick off initial local service health poll if using localhost
    if (audioProcessor.getIsUsingLocalhost())
        triggerLocalServiceHealthPoll(true);

    // Set up output audio controls
    outputLabel.setText("output", juce::dontSendNotification);
    outputLabel.setFont(juce::FontOptions(16.0f, juce::Font::bold));
    outputLabel.setColour(juce::Label::textColourId, juce::Colours::white);
    outputLabel.setJustificationType(juce::Justification::centred);
    addAndMakeVisible(outputLabel);
#if JUCE_LINUX
    copyDraggedAudioButton.setButtonText("copy");
    copyDraggedAudioButton.setButtonStyle(CustomButton::ButtonStyle::Standard);
    copyDraggedAudioButton.setTooltip("save a copy and reveal it in the file manager for DAWs that cannot accept a plugin drag");
    copyDraggedAudioButton.onClick = [this]() { copyDraggedAudioFileToClipboard(); };
    addAndMakeVisible(copyDraggedAudioButton);
#endif

    // Play output button
    playOutputButton.setButtonStyle(CustomButton::ButtonStyle::Standard);
    updatePlayButtonIcon(); // Set initial icon
    playOutputButton.onClick = [this]() { playOutputAudio(); };
    playOutputButton.setEnabled(false);
    addAndMakeVisible(playOutputButton);

    // Clear output button
    if (trashIcon)
        clearOutputButton.setIcon(trashIcon->createCopy());
    clearOutputButton.setButtonStyle(CustomButton::ButtonStyle::Standard);
    clearOutputButton.setTooltip("clear output");
    clearOutputButton.onClick = [this]() { clearOutputAudio(); };
    clearOutputButton.setEnabled(false); // Initially disabled
    addAndMakeVisible(clearOutputButton);

    // Stop output button  
    if (stopIcon)
        stopOutputButton.setIcon(stopIcon->createCopy());
    stopOutputButton.setButtonStyle(CustomButton::ButtonStyle::Standard);
    stopOutputButton.setTooltip("stop playback");
    stopOutputButton.onClick = [this]() { fullStopOutputPlayback(); };
    stopOutputButton.setEnabled(false); // Initially disabled
    addAndMakeVisible(stopOutputButton);

    // Crop button - simple approach with custom drawing
    cropIcon = IconFactory::createCropIcon();
    
    // Load the logo image for the title
    logoImage = IconFactory::loadLogoImage();
    
    cropButton.setTooltip("crop audio at current playback position");
    cropButton.onClick = [this]() { cropAudioAtCurrentPosition(); };

    yueyMidiButton.setTooltip("drag the midi yuey rendered into your daw");
    yueyMidiButton.onClick = [this]()
    {
        // Releasing the press that started a drag also clicks; that one is not
        // a request for the hint.
        if (std::exchange(yueyMidiDragStarted, false))
            return;
        midiHandleClicked(false);
    };
    installYueyMidiDrag();
    yueyMidiButton.setColour(juce::DrawableButton::backgroundColourId, juce::Colours::transparentBlack);
    yueyMidiButton.setColour(juce::DrawableButton::backgroundOnColourId, juce::Colours::orange.withAlpha(0.3f));
    addChildComponent(yueyMidiButton);  // shown once there is a score

    yueyScoreButton.setTooltip("read and edit the abc score yuey rendered, then render it again");
    yueyScoreButton.onClick = [this]() { openYueyScoreEditor(); };
    yueyScoreButton.setColour(juce::DrawableButton::backgroundColourId, juce::Colours::transparentBlack);
    yueyScoreButton.setColour(juce::DrawableButton::backgroundOnColourId, juce::Colours::orange.withAlpha(0.3f));
    addChildComponent(yueyScoreButton);

    stemsButton.setTooltip("separate this output into stems");
    stemsButton.onClick = [this]() { stemsHandleClicked(false); };
    stemsInputButton.setTooltip("separate the recording buffer into stems");
    stemsInputButton.onClick = [this]() { stemsHandleClicked(true); };
    midiInputButton.onClick = [this]() { midiHandleClicked(true); };
    for (auto* handle : { &stemsButton, &stemsInputButton, &midiInputButton })
    {
        handle->setColour(juce::DrawableButton::backgroundColourId, juce::Colours::transparentBlack);
        handle->setColour(juce::DrawableButton::backgroundOnColourId, juce::Colours::orange.withAlpha(0.3f));
        addChildComponent(*handle);   // shown by its update function once its waveform has audio
    }
    cropButton.setEnabled(false);
    cropButton.setColour(juce::DrawableButton::backgroundColourId, juce::Colours::transparentBlack);
    cropButton.setColour(juce::DrawableButton::backgroundOnColourId, juce::Colours::orange.withAlpha(0.3f));
    addAndMakeVisible(cropButton);

    // Upload button - load audio file into recording buffer
    uploadIcon = IconFactory::createUploadIcon();
    uploadButton.setTooltip("load an audio file into the recording buffer");
    uploadButton.onClick = [this]()
    {
        const auto savedDirectory = juce::File(
            getUpdatePreferences().getValue(kRecordingBufferFileChooserDirectoryKey));
        const auto initialDirectory = savedDirectory.isDirectory()
            ? savedDirectory
            : juce::File::getSpecialLocation(juce::File::userDesktopDirectory);

        uploadFileChooser = std::make_unique<juce::FileChooser>(
            "load audio into recording buffer",
            initialDirectory,
            "*.wav;*.mp3;*.aiff;*.flac;*.ogg;*.m4a",
            true,
            false,
            this);

        const std::weak_ptr<std::atomic<bool>> asyncAlive = editorAsyncAlive;
        auto* editor = this;

        uploadFileChooser->launchAsync(juce::FileBrowserComponent::openMode | juce::FileBrowserComponent::canSelectFiles,
            [asyncAlive, editor](const juce::FileChooser& fc)
            {
                const auto alive = asyncAlive.lock();
                if (alive == nullptr || !alive->load(std::memory_order_acquire))
                    return;

                auto result = fc.getResult();
                if (result.existsAsFile())
                {
                    auto& preferences = editor->getUpdatePreferences();
                    preferences.setValue(kRecordingBufferFileChooserDirectoryKey,
                                         result.getParentDirectory().getFullPathName());
                    preferences.saveIfNeeded();
                    editor->loadAudioFileIntoBuffer(result);
                }
            });
    };
    uploadButton.setColour(juce::DrawableButton::backgroundColourId, juce::Colours::transparentBlack);
    uploadButton.setColour(juce::DrawableButton::backgroundOnColourId, juce::Colours::orange.withAlpha(0.3f));
    addAndMakeVisible(uploadButton);

    // Initialize output file path from the validated global storage location.
    outputAudioFile = getGaryOutputFile();

    // Check if output file already exists and load it
    if (outputAudioFile.exists())
    {
        loadOutputAudioFile();
        // The score sidecar outlives this editor, exactly as the audio does.
        loadYueyScoreFromDisk();
    }

    // Enable drag and drop for this component
    setWantsKeyboardFocus(false); // Don't steal focus during drag operations
    outputLabel.setTooltip("drag generated audio to your DAW timeline");
    setInterceptsMouseClicks(true, true);

    // The final constructor step applies the persisted tab after every child
    // component and help button exists.
    updateTabButtonStates();
    
    // Initialize tooltip window
    tooltipWindow = std::make_unique<juce::TooltipWindow>(this);
    
    // Setup help icons and social media icons
    helpIcon = IconFactory::createHelpIcon();
    discordIcon = IconFactory::createDiscordIcon();
    xIcon = IconFactory::createXIcon();
    
    if (helpIcon)
    {
        // gary help button
        garyHelpButton.setImages(helpIcon.get());
        garyHelpButton.setTooltip("learn more about musicgen");
        garyHelpButton.onClick = [this]() {
            juce::URL("https://github.com/facebookresearch/audiocraft").launchInDefaultBrowser();
        };
        addAndMakeVisible(garyHelpButton);
        
        // jerry help button  
        jerryHelpButton.setImages(helpIcon.get());
        jerryHelpButton.setTooltip("learn more about stable audio open small");
        jerryHelpButton.onClick = [this]() {
            juce::URL("https://huggingface.co/stabilityai/stable-audio-open-small").launchInDefaultBrowser();
        };
        addAndMakeVisible(jerryHelpButton);

        // sa3 help button
        sa3HelpButton.setImages(helpIcon.get());
        sa3HelpButton.setTooltip("learn more about stable audio 3");
        sa3HelpButton.onClick = [this]() {
            juce::URL("https://github.com/stability-ai/stable-audio-3").launchInDefaultBrowser();
        };
        addAndMakeVisible(sa3HelpButton);
        
        // terry help button
        terryHelpButton.setImages(helpIcon.get());
        terryHelpButton.setTooltip("learn more about melodyflow");
        terryHelpButton.onClick = [this]() {
            juce::URL("https://huggingface.co/spaces/facebook/MelodyFlow").launchInDefaultBrowser();
        };
        addAndMakeVisible(terryHelpButton);

        // darius help button
        dariusHelpButton.setImages(helpIcon.get());
        dariusHelpButton.setTooltip("learn more about magenta-realtime");
        dariusHelpButton.onClick = [this]() {
            juce::URL("https://huggingface.co/spaces/thecollabagepatch/magenta-retry").launchInDefaultBrowser();
        };
        addAndMakeVisible(dariusHelpButton);

        yueyHelpButton.setImages(helpIcon.get());
        yueyHelpButton.setTooltip("learn more about yuey.cpp and YuE2");
        yueyHelpButton.onClick = [this]() {
            juce::URL("https://github.com/betweentwomidnights/yuey.cpp").launchInDefaultBrowser();
        };
        addAndMakeVisible(yueyHelpButton);

        aceMusicHelpButton.setImages(helpIcon.get());
        aceMusicHelpButton.setTooltip("learn more about ACE Music");
        aceMusicHelpButton.onClick = [this]() {
            juce::URL("https://acemusic.ai").launchInDefaultBrowser();
        };
        addChildComponent(aceMusicHelpButton);

        // foundation help button
        foundationHelpButton.setImages(helpIcon.get());
        foundationHelpButton.setTooltip("learn more about foundation-1");
        foundationHelpButton.onClick = [this]() {
            juce::URL("https://huggingface.co/RoyalCities/Foundation-1").launchInDefaultBrowser();
        };
        addAndMakeVisible(foundationHelpButton);
    }
    
    // ========== CRITICAL: STATE RESTORATION AFTER COMPONENT CREATION ==========
    
    DBG("=== RESTORING PLUGIN STATE AFTER WINDOW RECREATION ===");
    
    // 1. Restore persistent state from processor
    savedSamples = audioProcessor.getSavedSamples();
    isConnected = audioProcessor.isBackendConnected();
    transformRecording = audioProcessor.getTransformRecording();
    
    DBG("Restored savedSamples: " + juce::String(savedSamples));
    DBG("Restored connection status: " + juce::String(isConnected ? "connected" : "disconnected"));
    
    // 2. Restore output audio state by checking file existence
    if (outputAudioFile.exists())
    {
        loadOutputAudioFile();  // This sets hasOutputAudio = true, and redraws the lanes' backdrop
        loadYueyScoreFromDisk();
        DBG("Output audio file found and loaded: " + outputAudioFile.getFullPathName());
    }
    else
    {
        DBG("No output audio file found");
    }


    
    // 3. CRITICAL: Restore Terry audio source selection
    const bool restoredTransformRecording = audioProcessor.getTransformRecording();
    setTerryAudioSource(restoredTransformRecording);

    // 3. CRITICAL: Restore session ID and validate undo/retry state
    juce::String restoredSessionId = audioProcessor.getCurrentSessionId();
    bool undoAvailable = audioProcessor.getUndoTransformAvailable();
    bool retryAvailable = audioProcessor.getRetryAvailable();  // ADD THIS

    DBG("=== SESSION STATE RESTORATION ===");
    DBG("Restored session ID: '" + restoredSessionId + "'");
    DBG("Session ID length: " + juce::String(restoredSessionId.length()));
    DBG("Undo transform available: " + juce::String(undoAvailable ? "true" : "false"));
    DBG("Retry available: " + juce::String(retryAvailable ? "true" : "false"));  // ADD THIS

    // Validate state consistency - should only have one operation available at a time
    if (undoAvailable && retryAvailable)
    {
        DBG("WARNING: Both undo and retry are available! This shouldn't happen. Prioritizing undo...");
        audioProcessor.setRetryAvailable(false);
        retryAvailable = false;
    }

    if ((undoAvailable || retryAvailable) && restoredSessionId.isEmpty())
    {
        DBG("WARNING: Operation available but session ID is empty! Clearing operation flags...");
        audioProcessor.setUndoTransformAvailable(false);
        audioProcessor.setRetryAvailable(false);
        undoAvailable = false;
        retryAvailable = false;
    }

    if (!undoAvailable && !retryAvailable && !restoredSessionId.isEmpty())
    {
        DBG("INFO: Session ID exists but no operations available. This might be from an initial generation.");
    }

    // 5. Update all button states after restoration
    updateAllGenerationButtonStates();
    updateRetryButtonState();        
    updateContinueButtonState();     
    updateTerryEnablementSnapshot(); 

    juce::Component::SafePointer<Gary4juceAudioProcessorEditor> safeThis(this);

    // 6. Double-check button states after connection stabilizes
    juce::Timer::callAfterDelay(2000, [safeThis]() {
        if (safeThis == nullptr)
            return;

        safeThis->updateRetryButtonState();
        safeThis->updateTerryEnablementSnapshot();
        DBG("Button states updated after connection check");
    });

    DBG("All button states updated after restoration");

    // 5. Set initial tab and visibility. Force a transition even when the
    // default currentTab happens to match the persisted tab.
    currentTab = initialTab == ModelTab::Gary ? ModelTab::Terry : ModelTab::Gary;
    switchToTab(initialTab);

    // Force initial layout now that help icons are created
    resized();

    juce::Timer::callAfterDelay(1500, [safeThis]()
    {
        if (safeThis != nullptr)
            safeThis->maybeAutoCheckForUpdates();
    });

juce::MessageManager::callAsync([safeThis]()
    {
        if (safeThis != nullptr)
            safeThis->audioProcessor.checkBackendHealth();
    });

    persistEditorState();
}

Gary4juceAudioProcessorEditor::GenerationAsyncToken Gary4juceAudioProcessorEditor::beginGenerationAsyncWork() noexcept
{
    juce::ScopedLock lock(generationMetadataLock);
    pendingGenerationMetadata = juce::var();
    return generationAsyncToken.fetch_add(1, std::memory_order_acq_rel) + 1;
}

Gary4juceAudioProcessorEditor::GenerationAsyncToken Gary4juceAudioProcessorEditor::currentGenerationAsyncToken() const noexcept
{
    return generationAsyncToken.load(std::memory_order_acquire);
}

void Gary4juceAudioProcessorEditor::invalidateGenerationAsyncWork() noexcept
{
    generationAsyncToken.fetch_add(1, std::memory_order_acq_rel);
    abandonPollTransfer();
    pollInFlight.store(false, std::memory_order_release);
}

namespace
{
    // Longer than the read loop's own limits, so the watchdog only acts when
    // the loop has lost control rather than racing it.
    constexpr juce::int64 kPollSilenceMs = 25000;
    constexpr juce::int64 kPollMaxMs = 200000;
    // How long a cancelled read gets to come back before polling moves on.
    constexpr juce::int64 kPollAbandonMs = 10000;
}

void Gary4juceAudioProcessorEditor::abandonPollTransfer()
{
    std::shared_ptr<PollTransfer> transfer;
    {
        std::lock_guard<std::mutex> guard(pollTransferLock);
        transfer.swap(currentPollTransfer);
    }
    if (transfer == nullptr)
        return;

    std::shared_ptr<juce::WebInputStream> stream;
    {
        std::lock_guard<std::mutex> guard(transfer->lock);
        stream = transfer->stream;
    }
    transfer->cancelledMs.store(juce::Time::getCurrentTime().toMilliseconds());
    if (stream != nullptr)
        stream->cancel();
}

void Gary4juceAudioProcessorEditor::finishPollTransfer(const std::shared_ptr<PollTransfer>& transfer)
{
    std::lock_guard<std::mutex> guard(pollTransferLock);
    // A poll the watchdog already gave up on is not the current one any more;
    // its late return must not clear the flag of the poll that replaced it.
    if (currentPollTransfer != transfer)
        return;
    currentPollTransfer.reset();
    pollInFlight.store(false, std::memory_order_release);
}

void Gary4juceAudioProcessorEditor::superviseInFlightPoll()
{
    std::shared_ptr<PollTransfer> transfer;
    {
        std::lock_guard<std::mutex> guard(pollTransferLock);
        transfer = currentPollTransfer;
    }
    if (transfer == nullptr)
        return;

    const auto now = juce::Time::getCurrentTime().toMilliseconds();
    const auto cancelled = transfer->cancelledMs.load();
    if (cancelled == 0)
    {
        const bool silent = now - transfer->lastByteMs.load() > kPollSilenceMs;
        const bool tooLong = now - transfer->startedMs.load() > kPollMaxMs;
        if (!silent && !tooLong)
            return;

        DBG(juce::String("Polling: cancelling a read that has ")
            + (silent ? "received nothing for " + juce::String((now - transfer->lastByteMs.load()) / 1000) + "s"
                      : "run for " + juce::String((now - transfer->startedMs.load()) / 1000) + "s"));
        transfer->cancelledMs.store(now);
        std::shared_ptr<juce::WebInputStream> stream;
        {
            std::lock_guard<std::mutex> guard(transfer->lock);
            stream = transfer->stream;
        }
        if (stream != nullptr)
            stream->cancel();
        return;
    }

    // Cancelled, and the thread still has not come back. Stop waiting for it:
    // the result is still unconsumed on the backend, so the next poll asks
    // again on a fresh connection.
    if (now - cancelled > kPollAbandonMs)
    {
        DBG("Polling: abandoning a read that did not return after cancel");
        finishPollTransfer(transfer);
    }
}

bool Gary4juceAudioProcessorEditor::isGenerationAsyncWorkCurrent(GenerationAsyncToken token) const noexcept
{
    return isEditorValid.load(std::memory_order_acquire)
        && generationAsyncToken.load(std::memory_order_acquire) == token;
}

void Gary4juceAudioProcessorEditor::stopAllBackgroundOperations()
{
    DBG("=== STOPPING ALL BACKGROUND OPERATIONS ===");

    // Stop polling and generation immediately
    isPolling = false;
    isGenerating = false;
    continueInProgress = false;

    // Reset progress tracking
    generationProgress = 0;
    lastProgressUpdateTime = 0;
    lastKnownServerProgress = 0;
    hasDetectedStall = false;
    invalidateGenerationAsyncWork();

    // REMOVED: Don't clear session to prevent new requests
    // audioProcessor.clearCurrentSessionId();  // <-- REMOVE THIS LINE!

    // Stop any health checks in processor
    audioProcessor.stopHealthChecks();
    updateCheckInFlight.store(false);
    updatePromptVisible = false;
    clearDeferredUpdatePrompt();

    DBG("Background operations stopped - threads should abort");
    DBG("Session ID preserved: '" + audioProcessor.getCurrentSessionId() + "'");

    setActiveOp(ActiveOp::None);
}

Gary4juceAudioProcessorEditor::~Gary4juceAudioProcessorEditor()
{
    persistEditorState();
    DBG("=== EDITOR DESTROYED (processor state retained) ===");

    // End independently-owned UI before the host tears down this editor so no
    // modal or native chooser can block host shutdown after its parent is gone.
    dismissPluginUpdatePrompt();
    dismissEditorModalWindows();
    closeMidiPanel();
    // Its destructor releases stem playback while the editor and service are still intact.
    stemsPanel.reset();
    uploadFileChooser.reset();
    storageFolderChooser.reset();
    // A download or test still running finishes on its own thread, which holds the service.
    if (stemsService != nullptr)
        stemsService->cancelJob();
    if (dettatoService != nullptr)
        dettatoService->cancelJob();

    isEditorValid.store(false, std::memory_order_release);
    if (editorAsyncAlive != nullptr)
        editorAsyncAlive->store(false, std::memory_order_release);

    // Stop timers before mutating teardown state so no periodic UI work can interleave.
    stopTimer();

    audioProcessor.removeChangeListener(this);

    stopAllBackgroundOperations();
    
    // Ensure tooltip window is cleaned up first
    tooltipWindow.reset();

    // Stop playback through processor (host audio)
    audioProcessor.stopOutputPlayback();
    isOutputPlaybackPending = false;

    DBG("Audio playback safely cleaned up");
}

// ========== TAB SWITCHING IMPLEMENTATION ==========

void Gary4juceAudioProcessorEditor::switchToTab(ModelTab tab)
{
    if (currentTab == tab) return; // Already on this tab

    restoreStemsCoveredControls();
    currentTab = tab;
    updateTabButtonStates();

    // Show/hide appropriate controls
    bool showGary = (tab == ModelTab::Gary);
    bool showJerry = (tab == ModelTab::Jerry);

    if (garyUI)
    {
        garyUI->setVisibleForTab(showGary);

        if (showGary)
            fetchGaryAvailableModels();
    }

    if (jerryUI)
    {
        jerryUI->setVisibleForTab(showJerry && jerrySubTab == JerrySubTab::SAOS);

        if (showJerry && jerrySubTab == JerrySubTab::SAOS)
        {
            fetchJerryAvailableModels();
            maybeFetchJerryPrompts();
        }
    }

    if (sa3UI)
    {
        sa3UI->setRemoteAvailable(isServiceReachable(ServiceType::SA3));
        sa3UI->setVisibleForTab(showJerry && jerrySubTab == JerrySubTab::SA3);
        if (showJerry && jerrySubTab == JerrySubTab::SA3)
        {
            refreshSA3AvailableLoras(true);
            updateSA3EnablementSnapshot();
        }
    }

    // Terry controls visibility
    bool showTerry = (tab == ModelTab::Terry);
    if (terryUI)
        terryUI->setVisibleForTab(showTerry);

    // Carey controls visibility
    const bool showCarey = (tab == ModelTab::Carey);
    showCareySubTab(showCarey);
    if (showCarey && !careyShowsAceMusic && careyUI)
    {
        refreshCareyAvailableLoras(true);
        updateCareyEnablementSnapshot();
    }

    const bool showYuey = (tab == ModelTab::Yuey);
    if (yueyUI)
    {
        yueyUI->setVisibleForTab(showYuey);
        if (showYuey)
        {
            yueyUI->setLyricsText(audioProcessor.getCareyLyrics());
            yueyUI->setAudioSourceRecording(transformRecording);
            if (!juce::JUCEApplicationBase::isStandaloneApp() && audioProcessor.getCurrentBPM() > 0.0)
                yueyUI->setBpm(audioProcessor.getCurrentBPM());
            // Opening the tab is when a style trained since is looked for.
            refreshYueyStyles(true);
            updateYueyEnablementSnapshot();
        }
    }

    // darius controls visibility
    const bool showDarius = (tab == ModelTab::Darius);
    showDariusSubTab(showDarius);

    // Jerry sub-tab buttons visibility (only when Jerry main tab is active)
    jerrySubTabSA3.setVisible(showJerry);
    jerrySubTabSAOS.setVisible(showJerry);
    jerrySubTabFoundation.setVisible(showJerry);

    // Jerry sub-tab components: show the right one
    if (showJerry)
    {
        bool showSA3 = (jerrySubTab == JerrySubTab::SA3);
        bool showSAOS = (jerrySubTab == JerrySubTab::SAOS);
        if (sa3UI) sa3UI->setVisibleForTab(showSA3);
        if (showSA3) refreshSA3AvailableLoras(true);
        if (jerryUI) jerryUI->setVisibleForTab(showSAOS);
        if (foundationUI)
        {
            foundationUI->setVisibleForTab(jerrySubTab == JerrySubTab::Foundation);
            if (jerrySubTab == JerrySubTab::Foundation) updateFoundationEnablementSnapshot();
        }
    }
    else
    {
        // Jerry tab not active — hide both sub-components
        if (sa3UI) sa3UI->setVisibleForTab(false);
        if (foundationUI) foundationUI->setVisibleForTab(false);
    }

    // Help button visibility
    if (helpIcon)
    {
        garyHelpButton.setVisible(showGary);
        sa3HelpButton.setVisible(showJerry && jerrySubTab == JerrySubTab::SA3);
        // Jerry help: show SAOS help when Jerry tab + SAOS sub-tab
        jerryHelpButton.setVisible(showJerry && jerrySubTab == JerrySubTab::SAOS);
        // Foundation help: show when Jerry tab + Foundation sub-tab
        foundationHelpButton.setVisible(showJerry && jerrySubTab == JerrySubTab::Foundation);
        terryHelpButton.setVisible(showTerry);
        dariusHelpButton.setVisible(showDarius);
        yueyHelpButton.setVisible(showYuey);
    }

    DBG("Switched to tab: " + juce::String(showGary ? "Gary" : (showJerry ? "Jerry" : (showCarey ? "Carey" : (showYuey ? "Yuey" : (showTerry ? "Terry" : "darius"))))));

    // Force a complete relayout to position help icons correctly. The automation lanes panel
    // shows only on the SA3 and MRT2 tabs, so this can also resize the editor.
    updateLanePanel();
    repaint();
    persistEditorState();
}

void Gary4juceAudioProcessorEditor::updateTabButtonStates()
{
    // Update tab button appearances using CustomButton styles
    garyTabButton.setButtonStyle(currentTab == ModelTab::Gary ?
        CustomButton::ButtonStyle::Gary : CustomButton::ButtonStyle::Inactive);

    jerryTabButton.setButtonStyle(currentTab == ModelTab::Jerry ?
        CustomButton::ButtonStyle::Jerry : CustomButton::ButtonStyle::Inactive);

    // Carey uses Terry styling when active (same orange theme)
    if (isCareyTabAvailable())
        careyTabButton.setButtonStyle(currentTab == ModelTab::Carey ?
            CustomButton::ButtonStyle::Terry : CustomButton::ButtonStyle::Inactive);
    else
        careyTabButton.setButtonStyle(CustomButton::ButtonStyle::Inactive);

    terryTabButton.setButtonStyle(currentTab == ModelTab::Terry ?
        CustomButton::ButtonStyle::Terry : CustomButton::ButtonStyle::Inactive);

    dariusTabButton.setButtonStyle(currentTab == ModelTab::Darius ?
        CustomButton::ButtonStyle::Darius : CustomButton::ButtonStyle::Inactive);

    yueyTabButton.setButtonStyle(currentTab == ModelTab::Yuey ?
        CustomButton::ButtonStyle::Terry : CustomButton::ButtonStyle::Inactive);

    // Update Jerry sub-tab button states when Jerry is the active tab
    if (currentTab == ModelTab::Jerry)
        updateJerrySubTabStates();
}

void Gary4juceAudioProcessorEditor::updateAllGenerationButtonStates()
{
    updateGaryButtonStates(!isGenerating);
    updateRetryButtonState();

    if (jerryUI)
    {
        const bool jerryOnline = isServiceReachable(ServiceType::Jerry);
        const bool canGenerate = jerryOnline && !currentJerryPrompt.trim().isEmpty();
        const bool canSmartLoop = jerryOnline;
        jerryUI->setButtonsEnabled(canGenerate, canSmartLoop, isGenerating);
    }

    updateTerryEnablementSnapshot();
    updateCareyEnablementSnapshot();
    updateYueyEnablementSnapshot();
    updateFoundationEnablementSnapshot();
    updateSA3EnablementSnapshot();
}

void Gary4juceAudioProcessorEditor::setGaryLastSeed(const juce::String& seed)
{
    const auto trimmed = seed.trim();
    if (trimmed.isEmpty())
        return;

    currentGaryLastSeed = trimmed;
    currentGarySeedText = trimmed;
    if (garyUI)
        garyUI->setLastSeed(trimmed);
}

void Gary4juceAudioProcessorEditor::updateGaryButtonStates(bool resetTexts)
{
#if JUCE_LINUX
    copyDraggedAudioButton.setEnabled(hasOutputAudio && outputAudioFile.existsAsFile()
        && outputAudioFile.getSize() > 0);
#endif

    if (!garyUI)
        return;

    const bool hasAudio = savedSamples > 0;
    const bool continueAvailable = hasOutputAudio;
    const juce::String sessionId = audioProcessor.getCurrentSessionId();
    const bool hasValidSession = !sessionId.isEmpty();
    const bool retryAvailableFlag = audioProcessor.getRetryAvailable();
    const bool retryAvailable = hasValidSession && retryAvailableFlag;

    garyUI->setButtonsEnabled(hasAudio, isServiceReachable(ServiceType::Gary), isGenerating, retryAvailable, continueAvailable);

    if (resetTexts || !isGenerating)
    {
        garyUI->setSendButtonText("send to gary");
        garyUI->setContinueButtonText("continue");
        garyUI->setRetryButtonText("retry");
    }
}


//==============================================================================
// Updated timerCallback() with smooth progress animation:
void Gary4juceAudioProcessorEditor::timerCallback()
{
    if (!isEditorValid.load(std::memory_order_acquire))
        return;

    updateRecordingStatus();

    // Detect a removed external drive without probing it on every 50ms tick.
    if (++storageAvailabilityTimerTicks >= 40)
    {
        storageAvailabilityTimerTicks = 0;
        if (!activeGaryDataDirectory.isDirectory())
            ensureGaryDataDirectoryAvailable(true);
    }

    if (++persistentStateTimerTicks >= 10)
    {
        persistentStateTimerTicks = 0;
        persistEditorState();
    }

    // Whether stems and midi can run changes from the settings panel and with each output; once a second.
    if (++stemsButtonTimerTicks >= 20)
    {
        stemsButtonTimerTicks = 0;
        updateStemsButtonState();
        updateMidiButtonState();
        refreshSavedBufferPreview();
    }

    // Update Jerry BPM display with current DAW BPM (only in plugin mode, not standalone)
    double currentBPM = audioProcessor.getCurrentBPM();
    if (jerryUI && !juce::JUCEApplicationBase::isStandaloneApp())
        jerryUI->setBpm(juce::roundToInt(currentBPM));

    if (sa3UI && !juce::JUCEApplicationBase::isStandaloneApp())
        sa3UI->setBpm(currentBPM);

    if (yueyUI && !juce::JUCEApplicationBase::isStandaloneApp() && currentBPM > 0.0)
    {
        yueyUI->setBpm(currentBPM);
        if (aceMusicUI)
            aceMusicUI->setBpm(currentBPM);
        // setBpm is deliberately silent. Rebuild summaries only when the score's
        // effective tempo changes, including changes while another tab is open.
        const bool midiShown = currentYueyMidiSelected
            || (aceMusicUI && aceMusicUI->getMidiSourceSelected());
        if (midiShown && yueyMidiSummaryBpm != effectiveYueyBpm())
            refreshYueyMidi();
    }

    if (dariusUI)
    {
        dariusUI->setBpm(currentBPM);
        dariusUI->setSavedRecordingAvailable(savedSamples > 0);
        dariusUI->setOutputAudioAvailable(hasOutputAudio);
        dariusUI->setAudioSourceRecording(audioProcessor.getTransformRecording());
    }
    if (dariusMrt3UI)
    {
        const bool hostTempo = !juce::JUCEApplicationBase::isStandaloneApp();
        dariusMrt3UI->setHostTempo(hostTempo ? audioProcessor.getDariusBeatBpm() : 0.0,
                                   hostTempo ? audioProcessor.getDariusBeatsPerBar() : 0);
        dariusMrt3UI->setAudioSourceAvailability(savedSamples > 0, hasOutputAudio);
        dariusMrt3UI->setAudioSourceRecording(audioProcessor.getTransformRecording());
    }
    if (dariusMrt2UI)
    {
        dariusMrt2UI->setHostTempo(currentBPM, audioProcessor.getDariusBeatBpm(), audioProcessor.getDariusBeatsPerBar());
        const double rate = audioProcessor.getCurrentSampleRate();
        dariusMrt2UI->setAudioSources(savedSamples > 0 && rate > 0.0 ? savedSamples / rate : 0.0,
                                      hasOutputAudio ? totalAudioDuration : 0.0);
    }

    // Foundation BPM sync (plugin mode only)
    if (foundationUI && !juce::JUCEApplicationBase::isStandaloneApp() && currentBPM > 0.0)
        foundationUI->setBpm(currentBPM);

    // Track BPM for carey requests
    currentCareyBpm = currentBPM;

    // darius progress polling cadence (every ~250ms)
    if (dariusIsPollingProgress) {
        if (++dariusProgressPollTick >= 5) { // 5 * 50ms = 250ms
            dariusProgressPollTick = 0;
            pollDariusProgress();
        }
    }

    maybeShowDeferredUpdatePrompt();

    // Check playback status every timer tick when playing (every 50ms for smooth cursor)
    if (isPlayingOutput || isOutputPlaybackPending || isPlayingInput || stemPlaybackRunning)
    {
        checkPlaybackStatus();
    }

    // The lanes' range follows the SA3 controls, and their cursor follows output playback.
    if (sa3LanePanelShown())
        updateSA3LaneTimeline();
    if (dariusLanePanelShown())
        updateDariusLaneTimeline();

    // Smooth progress animation for generation (every 50ms for smooth animation)
    if (isGenerating && smoothProgressAnimation)
    {
        updateSmoothProgress();
    }
    else if (isGenerating && isAceMusicOp(getActiveOp())
             && (isCurrentlyQueued || !aceMusicHasProgress))
    {
        repaint();
    }

    // Connection status flash animation (every 20 ticks = ~1 second)
    static int flashCounter = 0;
    const bool flashConnected = audioProcessor.getIsUsingLocalhost()
        ? (localOnlineCount > 0)
        : isConnected;
    if (flashConnected)
    {
        flashCounter++;
        if (flashCounter >= 20) // 20 * 50ms = 1 second flash interval
        {
            flashCounter = 0;
            connectionFlashState = !connectionFlashState;
            repaint(); // Repaint to show flash change
        }
    }

    // Local service health polling (every 3 seconds)
    if (audioProcessor.getIsUsingLocalhost())
    {
        localHealthPollCounter++;
        if (localHealthPollCounter >= 60) // 60 * 50ms = 3 seconds
        {
            localHealthPollCounter = 0;
            triggerLocalServiceHealthPoll(false);
        }
    }
    else
    {
        localHealthPollCounter = 0;
    }

    // Poll backend every 60 timer ticks (every 3 seconds since timer runs every 50ms)
    static int pollCounter = 0;
    if (isPolling)
    {
        pollCounter++;
        if (pollCounter >= 60) // 60 * 50ms = 3 seconds - reasonable backend polling
        {
            pollCounter = 0;
            pollForResults();
        }
    }
}

// New function: Update smooth progress animation between server updates
void Gary4juceAudioProcessorEditor::updateSmoothProgress()
{
    auto currentTime = juce::Time::getCurrentTime().toMilliseconds();
    auto timeSinceUpdate = currentTime - lastProgressUpdateTime;

    // Animate over 3 seconds (time between polls)
    const int animationDuration = 3000; // 3 seconds

    if (timeSinceUpdate < animationDuration && targetProgress > lastKnownProgress)
    {
        // Calculate smooth interpolation progress (0.0 to 1.0)
        float animationProgress = (float)timeSinceUpdate / (float)animationDuration;
        animationProgress = juce::jlimit(0.0f, 1.0f, animationProgress);

        // Apply easing function for smoother animation (ease-out)
        float easedProgress = 1.0f - (1.0f - animationProgress) * (1.0f - animationProgress);

        // Interpolate between last known and target progress
        int interpolatedProgress = lastKnownProgress +
            (int)(easedProgress * (targetProgress - lastKnownProgress));

        generationProgress = juce::jlimit(0, 100, interpolatedProgress);
        repaint(); // Smooth visual update
    }
    else if (timeSinceUpdate >= animationDuration)
    {
        // Animation complete - set to exact target
        generationProgress = targetProgress;
        smoothProgressAnimation = false;
        repaint();
    }
}

void Gary4juceAudioProcessorEditor::updateRecordingStatus()
{
    bool wasRecording = isRecording;
    float wasProgress = recordingProgress;
    int wasSamples = recordedSamples;
    bool wasConnected = isConnected; // Add this to track connection changes

    // Get current status from processor
    isRecording = audioProcessor.isRecording();
    recordingProgress = audioProcessor.getRecordingProgress();
    recordedSamples = audioProcessor.getRecordedSamples();

    // The buffer's playback plays what is saved: what every model will read.
    const bool canAuditionInput = hasSavedRecordingBuffer();
    playInputButton.setEnabled(canAuditionInput);
    stopInputButton.setEnabled(canAuditionInput);

    // A new recording replaces the buffer, even if it happens to end up with
    // the same sample count as the previous take.
    if (isRecording && !wasRecording)
    {
        if (activePlaybackSource == PlaybackSource::Input)
        {
            stopInputPlayback();
            activePlaybackSource = PlaybackSource::None;
        }

        inputPlaybackSnapshotSamples = 0;
        inputPlaybackDuration = 0.0;
        lastDraggedAudioFile = juce::File();
        lastSelectionStartTime = 0.0;
    }

    // Update save button state (only in plugin mode)
    bool isStandalone = juce::JUCEApplicationBase::isStandaloneApp();
    if (!isStandalone)
    {
        saveBufferButton.setEnabled(recordedSamples > 0);
    }

    // ONLY update generation button states when something relevant has changed
    bool needsButtonUpdate = (wasRecording != isRecording) ||
        (wasSamples != recordedSamples) ||
        (wasConnected != isConnected);

    if (needsButtonUpdate) {
        updateAllGenerationButtonStates();
    }

    // Check if status message has expired
    if (hasStatusMessage)
    {
        auto currentTime = juce::Time::getCurrentTime().toMilliseconds();
        if (currentTime - statusMessageTime > statusMessageDuration) // Use custom duration
        {
            hasStatusMessage = false;
            statusMessage = "";
        }
    }

    // Repaint if status changed
    if (wasRecording != isRecording ||
        std::abs(wasProgress - recordingProgress) > 0.01f ||
        wasSamples != recordedSamples)
    {
        repaint();
    }
}

void Gary4juceAudioProcessorEditor::showStatusMessage(const juce::String& message, int durationMs)
{
    statusMessage = stripAnsiAndControlChars(message);
    statusMessageTime = juce::Time::getCurrentTime().toMilliseconds();
    statusMessageDuration = durationMs;  // Store custom duration
    hasStatusMessage = true;
    repaint();
}

void Gary4juceAudioProcessorEditor::drawWaveform(juce::Graphics& g, const juce::Rectangle<int>& area)
{
    // Black background
    g.setColour(juce::Colours::black);
    g.fillRect(area);

    // Draw border
    g.setColour(juce::Colour(0x40, 0x40, 0x40));
    g.drawRect(area, 1);

    // A take that has just started has no samples yet, but its lane and label belong on screen.
    if (recordedSamples <= 0 && !isRecording)
    {
        // Show "waiting" state with different message based on plugin mode
        g.setFont(juce::FontOptions(14.0f));
        g.setColour(juce::Colours::darkgrey);

        bool isStandalone = juce::JUCEApplicationBase::isStandaloneApp();
        if (isStandalone)
        {
            g.drawText("drag an audio file here to use with gary, carey, terry, or darius",
                        area, juce::Justification::centred);
        }
        else
        {
            auto splitArea = area;
            auto topLine = splitArea.removeFromTop(splitArea.getHeight() / 2 - 4);
            g.drawText("press PLAY in DAW to start recording", topLine, juce::Justification::centredBottom);
            splitArea.removeFromTop(8);
            g.setFont(juce::FontOptions(11.0f));
            g.drawText("(or drag an audio file in)", splitArea, juce::Justification::centredTop);
        }
        return;
    }

    // Get the recording buffer and validate it
    const auto& recordingBuffer = audioProcessor.getRecordingBuffer();
    if (recordingBuffer.getNumSamples() <= 0 || recordingBuffer.getNumChannels() <= 0)
        return;

    // Safe calculations with proper bounds checking
    const int waveWidth = juce::jmax(1, area.getWidth() - 2); // Account for border, minimum 1
    const int waveHeight = juce::jmax(1, area.getHeight() - 2);
    const int centerY = area.getCentreY();

    // FIXED: Use actual sample rate from processor instead of hardcoded 44100
    const double currentSampleRate = audioProcessor.getCurrentSampleRate();

    // Time calculations — zoom to fit: show 30s window until content exceeds it, then full buffer
    const double recordedDuration = juce::jmax(0.0, (double)recordedSamples / currentSampleRate);
    const double totalDuration = getInputWaveformDisplayDuration();

    // Pixel calculations with safety checks. A recording shows from its first sample: with a long
    // saved buffer the axis spans minutes, and a pixel can be most of a second.
    const int recordedPixels = recordedSamples > 0
        ? juce::jlimit(1, waveWidth, (int)((recordedDuration / totalDuration) * waveWidth))
        : 0;

    // Safe samples per pixel calculation - avoid division by zero
    const int samplesPerPixel = (recordedPixels > 0) ? juce::jmax(1, recordedSamples / recordedPixels) : 1;

    // The take: solid once it is what myBuffer.wav holds, faded while it is unsaved, which
    // includes while it records. The saved buffer is drawn under an unsaved take.
    const bool takeUnsaved = isRecording || audioProcessor.isRecordingUnsaved();
    const auto takeColour = juce::Colours::red.withAlpha(takeUnsaved ? 0.45f : 1.0f);
    const auto edgeColour = juce::Colours::red.withAlpha(takeUnsaved ? 0.25f : 0.6f);
    const int numSamples = recordingBuffer.getNumSamples();
    const int numChannels = recordingBuffer.getNumChannels();

    for (int x = 0; x < recordedPixels; ++x)
    {
        const int startSample = x * samplesPerPixel;
        const int endSample = juce::jmin(startSample + samplesPerPixel, recordedSamples, numSamples);
        if (endSample <= startSample)
            continue;

        // Min and max of the channel average over this pixel's samples
        float minVal = 0.0f, maxVal = 0.0f;
        for (int sample = startSample; sample < endSample; ++sample)
        {
            float sampleValue = 0.0f;
            for (int ch = 0; ch < numChannels; ++ch)
                sampleValue += recordingBuffer.getSample(ch, sample);
            sampleValue /= (float) numChannels;

            minVal = juce::jmin(minVal, sampleValue);
            maxVal = juce::jmax(maxVal, sampleValue);
        }

        const int minY = juce::jlimit(area.getY(), area.getBottom(), centerY - (int) (minVal * waveHeight * 0.4f));
        const int maxY = juce::jlimit(area.getY(), area.getBottom(), centerY - (int) (maxVal * waveHeight * 0.4f));
        const int drawX = area.getX() + 1 + x;

        g.setColour(takeColour);
        if (maxY != minY)
        {
            g.drawVerticalLine(drawX, (float) maxY, (float) minY);
            // Thicken the line with fainter neighbours
            g.setColour(edgeColour);
            if (x > 0)
                g.drawVerticalLine(drawX - 1, (float) maxY, (float) minY);
            if (x < recordedPixels - 1)
                g.drawVerticalLine(drawX + 1, (float) maxY, (float) minY);
        }
        else
        {
            // Silence: a thicker centre line
            g.fillRect(drawX - 1, centerY - 1, 3, 2);
        }
    }

    // While the take is unsaved, the saved buffer runs along the bottom: what every model and the
    // buffer's own playback use.
    const bool showSavedLane = takeUnsaved && !savedBufferPreview.peaks.empty();
    const auto savedLane = showSavedLane ? getSavedBufferLaneBounds(area) : juce::Rectangle<int>();

    // Add recording indicator if currently recording
    if (isRecording && recordedPixels > 0)
    {
        // Animated recording line at the current position
        g.setColour(juce::Colours::white.withAlpha(0.8f));
        const int recordingX = area.getX() + 1 + recordedPixels;
        if (recordingX >= area.getX() && recordingX <= area.getRight())
        {
            g.drawVerticalLine(recordingX, (float)area.getY(), (float)area.getBottom());

            // Optional: pulsing effect
            auto time = juce::Time::getCurrentTime().toMilliseconds();
            float pulse = (std::sin(time * 0.01f) + 1.0f) * 0.5f; // 0 to 1
            g.setColour(juce::Colours::red.withAlpha(0.3f + pulse * 0.4f));
            g.fillRect(recordingX, area.getY(), 2, area.getHeight());
        }
    }

    if (showSavedLane)
        drawSavedBufferLane(g, area, savedLane, totalDuration);

    // The input player uses the same white cursor treatment as the output
    // player, mapped to the input waveform's current time scale.
    if ((isPlayingInput || isPausedInput) && inputPlaybackDuration > 0.0)
    {
        const double progressPercent = juce::jlimit(0.0, 1.0,
            currentInputPlaybackPosition / totalDuration);
        const int cursorX = area.getX() + 1 + (int)(progressPercent * waveWidth);
        // Playback is of the saved buffer, so its cursor runs on the saved lane when it shows.
        const float cursorTop = showSavedLane ? (float) savedLane.getY() + 1 : (float) area.getY() + 1;
        const float cursorBottom = showSavedLane ? (float) savedLane.getBottom() : (float) area.getBottom() - 1;

        g.setColour(juce::Colours::white.withAlpha(isPlayingInput ? 0.9f : 0.7f));
        g.drawVerticalLine(cursorX, cursorTop, cursorBottom);
        g.setColour(juce::Colours::white.withAlpha(0.3f));
        if (cursorX > area.getX() + 1)
            g.drawVerticalLine(cursorX - 1, cursorTop, cursorBottom);
        if (cursorX < area.getRight() - 1)
            g.drawVerticalLine(cursorX + 1, cursorTop, cursorBottom);
    }

    // An unsaved take says so at the top left.
    if (takeUnsaved)
    {
        const juce::String label = savedBufferPreview.peaks.empty() ? "unsaved - save buffer to use it"
                                                                    : "unsaved - models use the saved buffer below";
        // Measured in the font it is drawn with (the look and feel's), clear of the folder icon.
        g.setFont(juce::FontOptions(11.0f));
        const int textWidth = juce::roundToInt(std::ceil(juce::GlyphArrangement::getStringWidth(g.getCurrentFont(), label)));
        const int labelWidth = juce::jmin(area.getWidth() - 44, textWidth + 12);
        const auto labelArea = juce::Rectangle<int>(area.getX() + 3, area.getY() + 3, labelWidth, 14);
        g.setColour(juce::Colours::black.withAlpha(0.7f));
        g.fillRect(labelArea);
        g.setColour(juce::Colour(0xffef9f27));
        g.drawText(label, labelArea.reduced(5, 0), juce::Justification::centredLeft, true);
    }
    // The same range editor is available in plugin and standalone builds. The saved lane takes
    // the bottom left while it shows; the stems handle has the bottom right.
    if (recordedSamples > 0 && !isRecording && !showSavedLane)
    {
        g.setFont(juce::FontOptions(13.0f));
        g.setColour(juce::Colours::lightgrey.withAlpha(0.8f));
        auto hintArea = juce::Rectangle<int>(area.getX() + 4, area.getBottom() - 15, area.getWidth() - 8, 15);
        g.drawText("double-click to select range", hintArea, juce::Justification::centredLeft);
    }
}

// A compact lane along the bottom of the recording waveform, which stops short of the stems handle.
juce::Rectangle<int> Gary4juceAudioProcessorEditor::getSavedBufferLaneBounds(const juce::Rectangle<int>& area) const
{
    constexpr int laneHeight = 14;
    const int right = area.getRight() - 1 - (stemsInputButton.isVisible() ? 58 : 2);
    return { area.getX() + 1, area.getBottom() - 1 - laneHeight, juce::jmax(0, right - (area.getX() + 1)), laneHeight };
}

// The saved buffer in its lane, scaled to the waveform's own time axis so its length compares with
// the take's at a glance.
void Gary4juceAudioProcessorEditor::drawSavedBufferLane(juce::Graphics& g, const juce::Rectangle<int>& area,
                                                        const juce::Rectangle<int>& lane, double totalDuration)
{
    const auto& peaks = savedBufferPreview.peaks;
    if (peaks.empty() || totalDuration <= 0.0 || lane.isEmpty())
        return;

    g.setColour(juce::Colours::black.withAlpha(0.8f));
    g.fillRect(lane);
    g.setColour(juce::Colour(0x40, 0x40, 0x40));
    g.drawHorizontalLine(lane.getY(), (float) lane.getX(), (float) lane.getRight());

    const int waveWidth = juce::jmax(1, area.getWidth() - 2);
    const double savedSpan = savedBufferPreview.seconds / totalDuration * waveWidth;
    const int pixels = juce::jmin(lane.getWidth(), juce::roundToInt(savedSpan));
    const float centre = (float) lane.getCentreY() + 0.5f;
    const float halfHeight = (lane.getHeight() - 4) * 0.5f;
    g.setColour(juce::Colours::red.withAlpha(0.85f));
    for (int x = 0; x < pixels; ++x)
    {
        const auto column = (size_t) juce::jmin((double) peaks.size() - 1.0,
                                                x * (double) peaks.size() / juce::jmax(1.0, savedSpan));
        const float half = juce::jmax(0.5f, juce::jmin(1.0f, peaks[column]) * halfHeight);
        g.drawVerticalLine(lane.getX() + x, centre - half, centre + half);
    }
}

// Keep the saved lane's waveform in step with myBuffer.wav, reading it again in the background
// whenever the file changes.
void Gary4juceAudioProcessorEditor::refreshSavedBufferPreview()
{
    const auto file = getGaryBufferFile();
    const bool exists = file.existsAsFile();
    const auto modified = exists ? file.getLastModificationTime() : juce::Time();
    const auto size = exists ? file.getSize() : (juce::int64) 0;
    if (file.getFullPathName() == savedBufferPreview.path && modified == savedBufferPreview.modified
        && size == savedBufferPreview.size)
        return;

    if (!exists)
    {
        savedBufferPreview = { file.getFullPathName(), modified, size, 0.0, {} };
        repaint(waveformArea);
        return;
    }
    if (savedBufferPreviewLoading.exchange(true))
        return;

    juce::Component::SafePointer<Gary4juceAudioProcessorEditor> safeThis(this);
    juce::Thread::launch([safeThis, file, modified, size]()
    {
        SavedBufferPreview preview { file.getFullPathName(), modified, size, 0.0, {} };
        juce::AudioFormatManager formats;
        formats.registerBasicFormats();
        if (std::unique_ptr<juce::AudioFormatReader> reader { formats.createReaderFor(file) })
        {
            const juce::int64 length = reader->lengthInSamples;
            if (reader->sampleRate > 0.0 && length > 0)
            {
                constexpr int kColumns = 1024;
                preview.seconds = (double) length / reader->sampleRate;
                preview.peaks.resize(kColumns, 0.0f);
                const juce::int64 perColumn = juce::jmax<juce::int64>(1, length / kColumns);
                const int channels = (int) juce::jmin(reader->numChannels, 2u);
                for (int column = 0; column < kColumns && column * perColumn < length; ++column)
                {
                    juce::Range<float> levels[2];
                    reader->readMaxLevels(column * perColumn, perColumn, levels, channels);
                    for (int ch = 0; ch < channels; ++ch)
                        preview.peaks[(size_t) column] = juce::jmax(preview.peaks[(size_t) column],
                            std::abs(levels[ch].getStart()), std::abs(levels[ch].getEnd()));
                }
            }
        }
        juce::MessageManager::callAsync([safeThis, preview = std::move(preview)]() mutable
        {
            if (safeThis == nullptr)
                return;
            safeThis->savedBufferPreview = std::move(preview);
            safeThis->savedBufferPreviewLoading.store(false);
            safeThis->repaint(safeThis->waveformArea);
        });
    });
}

void Gary4juceAudioProcessorEditor::saveRecordingBuffer()
{
    if (recordedSamples <= 0)
    {
        showStatusMessage("no recording to save - press play in daw first");
        return;
    }

    DBG("Save buffer button clicked with " + juce::String(recordedSamples) + " samples");

    if (!ensureGaryDataDirectoryAvailable())
        return;

    // Always save to the same filename (overwrite each time)
    auto recordingFile = getGaryBufferFile();

    DBG("Saving to: " + recordingFile.getFullPathName());
    if (!audioProcessor.saveRecordingToFile(recordingFile))
    {
        showStatusMessage("could not save input buffer - check storage settings", 7000);
        return;
    }

    // Get the saved samples from processor (source of truth)
    savedSamples = audioProcessor.getSavedSamples();

    // FIXED: Use actual sample rate instead of hardcoded 44100
    const double currentSampleRate = audioProcessor.getCurrentSampleRate();
    double recordedSeconds = (double)recordedSamples / currentSampleRate;
    showStatusMessage(juce::String::formatted("? saved %.1fs to myBuffer.wav", recordedSeconds), 4000);

    // CRITICAL FIX: Explicitly update button states after saving
    // This ensures Terry radio buttons are updated immediately when savedSamples changes
    updateAllGenerationButtonStates();

    // Force waveform redraw to show the solidified state
    repaint();
}

void Gary4juceAudioProcessorEditor::startPollingForResults(const juce::String& sessionId)
{
    audioProcessor.setCurrentSessionId(sessionId);
    isPolling = true;
    isGenerating = true;
    pollInFlight.store(false, std::memory_order_release);
    generationProgress = 0;
    resetStallDetection();
    pollingStartTimeMs = juce::Time::getCurrentTime().toMilliseconds();
    updateAllGenerationButtonStates();
    repaint(); // Start showing progress visualization
    DBG("Started polling for session: " + sessionId);
}

void Gary4juceAudioProcessorEditor::stopPolling()
{
    isPolling = false;
    invalidateGenerationAsyncWork();
    
    DBG("Stopped polling - ongoing requests should abort");
}

void Gary4juceAudioProcessorEditor::pollForResults()
{
    const juce::String sessionId = audioProcessor.getCurrentSessionId();
    if (!isPolling || sessionId.isEmpty())
        return;

    // If we�re in warmup, keep the stall detector quiet.
    // (We still want the stall detector for real backend drops.)
    if (withinWarmup)
        lastProgressUpdateTime = juce::Time::getCurrentTime().toMilliseconds();

    // Don�t start another poll while one is in flight, but do keep an eye on
    // it: this guard is also what used to hide a read that never came back.
    if (pollInFlight.exchange(true))
    {
        superviseInFlightPoll();
        return;
    }

    // Optional: if you have a very fast poll timer, add a micro-backoff while warming
    const bool softBackoff = withinWarmup || isCurrentlyQueued;
    if (softBackoff)
        juce::Thread::sleep(60); // tiny spacing to avoid hammering during cold start

    // Only trip �stall� when not warming up
    if (!withinWarmup && checkForGenerationStall())
    {
        pollInFlight.store(false, std::memory_order_release);
        handleGenerationStall();
        return;
    }

    const auto generationToken = currentGenerationAsyncToken();
    const auto activeOperation = getActiveOp();
    const bool warmupSnapshot = withinWarmup;
    const bool queuedSnapshot = isCurrentlyQueued;
    const bool generatingSnapshot = isGenerating;
    const int connectionTimeoutMs = warmupSnapshot ? 4000 : 8000;
    const juce::URL pollUrl = [&]() {
        if (activeOperation == ActiveOp::SA3Generate
            || activeOperation == ActiveOp::SA3Transform
            || activeOperation == ActiveOp::SA3Continue)
            return juce::URL(getServiceUrl(ServiceType::SA3, "/poll_status/" + sessionId));
        if (activeOperation == ActiveOp::FoundationGenerate)
            return juce::URL(getServiceUrl(ServiceType::Foundation, "/poll_status/" + sessionId));
        if (activeOperation == ActiveOp::CareyGenerate)
            return juce::URL(getServiceUrl(ServiceType::Carey, "/poll_status/" + sessionId));
        if (isAceMusicOp(activeOperation))
            return juce::URL(getServiceUrl(ServiceType::AceMusic, "/poll_status/" + sessionId));
        if (activeOperation == ActiveOp::YueyGenerate
            || activeOperation == ActiveOp::YueyRemix
            || activeOperation == ActiveOp::YueyContinue
            || activeOperation == ActiveOp::YueyScoreTranscribe
            || activeOperation == ActiveOp::YueyRemixTranscribe)
            return juce::URL(getServiceUrl(ServiceType::Yuey, "/poll_status/" + sessionId));
        if (activeOperation == ActiveOp::TerryTransform)
            return juce::URL(getServiceUrl(ServiceType::Terry, "/api/juce/poll_status/" + sessionId));
        return juce::URL(getServiceUrl(ServiceType::Gary, "/api/juce/poll_status/" + sessionId));
    }();
    juce::Component::SafePointer<Gary4juceAudioProcessorEditor> safeThis(this);

    auto transfer = std::make_shared<PollTransfer>();
    {
        const auto nowMs = juce::Time::getCurrentTime().toMilliseconds();
        transfer->startedMs.store(nowMs);
        transfer->lastByteMs.store(nowMs);
        std::lock_guard<std::mutex> guard(pollTransferLock);
        currentPollTransfer = transfer;
    }

    juce::Thread::launch([safeThis, transfer, generationToken, sessionId, pollUrl, connectionTimeoutMs, warmupSnapshot, queuedSnapshot, generatingSnapshot]()
        {
            auto clearInFlight = [safeThis, transfer]()
                {
                    if (safeThis != nullptr)
                        safeThis->finishPollTransfer(transfer);
                };

            if (safeThis == nullptr || !safeThis->isGenerationAsyncWorkCurrent(generationToken) || sessionId.isEmpty())
            {
                clearInFlight();
                DBG("Polling aborted - no longer active");
                return;
            }

            try
            {
                // Opened by hand rather than through ServiceRequests::open so the watchdog
                // can reach the stream and cancel it; the headers still come from there.
                auto open = [&]() -> std::shared_ptr<juce::WebInputStream>
                    {
                        auto web = std::make_shared<juce::WebInputStream>(pollUrl, false);
                        web->withExtraHeaders(ServiceRequests::headersFor(pollUrl.toString(false),
                                "Accept: application/json\r\nContent-Type: application/json"))
                            .withConnectionTimeout(connectionTimeoutMs)
                            .withNumRedirectsToFollow(3);
                        {
                            std::lock_guard<std::mutex> guard(transfer->lock);
                            transfer->stream = web;
                        }
                        if (transfer->cancelledMs.load() != 0 || !web->connect(nullptr) || web->isError())
                            return nullptr;
                        return web;
                    };

                // Attempt #1
                auto stream = open();

                // If we didn�t get a stream while warming, quick retry once
                if (stream == nullptr && transfer->cancelledMs.load() == 0
                    && (warmupSnapshot || queuedSnapshot || generatingSnapshot))
                {
                    DBG("Polling: null stream during warmup/active; quick retry");
                    stream = open();
                }

                if (stream != nullptr)
                {
                    // Read with deadlines rather than readEntireStreamAsString, which
                    // blocks for as long as the socket stays open. withConnectionTimeoutMs
                    // only covers getting connected; once bytes start flowing there is no
                    // bound, so a wifi drop part way through a large completed response
                    // parks this thread forever. pollInFlight then stays true, every later
                    // tick returns at the guard above without reaching the stall detector,
                    // and the UI sits on its last progress reading with the result still
                    // waiting unconsumed on the backend. A yuey song is tens of megabytes,
                    // which is why this surfaced here first.
                    juce::MemoryOutputStream received;
                    const auto startedMs = juce::Time::getCurrentTime().toMilliseconds();
                    auto lastByteMs = startedMs;
                    bool complete = false;
                    {
                        juce::HeapBlock<char> chunk(65536);
                        for (;;)
                        {
                            if (transfer->cancelledMs.load() != 0) break;
                            if (stream->isExhausted()) { complete = true; break; }
                            const int got = stream->read(chunk, 65536);
                            const auto nowMs = juce::Time::getCurrentTime().toMilliseconds();
                            if (got > 0)
                            {
                                received.write(chunk, (size_t) got);
                                lastByteMs = nowMs;
                                transfer->lastByteMs.store(nowMs);
                            }
                            else if (stream->isExhausted())
                            {
                                complete = true;
                                break;
                            }
                            // Nothing arriving for this long means the far end is gone,
                            // whatever the socket still believes.
                            if (nowMs - lastByteMs > 20000) break;
                            // And a transfer that has run this long is not going to finish.
                            if (nowMs - startedMs > 180000) break;
                            if (safeThis == nullptr) break;
                        }
                    }

                    // JUCE's Windows stream reports itself exhausted whenever a read
                    // returns nothing, which a receive timeout or a dropped
                    // connection also does. The server states the body's length,
                    // so a short one is a failed transfer, not a response.
                    const auto expected = stream->getTotalLength();
                    if (complete && expected >= 0 && (juce::int64) received.getDataSize() < expected)
                        complete = false;
                    if (transfer->cancelledMs.load() != 0)
                        complete = false;

                    if (!complete)
                    {
                        // Not a failure: the job is still sitting on the backend
                        // unconsumed, so the next tick asks again. Failing here would
                        // throw away a render that actually succeeded.
                        DBG("Polling: incomplete read after "
                            + juce::String(received.getDataSize()) + " bytes; will retry");
                        clearInFlight();
                        return;
                    }

                    const auto responseText = received.toString();

                    if (safeThis != nullptr)
                        safeThis->lastGoodPollMs = juce::Time::getCurrentTime().toMilliseconds();

                    clearInFlight();

                    juce::MessageManager::callAsync([safeThis, generationToken, responseText]()
                        {
                            if (safeThis == nullptr || !safeThis->isGenerationAsyncWorkCurrent(generationToken) || !safeThis->isPolling)
                            {
                                DBG("Polling callback aborted");
                                return;
                            }

                            safeThis->handlePollingResponse(responseText);
                        });
                    return;
                }

                // No stream: consider whether this is a transient warmup hiccup
                clearInFlight();

                const bool treatAsTransient = warmupSnapshot || queuedSnapshot;

                if (treatAsTransient)
                {
                    // Keep UI alive; don�t escalate to failure.
                    juce::MessageManager::callAsync([safeThis, generationToken]()
                        {
                            if (safeThis == nullptr || !safeThis->isGenerationAsyncWorkCurrent(generationToken) || !safeThis->isPolling)
                                return;

                            // keep user informed but gentle
                            safeThis->showStatusMessage("warming up... (network jitter)", 2500);
                            // also reset stall timer so we don�t trip
                            safeThis->lastProgressUpdateTime = juce::Time::getCurrentTime().toMilliseconds();
                        });
                    return;
                }

                // Not warming/queued and no stream: do your existing health check path
                DBG("Polling failed - checking backend health (no stream; status unknown)");
                juce::MessageManager::callAsync([safeThis, generationToken]()
                    {
                        if (safeThis == nullptr || !safeThis->isGenerationAsyncWorkCurrent(generationToken) || !safeThis->isPolling)
                        {
                            DBG("Polling health check callback aborted");
                            return;
                        }

                        safeThis->audioProcessor.checkBackendHealth();

                        juce::Timer::callAfterDelay(6000, [safeThis, generationToken]()
                            {
                                if (safeThis == nullptr || !safeThis->isGenerationAsyncWorkCurrent(generationToken) || !safeThis->isPolling)
                                    return;

                                if (!safeThis->audioProcessor.isBackendConnected())
                                    safeThis->handleBackendDisconnection();
                                else
                                    safeThis->handleGenerationFailure("polling failed - try again");
                            });
                    });
            }
            catch (const std::exception& e)
            {
                clearInFlight();
                DBG("Polling exception: " + juce::String(e.what()));

                // During warmup, treat as transient
                if (warmupSnapshot || queuedSnapshot)
                {
                    juce::MessageManager::callAsync([safeThis, generationToken]()
                        {
                            if (safeThis == nullptr || !safeThis->isGenerationAsyncWorkCurrent(generationToken) || !safeThis->isPolling)
                                return;

                            safeThis->showStatusMessage("warming up... (transient)", 2500);
                            safeThis->lastProgressUpdateTime = juce::Time::getCurrentTime().toMilliseconds();
                        });
                    return;
                }

                juce::MessageManager::callAsync([safeThis, generationToken]() {
                    if (safeThis == nullptr || !safeThis->isGenerationAsyncWorkCurrent(generationToken) || !safeThis->isPolling)
                        return;

                    safeThis->handleGenerationFailure("network error during generation");
                    });
            }
            catch (...)
            {
                clearInFlight();
                DBG("Unknown polling exception");

                if (warmupSnapshot || queuedSnapshot)
                {
                    juce::MessageManager::callAsync([safeThis, generationToken]()
                        {
                            if (safeThis == nullptr || !safeThis->isGenerationAsyncWorkCurrent(generationToken) || !safeThis->isPolling)
                                return;

                            safeThis->showStatusMessage("warming up... (transient)", 2500);
                            safeThis->lastProgressUpdateTime = juce::Time::getCurrentTime().toMilliseconds();
                        });
                    return;
                }

                juce::MessageManager::callAsync([safeThis, generationToken]() {
                    if (safeThis == nullptr || !safeThis->isGenerationAsyncWorkCurrent(generationToken) || !safeThis->isPolling)
                        return;

                    safeThis->handleGenerationFailure("network error during generation");
                    });
            }
        });
}


void Gary4juceAudioProcessorEditor::handlePollingResponse(const juce::String& responseText)
{
    const auto applyTerminalFailureRetryPolicy = [this]()
    {
        const auto op = getActiveOp();
        const bool keepGaryRetry = op == ActiveOp::GaryContinue || op == ActiveOp::GaryRetry;

        audioProcessor.setRetryAvailable(keepGaryRetry);
        if (!keepGaryRetry)
            audioProcessor.clearCurrentSessionId();
    };

    if (responseText.isEmpty())
    {
        DBG("Empty polling response - backend likely down");
        audioProcessor.checkBackendHealth();
        applyTerminalFailureRetryPolicy();
        handleGenerationFailure("polling failed - empty response from backend");
        return;
    }

    try
    {
        auto responseVar = juce::JSON::parse(responseText);
        if (auto* responseObj = responseVar.getDynamicObject())
        {
            bool success = responseObj->getProperty("success");
            if (!success)
            {
                // --- WARMUP HANDLING (model download / cold start) ---
                // Some backends return success:false with a descriptive error while the model weights
                // are being downloaded/loaded on first use. Treat those as a non-fatal "warmup" state.
                {
                    juce::String errorMsg = responseObj->getProperty("error").toString().toLowerCase();
                    const bool looksLikeWarmup =
                        errorMsg.contains("download") ||
                        errorMsg.contains("downloading") ||
                        errorMsg.contains("loading model") ||
                        errorMsg.contains("loading weights") ||
                        errorMsg.contains("warmup") ||
                        errorMsg.contains("warming") ||
                        errorMsg.contains("huggingface") ||
                        errorMsg.contains("initializing");
                    if (looksLikeWarmup)
                    {
                        // Mark and keep polling without treating this as a failure
                        withinWarmup = true;
                        lastProgressUpdateTime = juce::Time::getCurrentTime().toMilliseconds(); // prevent stall detector
                        isCurrentlyQueued = true; // keep UI in "busy" state

                        // Short, friendly status � we avoid failing the run
                        showStatusMessage("warming up (downloading model)...", 4000);
                        DBG("Polling: backend in warmup/cold-start: " + errorMsg);

                        // Do NOT stopPolling(); just return so the timer continues polling.
                        return;
                    }
                }
                // --- END WARMUP HANDLING ---

                DBG("Polling error: " + responseObj->getProperty("error").toString());
                const juce::String error = responseObj->getProperty("error").toString().trim();
                applyTerminalFailureRetryPolicy();
                // The backend keeps a finished job for a few minutes. When every
                // attempt to collect it failed for that long, the job is simply
                // gone, and "processing failed" would blame the render.
                if (error.containsIgnoreCase("unknown session"))
                {
                    handleGenerationFailure("the result expired before it could be downloaded - "
                                            "check the connection and try again");
                    return;
                }
                handleGenerationFailure(error.isNotEmpty() ? "processing failed: " + error
                                                           : "processing failed");
                return;
            }

            // Check if still in progress
            bool generationInProgress = responseObj->getProperty("generation_in_progress");
            bool transformInProgress = responseObj->getProperty("transform_in_progress");

            // Musicgen's seed rides under its own key: plain "seed" on a poll is
            // the last terry transform's, and both can share one session.
            if (responseObj->hasProperty("generation_seed"))
                setGaryLastSeed(responseObj->getProperty("generation_seed").toString());

            if (generationInProgress || transformInProgress)
            {
                // If we were previously in warmup, keep UI responsive and prevent stall
                if (withinWarmup)
                {
                    // Heuristics to exit warmup: any server progress > 0, or a status past warming
                    int warmProgressCheck = responseObj->getProperty("progress");
                    juce::String warmQueueStatus;
                    juce::String warmQueueMessage;
                    if (auto* warmQueueObj = responseObj->getProperty("queue_status").getDynamicObject())
                    {
                        warmQueueStatus = warmQueueObj->getProperty("status").toString();
                        warmQueueMessage = warmQueueObj->getProperty("message").toString();
                    }

                    // Any progress, or any backend status that is no longer "warming", means the
                    // model is loaded and the run proper has started.
                    if (warmProgressCheck > 0
                        || (warmQueueStatus.isNotEmpty() && warmQueueStatus != "warming"))
                    {
                        DBG("Exiting warmup state (progress or non-warming status observed)");
                        withinWarmup = false;
                    }
                    else
                    {
                        // Stay in warmup: keep resetting the stall timer and show a gentle status
                        lastProgressUpdateTime = juce::Time::getCurrentTime().toMilliseconds();
                        showStatusMessage(warmQueueMessage.isNotEmpty() ? warmQueueMessage : "warming up...", 3000);
                        // Don't early-return: allow the rest of the block to parse queue info etc.
                    }
                }

                // Get real progress from server
                int serverProgress = responseObj->getProperty("progress");
                serverProgress = juce::jlimit(0, 100, serverProgress);
                const bool aceMusic = isAceMusicOp(getActiveOp());
                if (aceMusic)
                    aceMusicHasProgress = serverProgress > 0;

                // NEW: Check for queue status information (from enhanced /task_notification)
                bool hasValidQueueStatus = false;
                bool isQueuedForProcessing = false;
                juce::String queueMessage;
                juce::String queueStatus;

                if (auto* queueStatusObj = responseObj->getProperty("queue_status").getDynamicObject())
                {
                    queueStatus = queueStatusObj->getProperty("status").toString();
                    queueMessage = queueStatusObj->getProperty("message").toString();
                    hasValidQueueStatus = !queueStatus.isEmpty();
                    isQueuedForProcessing = (queueStatus == "queued");

                    // A cold start reports "warming" over a perfectly healthy 200 with no error
                    // field, so this is the only place we learn a model is still downloading.
                    // Without it a multi-GB hub download reads as an ordinary stalled generation.
                    if (queueStatus == "warming")
                        withinWarmup = true;

                    DBG("Queue status found - Status: " + queueStatus + ", Message: " + queueMessage);
                }

                // Older ACE Music servers report session status without queue metadata or percentages.
                if (!hasValidQueueStatus && aceMusic)
                {
                    const auto status = responseObj->getProperty("status").toString();
                    hasValidQueueStatus = status == "queued" || status == "running";
                    isQueuedForProcessing = status == "queued";
                }

                // Update stall detection tracking
                auto currentTime = juce::Time::getCurrentTime().toMilliseconds();

                // ENHANCED: Reset stall detection on progress changes OR valid queue status
                if (serverProgress > lastKnownServerProgress || hasValidQueueStatus)
                {
                    lastProgressUpdateTime = currentTime;
                    if (serverProgress > lastKnownServerProgress)
                        lastKnownServerProgress = serverProgress;
                    hasDetectedStall = false;

                    DBG("Stall detection reset - Progress: " + juce::String(serverProgress) +
                        "%, Valid queue status: " + juce::String(hasValidQueueStatus ? "yes" : "no"));
                }

                // Set up smooth animation to new target (only if not queued)
                if (!isQueuedForProcessing)
                {
                    lastKnownProgress = generationProgress;  // Where we are now (visually)
                    targetProgress = serverProgress;         // Where server says we should be
                    smoothProgressAnimation = !aceMusic || aceMusicHasProgress;
                }

                // Update isCurrentlyQueued state
                isCurrentlyQueued = isQueuedForProcessing;

                // ENHANCED: Show appropriate status messages based on queue state
                if (isQueuedForProcessing && hasValidQueueStatus)
                {
                    // Parse queue status data for concise message
                    if (auto* queueStatusObj = responseObj->getProperty("queue_status").getDynamicObject())
                    {
                        int position = (int)queueStatusObj->getProperty("position");
                        juce::String estimatedTime = queueStatusObj->getProperty("estimated_time").toString();
                        int estimatedSeconds = (int)queueStatusObj->getProperty("estimated_seconds");

                        // Create concise queue message
                        juce::String conciseMessage;

                        if (position > 0)
                        {
                            // Format: "busy rn - pos 2 - wait ~45s"
                            juce::String shortTime;
                            if (estimatedSeconds < 60)
                                shortTime = juce::String(estimatedSeconds) + "s";
                            else
                                shortTime = juce::String(estimatedSeconds / 60) + "m";

                            conciseMessage = "busy rn - queued -...position # " + juce::String(position) + " - wait ~" + shortTime;
                        }
                        else
                        {
                            // Position 0 or unknown - just show that we're queued
                            conciseMessage = "queued - starting soon...";
                        }

                        showStatusMessage(conciseMessage, 5000);
                        DBG("Displaying concise queue message: " + conciseMessage);
                        DBG("Full queue details - Position: " + juce::String(position) +
                            ", Estimated time: " + estimatedTime);
                    }
                    else
                    {
                        // Fallback if queue data is missing
                        showStatusMessage("queued for processing...", 5000);
                    }
                }
                else if (queueStatus == "warming")
                {
                    // Backend already wrote a useful line ("loading <model> (first run / hub
                    // download)") - show it instead of a generic progress message.
                    showStatusMessage(queueMessage.isNotEmpty()
                        ? queueMessage
                        : "warming up (loading model)...", 5000);
                    DBG("Warming: " + queueMessage);
                }
                else if (aceMusic)
                {
                    showStatusMessage(currentOperationVerb()
                        + (aceMusicHasProgress ? ": " + juce::String(serverProgress) + "%" : juce::String("...")), 5000);
                    repaint();
                }
                else if (serverProgress > 0 || queueStatus == "ready")
                {
                    juce::String verb = currentOperationVerb();
                    if (verb == "processing")
                        verb = transformInProgress ? "transforming" : "cooking";

                    showStatusMessage(verb + ": " + juce::String(serverProgress) + "%", 5000);
                    DBG("Progress (" + verb + "): " + juce::String(serverProgress) + "%, animating from " +
                        juce::String(lastKnownProgress));
                }
                else
                {
                    // Fallback message when we have no specific queue info but task is in progress
                    if (getActiveOp() == ActiveOp::TerryTransform
                        || getActiveOp() == ActiveOp::SA3Transform
                        || transformInProgress)
                        showStatusMessage("processing transform...", 5000);
                    else if (getActiveOp() == ActiveOp::SA3Continue)
                        showStatusMessage("processing continuation...", 5000);
                    else if (getActiveOp() == ActiveOp::YueyContinue)
                        showStatusMessage("transcribing and rendering continuation...", 5000);
                    else
                        showStatusMessage("processing audio...", 5000);
                }

                return;
            }

            // COMPLETED - Check what TYPE of completion this is FIRST
            auto audioData = responseObj->getProperty("audio_data").toString();
            auto status = responseObj->getProperty("status").toString();
            const auto activeOperation = getActiveOp();
            const bool isSA3TransformOp = activeOperation == ActiveOp::SA3Transform;
            const bool isSA3ContinueOp = activeOperation == ActiveOp::SA3Continue;
            const bool isTerryTransformOp = activeOperation == ActiveOp::TerryTransform
                || (transformInProgress && !isSA3TransformOp && !isSA3ContinueOp);
            const bool isTransformOp = isTerryTransformOp || isSA3TransformOp;
            const bool isYueyOp = activeOperation == ActiveOp::YueyGenerate
                || activeOperation == ActiveOp::YueyRemix
                || activeOperation == ActiveOp::YueyContinue;

            if ((activeOperation == ActiveOp::YueyScoreTranscribe || activeOperation == ActiveOp::YueyRemixTranscribe)
                && status == "completed")
            {
                const auto abc = responseObj->getProperty("abc").toString();
                stopPolling();
                isCurrentlyQueued = false;
                audioProcessor.clearCurrentSessionId();
                if (activeOperation == ActiveOp::YueyRemixTranscribe)
                    remixYueyFromTranscription(abc);
                else
                    continueYueyFromTranscription(abc);
                return;
            }

            if ((activeOperation == ActiveOp::AceMusicScoreTranscribe || activeOperation == ActiveOp::AceMusicRemixTranscribe)
                && status == "completed")
            {
                const auto abc = responseObj->getProperty("abc").toString();
                stopPolling();
                isCurrentlyQueued = false;
                audioProcessor.clearCurrentSessionId();
                renderAceMusicScore(abc, activeOperation == ActiveOp::AceMusicScoreTranscribe);
                return;
            }

            withinWarmup = false; // completed/terminal statuses should clear warmup

            DBG("=== POLLING RESPONSE ANALYSIS ===");
            DBG("Status: " + status);
            DBG("Audio data length: " + juce::String(audioData.length()));
            DBG("Audio data empty: " + juce::String(audioData.isEmpty() ? "YES" : "NO"));
            DBG("Full response: " + responseText.substring(0, 500) + "...");

            // Reset queue state when task completes
            isCurrentlyQueued = false;

            if (audioData.isNotEmpty() && status == "completed")
            {
                DBG("=== LEGITIMATE COMPLETION DETECTED ===");
                stopPolling();
                isGenerating = false;

                // DIFFERENTIATE: Check if we're completing a transform vs generation
                if (isTerryTransformOp)
                {
                    // TRANSFORM COMPLETION - Keep session ID for undo
                    if (terryUI)
                        terryUI->setTransformButtonText("transform with terry");
                    showStatusMessage("transform complete!", 3000);
                    saveGeneratedAudio(audioData, responseVar);
                    DBG("Successfully received transformed audio: " + juce::String(audioData.length()) + " chars");

                    // Enable undo button now that transform is complete
                    audioProcessor.setUndoTransformAvailable(true); // ADD THIS
                    audioProcessor.setRetryAvailable(false);
                    // DON'T clear currentSessionId - we need it for undo!

                    updateTerryEnablementSnapshot();

                }
                else
                {
                    // GENERATION COMPLETION (Gary/Jerry) or SA3 mode completion
                    const auto meta = responseObj->getProperty("meta");
                    const auto* renderMeta = meta.getDynamicObject();
                    const bool aceMusicLengthLimit = renderMeta != nullptr
                        && static_cast<double>(renderMeta->getProperty("max_duration"))
                            > static_cast<double>(renderMeta->getProperty("target_duration"))
                        && renderMeta->getProperty("finish_reason").toString() == "duration_limit";
                    const bool isAceMusic = isAceMusicOp(activeOperation);
                    showStatusMessage(isAceMusic
                                      ? (aceMusicLengthLimit ? "ACE Music reached the length limit"
                                         : activeOperation == ActiveOp::AceMusicContinue ? "ACE Music continuation complete!"
                                         : activeOperation == ActiveOp::AceMusicRemix ? "ACE Music remix complete!"
                                                                                      : "ACE Music song complete!")
                                      : isYueyOp ? (activeOperation == ActiveOp::YueyContinue
                                                    ? "yuey continuation complete!"
                                                    : activeOperation == ActiveOp::YueyRemix
                                                        ? "yuey remix complete!" : "yuey song complete!")
                                      : isSA3ContinueOp ? "sa3 continuation complete!"
                                      : isSA3TransformOp ? "sa3 transform complete!"
                                      : "audio generation complete!", 3000);
                    audioProcessor.setUndoTransformAvailable(false);
                    audioProcessor.setRetryAvailable(true);
                    const bool savedOutput = saveGeneratedAudio(audioData, responseVar);
                    if (isAceMusic && savedOutput)
                    {
                        attachYueyScore(responseObj,
                            activeOperation == ActiveOp::AceMusicRemix ? "remix"
                            : activeOperation == ActiveOp::AceMusicContinue ? "continue"
                            : "generate", true);
                        applyAceMusicPlanMetadata(responseObj->getProperty("abc").toString());
                        recordYueyLastSeed(responseObj, true);
                        persistEditorState();
                    }
                    if (isYueyOp && savedOutput)
                    {
                        reportYueyWarnings(responseObj);
                        attachYueyScore(responseObj,
                            activeOperation == ActiveOp::YueyRemix ? "remix"
                            : activeOperation == ActiveOp::YueyContinue ? "continue"
                            : "generate");
                        applyYueyPlanMetadata(responseObj->getProperty("abc").toString());
                        recordYueyLastSeed(responseObj);
                    }
                    DBG(juce::String(isSA3TransformOp ? "Successfully received SA3 transformed audio: "
                                                       : isSA3ContinueOp ? "Successfully received SA3 continuation audio: "
                                                       : "Successfully received generated audio: ")
                        + juce::String(audioData.length()) + " chars");

                    // Check if this was a continue operation using our flag
                    if (continueInProgress)
                    {
                        // This was a continue operation - keep session ID and enable retry
                        continueInProgress = false;  // Reset the flag
                        if (garyUI)
                            garyUI->setRetryButtonText("retry");  // Reset retry button text
                        updateRetryButtonState();
                        DBG("Continue operation completed - retry button enabled");
                    }
                    else if (isSA3TransformOp)
                    {
                        audioProcessor.setRetryAvailable(false);
                        audioProcessor.clearCurrentSessionId();
                        updateRetryButtonState();
                        DBG("SA3 transform completed - retry disabled");
                    }
                    else if (isSA3ContinueOp)
                    {
                        audioProcessor.setRetryAvailable(false);
                        audioProcessor.clearCurrentSessionId();
                        updateRetryButtonState();
                        DBG("SA3 continuation completed - retry disabled");
                    }
                    else
                    {
                        // This was initial generation - clear session ID, disable retry
                        audioProcessor.setUndoTransformAvailable(false);
                        audioProcessor.setRetryAvailable(false);
                        audioProcessor.clearCurrentSessionId();
                        updateRetryButtonState();
                        DBG("Initial generation completed - retry button disabled");
                    }

                    updateContinueButtonState();
                }

                setActiveOp(ActiveOp::None);
            }
            else
            {
                // COMPLETED but no audio data
                if (status == "failed")
                {
                    auto error = responseObj->getProperty("error").toString();
                    juce::String message;

                    if (isTransformOp)
                    {
                        message = "transform failed";
                        if (error.isNotEmpty())
                            message += ": " + error;

                        audioProcessor.setUndoTransformAvailable(false);
                        audioProcessor.setRetryAvailable(false);
                        if (isSA3TransformOp)
                            audioProcessor.clearCurrentSessionId();
                    }
                    else if (isSA3ContinueOp)
                    {
                        message = "continue failed";
                        if (error.isNotEmpty())
                            message += ": " + error;

                        audioProcessor.setRetryAvailable(false);
                        audioProcessor.clearCurrentSessionId();
                    }
                    else
                    {
                        message = "generation failed";
                        if (error.isNotEmpty())
                            message += ": " + error;

                        applyTerminalFailureRetryPolicy();
                    }

                    handleGenerationFailure(message);
                }
                else if (status == "completed")
                {
                    juce::String message;

                    if (isTransformOp)
                    {
                        message = "transform completed but no audio received";
                        if (isSA3TransformOp)
                            audioProcessor.clearCurrentSessionId();
                    }
                    else if (isSA3ContinueOp)
                    {
                        message = "continuation completed but no audio received";
                        audioProcessor.clearCurrentSessionId();
                    }
                    else
                    {
                        message = "generation completed but no audio received";
                    }

                    resetGenerationStateAfterTerminalResult();
                    showStatusMessage(message, 3000);
                }
                else
                {
                    const juce::String fallbackStatus = status.trim().isNotEmpty()
                        ? status.trim()
                        : "missing terminal status";
                    applyTerminalFailureRetryPolicy();
                    handleGenerationFailure("processing failed: " + fallbackStatus);
                }
            }
        }
        else
        {
            DBG("Failed to parse polling response as JSON - backend likely down");
            audioProcessor.checkBackendHealth();
            applyTerminalFailureRetryPolicy();
            handleGenerationFailure("polling failed - bad response from backend");
        }
    }

    catch (...)
    {
        DBG("Exception parsing polling response - backend likely down");
        audioProcessor.checkBackendHealth();
        applyTerminalFailureRetryPolicy();
        handleGenerationFailure("polling failed - could not parse backend response");
    }
}


namespace
{
// A backend may answer in FLAC to halve the network transfer. Everything
// downstream reads myOutput.wav, so it becomes 16-bit WAV again here, read as
// integers so the samples come back exactly: JUCE's float path scales by
// 32768 going in and 32767 coming out.
bool decodeFlacToWav(const juce::MemoryBlock& flac, juce::MemoryBlock& wav)
{
    juce::FlacAudioFormat flacFormat;
    std::unique_ptr<juce::AudioFormatReader> reader(flacFormat.createReaderFor(
        new juce::MemoryInputStream(flac, false), true));
    if (reader == nullptr || reader->bitsPerSample != 16 || reader->numChannels < 1
        || reader->lengthInSamples <= 0 || reader->lengthInSamples > std::numeric_limits<int>::max())
        return false;

    const auto channels = (int) reader->numChannels;
    const auto frames = (int) reader->lengthInSamples;
    juce::HeapBlock<int> storage((size_t) channels * (size_t) frames);
    std::vector<int*> lanes((size_t) channels);
    for (int c = 0; c < channels; ++c)
        lanes[(size_t) c] = storage.get() + (size_t) c * (size_t) frames;
    if (!reader->read(lanes.data(), channels, 0, frames, false))
        return false;

    const auto dataBytes = (juce::uint32) ((size_t) frames * (size_t) channels * 2);
    juce::MemoryOutputStream out(wav, false);
    out.write("RIFF", 4);
    out.writeInt((int) (36 + dataBytes));
    out.write("WAVEfmt ", 8);
    out.writeInt(16);
    out.writeShort(1);
    out.writeShort((short) channels);
    out.writeInt((int) reader->sampleRate);
    out.writeInt((int) reader->sampleRate * channels * 2);
    out.writeShort((short) (channels * 2));
    out.writeShort(16);
    out.write("data", 4);
    out.writeInt((int) dataBytes);
    for (int i = 0; i < frames; ++i)
        for (int c = 0; c < channels; ++c)
            out.writeShort((short) (lanes[(size_t) c][i] >> 16));
    out.flush();
    return true;
}
}

bool Gary4juceAudioProcessorEditor::saveGeneratedAudio(const juce::String& base64Audio,
    const juce::var& response, const juce::var& restoredMetadata)
{
    try
    {
        // Decode base64 audio using JUCE's proper API
        juce::MemoryOutputStream outputStream;

        if (!juce::Base64::convertFromBase64(outputStream, base64Audio))
        {
            DBG("Failed to decode base64 audio");
            return false;
        }

        return saveGeneratedAudio(outputStream.getMemoryBlock(), response, restoredMetadata);
    }
    catch (...)
    {
        DBG("Exception decoding generated audio");
        return false;
    }
}

bool Gary4juceAudioProcessorEditor::saveGeneratedAudio(const juce::MemoryBlock& received,
    const juce::var& response, const juce::var& restoredMetadata)
{
    try
    {
        juce::MemoryBlock wavFromFlac;
        const bool isFlac = received.getSize() >= 4 && std::memcmp(received.getData(), "fLaC", 4) == 0;
        if (isFlac && !decodeFlacToWav(received, wavFromFlac))
        {
            DBG("Failed to decode FLAC audio");
            return false;
        }
        const juce::MemoryBlock& audioData = isFlac ? wavFromFlac : received;
        juce::AudioFormatManager formats;
        formats.registerBasicFormats();
        std::unique_ptr<juce::AudioFormatReader> validated(formats.createReaderFor(
            std::make_unique<juce::MemoryInputStream>(audioData, false)));
        if (validated == nullptr || validated->lengthInSamples <= 0
            || validated->numChannels == 0 || validated->sampleRate <= 0.0)
            return false; // A corrupt response must not replace the previous output.

        if (!ensureGaryDataDirectoryAvailable())
            return false;

        // FIXED: Always save as myOutput.wav
        outputAudioFile = getGaryOutputFile();

        // Write to file
        if (writeDataToFileSafely(outputAudioFile, audioData.getData(), audioData.getSize()))
        {
            // Every service writes output through here, so this is where a score
            // stops matching what the user is hearing. The yuey path re-attaches
            // immediately after this call returns.
            clearYueyScore();
            showStatusMessage("generated audio ready", 3000);
            DBG("Generated audio saved to: " + outputAudioFile.getFullPathName());

            // STOP any current playback before loading new audio
            // This prevents confusion where old audio plays but new waveform shows
            if (isPlayingOutput || isPausedOutput)
            {
                stopOutputPlayback(); // Full stop - reset to beginning
                showStatusMessage("new audio ready. press play to hear it.", 3000);
            }

            // Load the audio file into our buffer for waveform display
            loadOutputAudioFile();
            commitGenerationMetadata(response, restoredMetadata);

            // Reset button text after successful generation
            if (garyUI)
            {
                garyUI->setSendButtonText("send to gary");
                garyUI->setContinueButtonText("continue");
            }

            // Reset generation state
            isGenerating = false;
            generationProgress = 0;

            // Update all button states centrally
            updateAllGenerationButtonStates();

            // Update UI
            repaint();
            return true;
        }
        else
        {
            DBG("Failed to save generated audio file");
        }
    }
    catch (...)
    {
        DBG("Exception saving generated audio");
    }
    return false;
}

void Gary4juceAudioProcessorEditor::sendToGary()
{
    if (!validateAudioDurationForModel(getGaryBufferFile(), 30.0, "gary"))
        return;
    setActiveOp(ActiveOp::GaryGenerate);

    auto cancelGaryOperation = [this]() {
        isGenerating = false;
        continueInProgress = false;
        setActiveOp(ActiveOp::None);
        updateAllGenerationButtonStates();
    };

    // Reset generation state immediately
    isGenerating = true;
    continueInProgress = false;  // This is NOT a continue operation
    generationProgress = 0;
    lastKnownProgress = 0;
    targetProgress = 0;
    smoothProgressAnimation = false;
    resetStallDetection();

    
    if (savedSamples <= 0)
    {
        cancelGaryOperation();
        showStatusMessage("please save your recording first!");
        return;
    }

    if (!isServiceReachable(ServiceType::Gary))
    {
        cancelGaryOperation();
        showStatusMessage("gary not reachable - check connection first");
        return;
    }

    // Starting initial Gary generation - clear any previous session
    DBG("Starting initial Gary generation - clearing previous session");
    audioProcessor.clearCurrentSessionId();
    updateRetryButtonState();

    // Get the selected model from dynamic list
    auto selectedModel = getSelectedGaryModelPath();

    // Debug current values
    DBG("Current prompt duration value: " + juce::String(currentPromptDuration) + " (will be cast to: " + juce::String((int)currentPromptDuration) + ")");

    // Read the saved audio file
    if (!ensureGaryDataDirectoryAvailable())
        return;
    auto audioFile = getGaryBufferFile();

    if (!audioFile.exists())
    {
        cancelGaryOperation();
        showStatusMessage("audio file not found - save recording first");
        return;
    }

    // Read and encode audio file
    juce::MemoryBlock audioData;
    if (!audioFile.loadFileAsData(audioData))
    {
        cancelGaryOperation();
        showStatusMessage("failed to read audio file");
        return;
    }

    // Verify we have audio data
    if (audioData.getSize() == 0)
    {
        cancelGaryOperation();
        showStatusMessage("audio file is empty");
        return;
    }

    auto base64Audio = juce::Base64::toBase64(audioData.getData(), audioData.getSize());

    // Debug: Log audio data size
    DBG("Audio file size: " + juce::String(audioData.getSize()) + " bytes");
    DBG("Base64 length: " + juce::String(base64Audio.length()) + " chars");

    // Button text feedback and status during processing (AFTER button state update)
    if (garyUI)
        garyUI->setSendButtonText("sending...");
    showStatusMessage("sending audio to gary...");

    updateAllGenerationButtonStates();
    repaint(); // Force immediate UI update

    const int promptDuration = (int)currentPromptDuration;
    const int topK = currentGaryTopK;
    const double cfgCoef = (double)currentGaryCfg;
    const juce::String description = currentGaryDescription;
    const juce::int64 requestSeed = garyUI != nullptr ? garyUI->getSeed() : -1;
    const juce::URL requestUrl(getServiceUrl(ServiceType::Gary, "/api/juce/process_audio"));
    juce::Component::SafePointer<Gary4juceAudioProcessorEditor> safeThis(this);
    const auto generationToken = beginGenerationAsyncWork();

    // Create HTTP request in background thread
    juce::Thread::launch([safeThis, generationToken, selectedModel, promptDuration, base64Audio, topK, cfgCoef, description, requestSeed, requestUrl]() {
        if (safeThis == nullptr || !safeThis->isGenerationAsyncWorkCurrent(generationToken)) {
            DBG("Gary request aborted - generation stopped");
            return;
        }

        auto startTime = juce::Time::getCurrentTime();

        // Create JSON payload - Clean construction without double encoding
        juce::DynamicObject::Ptr jsonRequest = new juce::DynamicObject();
        jsonRequest->setProperty("model_name", selectedModel);
        jsonRequest->setProperty("prompt_duration", promptDuration);
        jsonRequest->setProperty("audio_data", base64Audio);
        jsonRequest->setProperty("top_k", topK);
        jsonRequest->setProperty("temperature", 1.0);
        jsonRequest->setProperty("cfg_coef", cfgCoef);
        jsonRequest->setProperty("description", description);
        jsonRequest->setProperty("seed", requestSeed);

        const auto metadataSnapshot = generation_metadata::snapshot("gary", "generate", juce::var(jsonRequest.get()));
        auto jsonString = juce::JSON::toString(juce::var(jsonRequest.get()));

        // Debug: Log the JSON structure (not content due to size)
        DBG("JSON payload size: " + juce::String(jsonString.length()) + " characters");
        DBG("JSON preview: " + jsonString.substring(0, 100) + "...");

        juce::String responseText;
        int statusCode = 0;

        try
        {
            // JUCE 8.0.8 CORRECT HYBRID APPROACH: 
            // Use URL.withPOSTData for POST body, InputStreamOptions for modern settings
            juce::URL postUrl = requestUrl.withPOSTData(jsonString);

            auto options = juce::URL::InputStreamOptions(juce::URL::ParameterHandling::inAddress)
                .withConnectionTimeoutMs(30000)
                .withExtraHeaders("Content-Type: application/json");

            auto stream = ServiceRequests::open(postUrl, options);

            auto requestTime = juce::Time::getCurrentTime() - startTime;
            DBG("HTTP connection established in " + juce::String(requestTime.inMilliseconds()) + "ms");

            if (stream != nullptr)
            {
                responseText = stream->readEntireStreamAsString();

                auto totalTime = juce::Time::getCurrentTime() - startTime;
                DBG("HTTP request completed in " + juce::String(totalTime.inMilliseconds()) + "ms");
                DBG("Response length: " + juce::String(responseText.length()) + " characters");

                statusCode = 200; // Assume success if we got data
            }
            else
            {
                DBG("Failed to create input stream for HTTP request");
                responseText = "";
                statusCode = 0;
            }
        }
        catch (const std::exception& e)
        {
            DBG("HTTP request exception: " + juce::String(e.what()));
            responseText = "";
            statusCode = 0;
        }
        catch (...)
        {
            DBG("Unknown HTTP request exception");
            responseText = "";
            statusCode = 0;
        }

        // Handle response on main thread
        juce::MessageManager::callAsync([safeThis, generationToken, metadataSnapshot, responseText, statusCode, startTime]() {
            if (safeThis == nullptr || !safeThis->isGenerationAsyncWorkCurrent(generationToken) || !safeThis->isGenerating) {
                DBG("Gary callback aborted");
                return;
            }

            safeThis->acceptGenerationSnapshot(generationToken, metadataSnapshot);

            auto cancelGaryOperation = [safeThis]() {
                safeThis->isGenerating = false;
                safeThis->continueInProgress = false;
                safeThis->setActiveOp(ActiveOp::None);
                safeThis->updateAllGenerationButtonStates();
            };

            auto totalTime = juce::Time::getCurrentTime() - startTime;
            DBG("Total request time: " + juce::String(totalTime.inMilliseconds()) + "ms");

            if (statusCode != 0)
            {
                DBG("HTTP Status: " + juce::String(statusCode));
            }

            if (responseText.isNotEmpty())
            {
                DBG("Response preview: " + responseText.substring(0, 200) + (responseText.length() > 200 ? "..." : ""));

                // Parse response
                juce::var responseVar = juce::JSON::parse(responseText);
                if (auto* responseObj = responseVar.getDynamicObject())
                {
                    bool success = responseObj->getProperty("success");
                    if (success)
                    {
                        juce::String sessionId = responseObj->getProperty("session_id").toString();
                        safeThis->showStatusMessage("sent to gary. processing...", 2000);
                        DBG("Session ID: " + sessionId);

                        // The backend echoes the seed it actually ran, whether
                        // we asked for one or let it choose.
                        if (responseObj->hasProperty("seed"))
                        {
                            safeThis->noteGenerationSeed("gary", responseObj->getProperty("seed").toString());
                            safeThis->setGaryLastSeed(responseObj->getProperty("seed").toString());
                        }

                        // START POLLING FOR RESULTS
                        safeThis->startPollingForResults(sessionId);
                    }
                    else
                    {
                        juce::String error = responseObj->getProperty("error").toString();
                        safeThis->showStatusMessage("Error: " + error, 5000);
                        DBG("Server error: " + error);

                        cancelGaryOperation();
                        if (safeThis->garyUI)
                            safeThis->garyUI->setSendButtonText("send to gary");
                    }
                }
                else
                {
                    safeThis->showStatusMessage("Invalid JSON response from server", 4000);
                    DBG("Failed to parse JSON response: " + responseText.substring(0, 100));

                    cancelGaryOperation();
                    if (safeThis->garyUI)
                        safeThis->garyUI->setSendButtonText("send to gary");
                }
            }
            else
            {
                juce::String errorMsg;
                bool shouldCheckHealth = false;
                
                if (statusCode == 0 && safeThis->audioProcessor.getIsUsingLocalhost())
                {
                    errorMsg = "cannot connect to gary on localhost - ensure gary is running in gary4local";
                    safeThis->markBackendDisconnectedFromRequestFailure("gary request");
                }
                else if (statusCode == 0)
                {
                    errorMsg = "Failed to connect to remote backend";
                    shouldCheckHealth = true;  // Connection failure on remote - confirm the backend is down
                }
                else if (statusCode >= 400)
                {
                    errorMsg = "Server error (HTTP " + juce::String(statusCode) + ")";
                    shouldCheckHealth = true;  // Server error - might be backend issue
                }
                else
                    errorMsg = "Empty response from server";

                safeThis->showStatusMessage(errorMsg, 4000);
                DBG("Gary request failed: " + errorMsg);

                // Check backend health if connection/server failure
                if (shouldCheckHealth)
                {
                    DBG("Gary failed - checking backend health");
                    safeThis->audioProcessor.checkBackendHealth();
                    
                    // Give health check time, then handle result
                    juce::Timer::callAfterDelay(6000, [safeThis, generationToken]() {
                        if (safeThis == nullptr || !safeThis->isGenerationAsyncWorkCurrent(generationToken))
                            return;

                        if (!safeThis->audioProcessor.isBackendConnected())
                        {
                            safeThis->handleBackendDisconnection();
                            safeThis->lastBackendDisconnectionPopupTime = juce::Time::getCurrentTime();
                        }
                    });
                }

                // Reset button text on error
                if (safeThis->garyUI)
                    safeThis->garyUI->setSendButtonText("send to gary");

                cancelGaryOperation();
            }


            });
        });
}

void Gary4juceAudioProcessorEditor::continueMusic()
{
    setActiveOp(ActiveOp::GaryContinue);

    auto cancelContinueOperation = [this]() {
        setActiveOp(ActiveOp::None);
        updateAllGenerationButtonStates();
    };

    if (!hasOutputAudio)
    {
        showStatusMessage("no audio to continue", 2000);
        cancelContinueOperation();
        return;
    }

    // Encode current output audio as base64
    if (!outputAudioFile.exists())
    {
        showStatusMessage("output file not found", 2000);
        cancelContinueOperation();
        return;
    }

    // Read the audio file as binary data
    juce::MemoryBlock audioData;
    if (!outputAudioFile.loadFileAsData(audioData))
    {
        showStatusMessage("failed to read audio file", 3000);
        cancelContinueOperation();
        return;
    }

    // Convert to base64
    auto base64Audio = juce::Base64::toBase64(audioData.getData(), audioData.getSize());

    sendContinueRequest(base64Audio);
}

// UPDATED: sendContinueRequest with proper debugging
void Gary4juceAudioProcessorEditor::sendContinueRequest(const juce::String& audioData)
{
    DBG("Sending continue request with " + juce::String(audioData.length()) + " chars of audio data");
    showStatusMessage("requesting continuation...", 3000);

    // Reset generation state immediately
    isGenerating = true;
    continueInProgress = true;  // Mark this as a continue operation
    generationProgress = 0;
    resetStallDetection();
    lastKnownProgress = 0;
    targetProgress = 0;
    smoothProgressAnimation = false;
    updateAllGenerationButtonStates();
    repaint(); // Force immediate UI update

    // Button text feedback during processing
    if (garyUI)
        garyUI->setContinueButtonText("continuing...");

    // Capture current model path NOW (before thread launch)
    juce::String capturedModelPath = getSelectedGaryModelPath();
    DBG("Captured model path for continue: " + capturedModelPath);
    const int promptDuration = (int)currentPromptDuration;
    const int topK = currentGaryTopK;
    const double cfgCoef = (double)currentGaryCfg;
    const juce::String description = currentGaryDescription;
    const juce::int64 requestSeed = garyUI != nullptr ? garyUI->getSeed() : -1;
    const juce::URL requestUrl(getServiceUrl(ServiceType::Gary, "/api/juce/continue_music"));
    juce::Component::SafePointer<Gary4juceAudioProcessorEditor> safeThis(this);
    const auto generationToken = beginGenerationAsyncWork();

    // Create HTTP request in background thread
    juce::Thread::launch([safeThis, generationToken, audioData, capturedModelPath, promptDuration, topK, cfgCoef, description, requestSeed, requestUrl]() {
        if (safeThis == nullptr || !safeThis->isGenerationAsyncWorkCurrent(generationToken)) {
            DBG("Continue request aborted - generation stopped");
            return;
        }

        auto startTime = juce::Time::getCurrentTime();

        DBG("Continue using model: " + capturedModelPath);

        // Create JSON payload - same structure as sendToGary
        juce::DynamicObject::Ptr jsonRequest = new juce::DynamicObject();
        jsonRequest->setProperty("audio_data", audioData);
        jsonRequest->setProperty("prompt_duration", promptDuration);
        jsonRequest->setProperty("model_name", capturedModelPath); // Use captured model path
        jsonRequest->setProperty("top_k", topK);
        jsonRequest->setProperty("temperature", 1.0);
        jsonRequest->setProperty("cfg_coef", cfgCoef);
        jsonRequest->setProperty("description", description);
        jsonRequest->setProperty("seed", requestSeed);

        const auto metadataSnapshot = generation_metadata::snapshot("gary", "continue", juce::var(jsonRequest.get()));
        auto jsonString = juce::JSON::toString(juce::var(jsonRequest.get()));

        DBG("Continue JSON payload size: " + juce::String(jsonString.length()) + " characters");

        juce::String responseText;
        int statusCode = 0;

        try
        {
            // Use JUCE 8.0.8 pattern: withPOSTData + InputStreamOptions
            juce::URL postUrl = requestUrl.withPOSTData(jsonString);

            auto options = juce::URL::InputStreamOptions(juce::URL::ParameterHandling::inAddress)
                .withConnectionTimeoutMs(30000)
                .withExtraHeaders("Content-Type: application/json");

            auto stream = ServiceRequests::open(postUrl, options);

            auto requestTime = juce::Time::getCurrentTime() - startTime;
            DBG("Continue HTTP connection established in " + juce::String(requestTime.inMilliseconds()) + "ms");

            if (stream != nullptr)
            {
                responseText = stream->readEntireStreamAsString();

                auto totalTime = juce::Time::getCurrentTime() - startTime;
                DBG("Continue HTTP request completed in " + juce::String(totalTime.inMilliseconds()) + "ms");
                DBG("Continue response length: " + juce::String(responseText.length()) + " characters");

                statusCode = 200; // Assume success if we got data
            }
            else
            {
                DBG("Failed to create input stream for continue request");
                responseText = "";
                statusCode = 0;
            }
        }
        catch (const std::exception& e)
        {
            DBG("Continue HTTP request exception: " + juce::String(e.what()));
            responseText = "";
            statusCode = 0;
        }
        catch (...)
        {
            DBG("Unknown continue HTTP request exception");
            responseText = "";
            statusCode = 0;
        }

        // Handle response on main thread
        juce::MessageManager::callAsync([safeThis, generationToken, metadataSnapshot, responseText, statusCode]() {
            if (safeThis == nullptr || !safeThis->isGenerationAsyncWorkCurrent(generationToken) || !safeThis->isGenerating) {
                DBG("Continue callback aborted");
                return;
            }

            safeThis->acceptGenerationSnapshot(generationToken, metadataSnapshot);

            auto cancelContinueOperation = [safeThis]() {
                safeThis->isGenerating = false;
                safeThis->continueInProgress = false;
                safeThis->setActiveOp(ActiveOp::None);
                safeThis->updateAllGenerationButtonStates();
            };
            if (statusCode == 200 && responseText.isNotEmpty())
            {
                DBG("Continue response: " + responseText);

                // Parse response JSON
                auto responseVar = juce::JSON::parse(responseText);
                if (auto* obj = responseVar.getDynamicObject())
                {
                    bool requestSuccess = obj->getProperty("success");
                    if (requestSuccess)
                    {
                        auto sessionId = obj->getProperty("session_id").toString();
                        DBG("Continue request queued, session ID: " + sessionId);
                        safeThis->showStatusMessage("continuation queued...", 2000);

                        // The backend echoes the seed it actually ran, whether
                        // we asked for one or let it choose.
                        if (obj->hasProperty("seed"))
                        {
                            safeThis->noteGenerationSeed("gary", obj->getProperty("seed").toString());
                            safeThis->setGaryLastSeed(obj->getProperty("seed").toString());
                        }

                        // Start polling for results (will replace current output audio when complete)
                        safeThis->startPollingForResults(sessionId);
                    }
                    else
                    {
                        auto error = obj->getProperty("error").toString();
                        safeThis->showStatusMessage("continue failed: " + error, 5000);
                        if (safeThis->garyUI)
                            safeThis->garyUI->setContinueButtonText("continue");

                        cancelContinueOperation();
                    }
                }
                else
                {
                    safeThis->showStatusMessage("invalid response format", 3000);
                    if (safeThis->garyUI)
                        safeThis->garyUI->setContinueButtonText("continue");

                    cancelContinueOperation();
                }
            }
            else
            {
                juce::String errorMsg;
                bool shouldCheckHealth = false;
                
                if (statusCode == 0 && safeThis->audioProcessor.getIsUsingLocalhost())
                {
                    errorMsg = "cannot connect to gary on localhost - ensure gary is running in gary4local";
                    safeThis->markBackendDisconnectedFromRequestFailure("continue request");
                }
                else if (statusCode == 0)
                {
                    errorMsg = "Failed to connect to remote backend";
                    shouldCheckHealth = true;  // Connection failure on remote - confirm the backend is down
                }
                else if (statusCode >= 400)
                {
                    errorMsg = "Server error (HTTP " + juce::String(statusCode) + ")";
                    shouldCheckHealth = true;  // Server error - might be backend issue
                }
                else
                    errorMsg = "Empty response from server";

                safeThis->showStatusMessage(errorMsg, 4000);
                DBG("Continue request failed: " + errorMsg);
                
                // Check backend health if connection/server failure
                if (shouldCheckHealth)
                {
                    DBG("Continue failed - checking backend health");
                    safeThis->audioProcessor.checkBackendHealth();
                    
                    // Give health check time, then handle result
                    juce::Timer::callAfterDelay(6000, [safeThis, generationToken]() {
                        if (safeThis == nullptr || !safeThis->isGenerationAsyncWorkCurrent(generationToken))
                            return;

                        if (!safeThis->audioProcessor.isBackendConnected())
                        {
                            safeThis->handleBackendDisconnection();
                            safeThis->lastBackendDisconnectionPopupTime = juce::Time::getCurrentTime();
                        }
                    });
                }
                
                if (safeThis->garyUI)
                    safeThis->garyUI->setContinueButtonText("continue");

                cancelContinueOperation();
            }
            });
        });
}

void Gary4juceAudioProcessorEditor::retryLastContinuation()
{
    setActiveOp(ActiveOp::GaryRetry);

    auto cancelRetryOperation = [this]() {
        isGenerating = false;
        continueInProgress = false;
        setActiveOp(ActiveOp::None);
        updateAllGenerationButtonStates();
    };

    // Check if we have a session ID from the last continue operation
    juce::String sessionId = audioProcessor.getCurrentSessionId();
    if (sessionId.isEmpty())
    {
        showStatusMessage("no previous continuation to retry", 3000);
        cancelRetryOperation();
        return;
    }

    if (!isServiceReachable(ServiceType::Gary))
    {
        showStatusMessage("gary not reachable - check connection first");
        cancelRetryOperation();
        return;
    }

    // ADD THIS: Stop any existing polling first to prevent race conditions
    if (isPolling) {
        DBG("Stopping existing polling before retry");
        stopPolling();
    }


    DBG("Retrying last continuation for session: " + sessionId);
    
    // Reset generation state immediately (like other operations)
    isGenerating = true;
    continueInProgress = true;  // Retry is also a continue-type operation
    generationProgress = 0;
    resetStallDetection();
    lastKnownProgress = 0;
    targetProgress = 0;
    smoothProgressAnimation = false;
    updateAllGenerationButtonStates();
    repaint();

    // Button text feedback during processing
    if (garyUI)
        garyUI->setRetryButtonText("retrying...");
    
    showStatusMessage("retrying last continuation...", 2000);
    const int promptDuration = (int)currentPromptDuration;
    const int topK = currentGaryTopK;
    const double cfgCoef = (double)currentGaryCfg;
    const juce::String description = currentGaryDescription;
    const juce::int64 requestSeed = garyUI != nullptr ? garyUI->getSeed() : -1;
    const juce::String selectedModel = getSelectedGaryModelPath();
    const juce::URL requestUrl(getServiceUrl(ServiceType::Gary, "/api/juce/retry_music"));
    juce::Component::SafePointer<Gary4juceAudioProcessorEditor> safeThis(this);
    const auto generationToken = beginGenerationAsyncWork();

    // Create HTTP request in background thread (same pattern as other requests)
    juce::Thread::launch([safeThis, generationToken, sessionId, promptDuration, selectedModel, topK, cfgCoef, description, requestSeed, requestUrl]() {
        if (safeThis == nullptr || !safeThis->isGenerationAsyncWorkCurrent(generationToken)) {
            DBG("Retry request aborted - generation stopped");
            return;
        }
        
        auto startTime = juce::Time::getCurrentTime();

        // Create JSON payload with current UI parameters
        juce::DynamicObject::Ptr jsonRequest = new juce::DynamicObject();
        jsonRequest->setProperty("session_id", sessionId);
        jsonRequest->setProperty("prompt_duration", promptDuration);

        // Get current model selection from dynamic list
        jsonRequest->setProperty("model_name", selectedModel);
        jsonRequest->setProperty("top_k", topK);
        jsonRequest->setProperty("temperature", 1.0);
        jsonRequest->setProperty("cfg_coef", cfgCoef);
        jsonRequest->setProperty("description", description);
        jsonRequest->setProperty("seed", requestSeed);

        const auto metadataSnapshot = generation_metadata::snapshot("gary", "retry", juce::var(jsonRequest.get()));
        auto jsonString = juce::JSON::toString(juce::var(jsonRequest.get()));

        DBG("Retry JSON payload: " + jsonString);

        juce::String responseText;
        int statusCode = 0;

        try
        {
            // Use JUCE 8.0.8 pattern: withPOSTData + InputStreamOptions
            juce::URL postUrl = requestUrl.withPOSTData(jsonString);

            auto options = juce::URL::InputStreamOptions(juce::URL::ParameterHandling::inAddress)
                .withConnectionTimeoutMs(30000)
                .withExtraHeaders("Content-Type: application/json");

            auto stream = ServiceRequests::open(postUrl, options);

            if (stream != nullptr)
            {
                responseText = stream->readEntireStreamAsString();
                statusCode = 200;
                DBG("Retry HTTP request completed");
            }
            else
            {
                DBG("Failed to create input stream for retry request");
                statusCode = 0;
            }
        }
        catch (const std::exception& e)
        {
            DBG("Retry HTTP request exception: " + juce::String(e.what()));
            statusCode = 0;
        }

        // Handle response on main thread
        juce::MessageManager::callAsync([safeThis, generationToken, metadataSnapshot, responseText, statusCode]() {
            if (safeThis == nullptr || !safeThis->isGenerationAsyncWorkCurrent(generationToken) || !safeThis->isGenerating) {
                DBG("Retry callback aborted");
                return;
            }

            safeThis->acceptGenerationSnapshot(generationToken, metadataSnapshot);

            auto cancelRetryOperation = [safeThis]() {
                safeThis->isGenerating = false;
                safeThis->continueInProgress = false;
                safeThis->setActiveOp(ActiveOp::None);
                safeThis->updateAllGenerationButtonStates();
            };
            if (statusCode == 200 && responseText.isNotEmpty())
            {
                // Parse response JSON
                auto responseVar = juce::JSON::parse(responseText);
                if (auto* obj = responseVar.getDynamicObject())
                {
                    bool requestSuccess = obj->getProperty("success");
                    if (requestSuccess)
                    {
                        auto newSessionId = obj->getProperty("session_id").toString();
                        DBG("Retry request queued, session ID: " + newSessionId);
                        safeThis->showStatusMessage("retry queued...", 2000);

                        // The backend echoes the seed it actually ran, whether
                        // we asked for one or let it choose.
                        if (obj->hasProperty("seed"))
                        {
                            safeThis->noteGenerationSeed("gary", obj->getProperty("seed").toString());
                            safeThis->setGaryLastSeed(obj->getProperty("seed").toString());
                        }

                        // Start polling for results (will replace current output when complete)
                        safeThis->startPollingForResults(newSessionId);
                    }
                    else
                    {
                        auto error = obj->getProperty("error").toString();
                        safeThis->showStatusMessage("retry failed: " + error, 5000);
                        safeThis->updateRetryButtonState();
                        if (safeThis->garyUI)
                            safeThis->garyUI->setRetryButtonText("retry");

                        cancelRetryOperation();
                    }
                }
                else
                {
                    safeThis->showStatusMessage("invalid retry response format", 3000);
                    safeThis->updateRetryButtonState();
                    if (safeThis->garyUI)
                        safeThis->garyUI->setRetryButtonText("retry");

                    cancelRetryOperation();
                }
            }
            else
            {
                juce::String errorMsg;
                bool shouldCheckHealth = false;
                
                if (statusCode == 0 && safeThis->audioProcessor.getIsUsingLocalhost())
                {
                    errorMsg = "cannot connect to gary on localhost - ensure gary is running in gary4local";
                    safeThis->markBackendDisconnectedFromRequestFailure("retry request");
                }
                else if (statusCode == 0)
                {
                    errorMsg = "Failed to connect to remote backend";
                    shouldCheckHealth = true;  // Connection failure on remote - confirm the backend is down
                }
                else if (statusCode >= 400)
                {
                    errorMsg = "Server error (HTTP " + juce::String(statusCode) + ")";
                    shouldCheckHealth = true;  // Server error - might be backend issue
                }
                else
                    errorMsg = "Empty response from server";

                safeThis->showStatusMessage(errorMsg, 4000);
                DBG("Retry request failed: " + errorMsg);
                
                // Check backend health if connection/server failure
                if (shouldCheckHealth)
                {
                    DBG("Retry failed - checking backend health");
                    safeThis->audioProcessor.checkBackendHealth();
                    
                    // Give health check time, then handle result
                    juce::Timer::callAfterDelay(6000, [safeThis, generationToken]() {
                        if (safeThis == nullptr || !safeThis->isGenerationAsyncWorkCurrent(generationToken))
                            return;

                        if (!safeThis->audioProcessor.isBackendConnected())
                        {
                            safeThis->handleBackendDisconnection();
                            safeThis->lastBackendDisconnectionPopupTime = juce::Time::getCurrentTime();
                        }
                    });
                }

                safeThis->updateRetryButtonState();
                if (safeThis->garyUI)
                    safeThis->garyUI->setRetryButtonText("retry");

                cancelRetryOperation();
            }
        });
    });
}











// GARY MODEL API CALLS

void Gary4juceAudioProcessorEditor::fetchGaryAvailableModels()
{
    if (!isEditorValid.load(std::memory_order_acquire))
        return;

    if (!isServiceReachable(ServiceType::Gary))
    {
        DBG("Gary not reachable - skipping model fetch");
        return;
    }

    const auto nowMs = juce::Time::getCurrentTime().toMilliseconds();
    const auto editorAgeMs = nowMs - editorCreatedAtMs;
    if (editorAgeMs < kStartupNetworkGraceMs)
    {
        if (!garyModelFetchScheduled.exchange(true, std::memory_order_acq_rel))
        {
            const auto delayMs = static_cast<int>(kStartupNetworkGraceMs - editorAgeMs);
            const std::weak_ptr<std::atomic<bool>> asyncAlive = editorAsyncAlive;
            auto* editor = this;

            juce::Timer::callAfterDelay(delayMs, [asyncAlive, editor]()
            {
                const auto alive = asyncAlive.lock();
                if (alive == nullptr || !alive->load(std::memory_order_acquire))
                    return;

                editor->garyModelFetchScheduled.store(false, std::memory_order_release);
                editor->fetchGaryAvailableModels();
            });
        }

        return;
    }

    if (garyModelFetchInFlight.exchange(true, std::memory_order_acq_rel))
        return;

    const auto modelsUrl = getServiceUrl(ServiceType::Gary, "/api/models");
    const std::weak_ptr<std::atomic<bool>> asyncAlive = editorAsyncAlive;
    auto* editor = this;

    juce::Thread::launch([asyncAlive, editor, modelsUrl]()
        {
            juce::URL url(modelsUrl);

            std::unique_ptr<juce::InputStream> stream(ServiceRequests::open(url,
                juce::URL::InputStreamOptions(juce::URL::ParameterHandling::inAddress)
                .withConnectionTimeoutMs(10000)
            ));

            juce::String responseText;
            if (stream != nullptr)
                responseText = stream->readEntireStreamAsString();

            juce::MessageManager::callAsync([asyncAlive, editor, responseText]()
                {
                    const auto alive = asyncAlive.lock();
                    if (alive == nullptr || !alive->load(std::memory_order_acquire))
                        return;

                    editor->garyModelFetchInFlight.store(false, std::memory_order_release);
                    editor->handleGaryModelsResponse(responseText);
                });
        });
}

void Gary4juceAudioProcessorEditor::handleGaryModelsResponse(const juce::String& responseText)
{
    // Refetched on every health poll while the tab is open; rebuild only on a change.
    if (responseText.isNotEmpty() && responseText == lastGaryModelsResponse)
        return;

    if (responseText.isEmpty())
    {
        // A refetch that missed keeps the list the server last gave.
        if (lastGaryModelsResponse.isNotEmpty())
            return;

        DBG("Empty Gary models response - using fallback");
        showStatusMessage("failed to load gary models", 3000);

        // Fallback to safe defaults
        garyModelList.clear();
        garyModelList.push_back({"vanya ai dnb 0.1", "thepatch/vanya_ai_dnb_0.1", 1});

        garyModelItems.clear();
        garyModelItems.add("vanya ai dnb 0.1");

        if (garyUI)
            garyUI->setModelItems(garyModelItems, 0);

        return;
    }

    lastGaryModelsResponse = responseText;

    try
    {
        auto parsed = juce::JSON::parse(responseText);

        if (!parsed.isObject())
        {
            DBG("Invalid Gary models response format - not an object");
            return;
        }

        auto* obj = parsed.getDynamicObject();
        if (!obj || !obj->hasProperty("models"))
        {
            DBG("Response missing 'models' property");
            return;
        }

        auto modelsVar = obj->getProperty("models");
        if (!modelsVar.isObject())
        {
            DBG("models property is not an object");
            return;
        }

        auto* modelsObj = modelsVar.getDynamicObject();
        if (!modelsObj)
            return;

        // Clear existing model data
        garyModelList.clear();
        garyModelItems.clear();

        int nextId = 1;  // ComboBox IDs start at 1
        int firstSelectableId = 0;  // Track first selectable item ID

        // Build hierarchical menu structure
        std::vector<CustomComboBox::MenuItem> menuItems;

        // Process each size category (small, medium, large)
        const juce::StringArray sizeCategories = {"small", "medium", "large"};

        for (const auto& size : sizeCategories)
        {
            if (!modelsObj->hasProperty(size))
                continue;

            auto sizeArray = modelsObj->getProperty(size);
            if (!sizeArray.isArray())
                continue;

            auto* array = sizeArray.getArray();
            if (!array || array->size() == 0)
                continue;

            // Add section header
            juce::String headerText = size.substring(0, 1).toUpperCase() + size.substring(1) + " Models";
            CustomComboBox::MenuItem sectionHeader;
            sectionHeader.name = headerText.toUpperCase();
            sectionHeader.itemId = 0;
            sectionHeader.isSectionHeader = true;
            sectionHeader.isSubMenu = false;
            menuItems.push_back(sectionHeader);

            // Process models in this size category
            for (int i = 0; i < array->size(); ++i)
            {
                auto modelVar = array->getUnchecked(i);
                if (!modelVar.isObject())
                    continue;

                auto* modelObj = modelVar.getDynamicObject();
                if (!modelObj)
                    continue;

                auto typeStr = modelObj->getProperty("type").toString();

                if (typeStr == "single")
                {
                    // Single model - add as regular menu item
                    auto name = modelObj->getProperty("name").toString();
                    auto path = modelObj->getProperty("path").toString();

                    CustomComboBox::MenuItem item;
                    item.name = name;
                    item.itemId = nextId;
                    item.isSectionHeader = false;
                    item.isSubMenu = false;
                    menuItems.push_back(item);

                    garyModelList.push_back({name, path, nextId});
                    if (firstSelectableId == 0)
                        firstSelectableId = nextId;

                    nextId++;
                }
                else if (typeStr == "group")
                {
                    // Group of checkpoints
                    auto groupName = modelObj->getProperty("name").toString();

                    if (!modelObj->hasProperty("checkpoints"))
                        continue;

                    auto checkpointsVar = modelObj->getProperty("checkpoints");
                    if (!checkpointsVar.isArray())
                        continue;

                    auto* checkpointsArray = checkpointsVar.getArray();
                    if (!checkpointsArray || checkpointsArray->size() == 0)
                        continue;

                    // If only ONE checkpoint, add it as a regular item (no submenu)
                    if (checkpointsArray->size() == 1)
                    {
                        auto checkpointVar = checkpointsArray->getUnchecked(0);
                        if (checkpointVar.isObject())
                        {
                            auto* checkpointObj = checkpointVar.getDynamicObject();
                            if (checkpointObj)
                            {
                                auto checkpointName = checkpointObj->getProperty("name").toString();
                                auto checkpointPath = checkpointObj->getProperty("path").toString();
                                auto epoch = checkpointObj->getProperty("epoch");

                                juce::String displayName = checkpointName;
                                if (!epoch.isVoid())
                                    displayName += " (epoch " + epoch.toString() + ")";

                                CustomComboBox::MenuItem item;
                                item.name = displayName;
                                item.itemId = nextId;
                                item.isSectionHeader = false;
                                item.isSubMenu = false;
                                menuItems.push_back(item);

                                garyModelList.push_back({checkpointName, checkpointPath, nextId});
                                if (firstSelectableId == 0)
                                    firstSelectableId = nextId;

                                nextId++;
                            }
                        }
                    }
                    else
                    {
                        // Multiple checkpoints - create submenu
                        CustomComboBox::MenuItem groupItem;
                        groupItem.name = groupName;
                        groupItem.itemId = 0;
                        groupItem.isSectionHeader = false;
                        groupItem.isSubMenu = true;

                        // Add checkpoints as sub-items
                        for (int j = 0; j < checkpointsArray->size(); ++j)
                        {
                            auto checkpointVar = checkpointsArray->getUnchecked(j);
                            if (!checkpointVar.isObject())
                                continue;

                            auto* checkpointObj = checkpointVar.getDynamicObject();
                            if (!checkpointObj)
                                continue;

                            auto checkpointName = checkpointObj->getProperty("name").toString();
                            auto checkpointPath = checkpointObj->getProperty("path").toString();
                            auto epoch = checkpointObj->getProperty("epoch");

                            juce::String displayName = checkpointName;
                            if (!epoch.isVoid())
                                displayName += " (epoch " + epoch.toString() + ")";

                            CustomComboBox::MenuItem subItem;
                            subItem.name = displayName;
                            subItem.itemId = nextId;
                            subItem.isSectionHeader = false;
                            subItem.isSubMenu = false;
                            groupItem.subItems.push_back(subItem);

                            garyModelList.push_back({checkpointName, checkpointPath, nextId});
                            if (firstSelectableId == 0)
                                firstSelectableId = nextId;

                            nextId++;
                        }

                        menuItems.push_back(groupItem);
                    }
                }
            }
        }

        // Update UI with hierarchical menu
        if (garyUI)
        {
            auto* modelComboBox = dynamic_cast<CustomComboBox*>(&garyUI->getModelComboBox());
            if (modelComboBox)
            {
                modelComboBox->setHierarchicalItems(menuItems);

                int selectedId = firstSelectableId;
                if (preferredGaryModelPath.isNotEmpty())
                {
                    for (const auto& model : garyModelList)
                    {
                        if (model.fullPath == preferredGaryModelPath)
                        {
                            selectedId = model.dropdownId;
                            break;
                        }
                    }
                }

                if (selectedId > 0)
                {
                    modelComboBox->setSelectedId(selectedId, juce::dontSendNotification);

                    for (size_t i = 0; i < garyModelList.size(); ++i)
                    {
                        if (garyModelList[i].dropdownId == selectedId)
                        {
                            currentModelIndex = static_cast<int>(i);
                            preferredGaryModelPath = garyModelList[i].fullPath;
                            break;
                        }
                    }
                }
            }
        }

        DBG("Loaded " + juce::String(garyModelList.size()) + " Gary models with hierarchical menu");
    }
    catch (...)
    {
        DBG("Exception parsing Gary models response");
        showStatusMessage("failed to parse gary models", 3000);
    }
}

juce::String Gary4juceAudioProcessorEditor::getSelectedGaryModelPath() const
{
    // Get the selected ID from the ComboBox
    if (!garyUI)
    {
        DBG("GaryUI not available, using fallback");
        return "thepatch/vanya_ai_dnb_0.1";
    }

    auto* modelComboBox = dynamic_cast<const CustomComboBox*>(&garyUI->getModelComboBox());
    if (!modelComboBox)
    {
        DBG("Model ComboBox not available, using fallback");
        return "thepatch/vanya_ai_dnb_0.1";
    }

    int selectedId = modelComboBox->getSelectedId();
    if (selectedId == 0)
    {
        DBG("No model selected, using fallback");
        return "thepatch/vanya_ai_dnb_0.1";
    }

    // Find the model with this ID in our list
    for (const auto& model : garyModelList)
    {
        if (model.dropdownId == selectedId)
        {
            DBG("Selected Gary model: " + model.fullPath + " (ID: " + juce::String(selectedId) + ")");
            return model.fullPath;
        }
    }

    // Fallback to safe default
    DBG("Invalid Gary model ID: " + juce::String(selectedId) + ", using fallback");
    return "thepatch/vanya_ai_dnb_0.1";
}

// JERRY API CALLS

void Gary4juceAudioProcessorEditor::checkDariusHealth()
{
    if (dariusBackendUrl.trim().isEmpty())
    {
        showStatusMessage("enter backend url first");
        if (dariusUI)
            dariusUI->setHealthCheckInProgress(false);
        return;
    }

    if (dariusUI)
    {
        dariusUI->setHealthCheckInProgress(true);
        dariusUI->setConnectionStatus("checking connection...", juce::Colours::yellow);
    }

    juce::String healthUrl = dariusBackendUrl.trim();
    if (!healthUrl.endsWith("/"))
        healthUrl += "/";
    healthUrl += "health";

    const std::weak_ptr<std::atomic<bool>> asyncAlive = editorAsyncAlive;
    auto* editor = this;

    // Create health check request in background thread
    juce::Thread::launch([asyncAlive, editor, healthUrl]() {
        juce::URL url(healthUrl);

        std::unique_ptr<juce::InputStream> stream(ServiceRequests::open(url,
            juce::URL::InputStreamOptions(juce::URL::ParameterHandling::inAddress)
            .withConnectionTimeoutMs(10000)  // 10 second timeout
        ));

        juce::String responseText;
        bool connectionSucceeded = false;

        if (stream != nullptr)
        {
            responseText = stream->readEntireStreamAsString();
            connectionSucceeded = !responseText.isEmpty();
        }

        // Handle response on main thread
        juce::MessageManager::callAsync([asyncAlive, editor, responseText, connectionSucceeded]() {
            const auto alive = asyncAlive.lock();
            if (alive == nullptr || !alive->load(std::memory_order_acquire))
                return;

            editor->handleDariusHealthResponse(responseText, connectionSucceeded);
            });
        });
}

void Gary4juceAudioProcessorEditor::handleDariusHealthResponse(const juce::String& response, bool connectionSucceeded)
{
    if (dariusUI)
        dariusUI->setHealthCheckInProgress(false);

    auto clearModelStatus = [this]()
    {
        if (dariusUI)
            dariusUI->setModelStatus({}, {}, {}, false, false);
    };

    if (!connectionSucceeded)
    {
        dariusConnected = false;
        updateDariusModelControlsEnabled();
        clearModelStatus();
        if (dariusUI)
            dariusUI->setConnectionStatus("connection failed", juce::Colours::red);
        showStatusMessage("failed to connect to darius backend");
        return;
    }

    juce::var parsed;
    try { parsed = juce::JSON::parse(response); }
    catch (...) {
        dariusConnected = false;
        updateDariusModelControlsEnabled();
        clearModelStatus();
        if (dariusUI)
            dariusUI->setConnectionStatus("invalid health response", juce::Colours::red);
        showStatusMessage("invalid health response");
        return;
    }

    auto* obj = parsed.getDynamicObject();
    if (obj == nullptr)
    {
        dariusConnected = false;
        updateDariusModelControlsEnabled();
        clearModelStatus();
        if (dariusUI)
            dariusUI->setConnectionStatus("unexpected health format", juce::Colours::red);
        showStatusMessage("unexpected health format");
        return;
    }

    juce::String status = obj->getProperty("status").toString();
    const bool ok = (bool)obj->getProperty("ok");

    if (status == "template_mode")
    {
        dariusConnected = false;
        updateDariusModelControlsEnabled();
        clearModelStatus();
        if (dariusUI)
            dariusUI->setConnectionStatus("not ready: template space", juce::Colours::orange);
        showStatusMessage("not ready: this space is a GPU template. duplicate it and select an L40s/A100-class runtime to use the API.", 8000);
    }
    else if (status == "gpu_unavailable")
    {
        dariusConnected = false;
        updateDariusModelControlsEnabled();
        clearModelStatus();
        if (dariusUI)
            dariusUI->setConnectionStatus("gpu not available", juce::Colours::red);
        showStatusMessage("GPU not visible - select a GPU runtime");
    }
    else if (ok && (status == "ready" || status == "initializing"))
    {
        dariusConnected = true;
        updateDariusModelControlsEnabled();
        const bool warmed = (bool)obj->getProperty("warmed");
        if (dariusUI)
            dariusUI->setConnectionStatus(warmed ? "ready" : "initializing", juce::Colours::green);
        showStatusMessage(warmed ? "darius backend ready" : "darius backend initializing");
        clearDariusSteeringAssets();
        fetchDariusConfig();
    }
    else
    {
        dariusConnected = false;
        updateDariusModelControlsEnabled();
        clearModelStatus();
        if (dariusUI)
            dariusUI->setConnectionStatus("unknown status: " + status, juce::Colours::red);
        showStatusMessage("darius backend reported: " + status);
    }
}




void Gary4juceAudioProcessorEditor::fetchDariusConfig()
{
    if (dariusBackendUrl.trim().isEmpty())
    {
        showStatusMessage("enter backend url first");
        return;
    }

    juce::String base = dariusBackendUrl.trim();
    if (!base.endsWith("/"))
        base += "/";
    const juce::String full = base + "model/config";
    const std::weak_ptr<std::atomic<bool>> asyncAlive = editorAsyncAlive;
    auto* editor = this;

    // Launch background fetch (same pattern as health)
    juce::Thread::launch([asyncAlive, editor, full]()
        {
            juce::URL url(full);

            std::unique_ptr<juce::InputStream> stream(ServiceRequests::open(url,
                juce::URL::InputStreamOptions(juce::URL::ParameterHandling::inAddress)
                .withConnectionTimeoutMs(10000) // 10s like health
            ));

            juce::String responseText;
            int statusCode = 0;

            if (auto* p = dynamic_cast<juce::WebInputStream*>(stream.get()))
            {
                // If createInputStream returns WebInputStream, we can read status
                statusCode = p->getStatusCode();
            }

            if (stream != nullptr)
                responseText = stream->readEntireStreamAsString();

            // Bounce back to main thread
            juce::MessageManager::callAsync([asyncAlive, editor, responseText, statusCode]()
                {
                    const auto alive = asyncAlive.lock();
                    if (alive == nullptr || !alive->load(std::memory_order_acquire))
                        return;

                    editor->handleDariusConfigResponse(responseText, statusCode);
                });
        });
}

void Gary4juceAudioProcessorEditor::handleDariusConfigResponse(const juce::String& responseText, int statusCode)
{
    if (responseText.isEmpty())
    {
        juce::String msg;
        if (statusCode == 0) msg = "failed to connect to /model/config";
        else if (statusCode >= 400) msg = "server error (HTTP " + juce::String(statusCode) + ") for /model/config";
        else msg = "empty response from /model/config";
        DBG(msg);
        showStatusMessage(msg, 4000);
        return;
    }

    // Parse JSON safely
    juce::var parsed;
    try
    {
        parsed = juce::JSON::parse(responseText);
    }
    catch (...)
    {
        showStatusMessage("invalid /model/config payload", 4000);
        DBG("Failed to parse /model/config JSON");
        return;
    }

    if (!parsed.isObject())
    {
        showStatusMessage("unexpected /model/config format", 4000);
        DBG("Config JSON is not an object");
        return;
    }

    // Keep it simple for now: stash & log some headline fields
    lastDariusConfig = parsed;
    updateDariusModelConfigUI();

    auto* obj = parsed.getDynamicObject();
    const auto size = obj->getProperty("size").toString();
    const auto repo = obj->getProperty("repo").toString();
    const auto selectedStep = obj->getProperty("selected_step").toString();
    const bool loaded = (bool)obj->getProperty("loaded");
    const bool warmed = (bool)obj->getProperty("warmup_done");

    DBG("[/model/config] size=" + size +
        " repo=" + (repo.isEmpty() ? "-" : repo) +
        " step=" + (selectedStep.isEmpty() ? "-" : selectedStep) +
        " loaded=" + juce::String(loaded ? "true" : "false") +
        " warmup=" + juce::String(warmed ? "true" : "false"));

    // Friendly, short status ping so we can see something in the UI for now
    showStatusMessage("config: " + size + (warmed ? " (warm)" : ""), 2500);

    fetchDariusAssetsStatus();
}

void Gary4juceAudioProcessorEditor::clearDariusSteeringAssets()
{
    dariusAssetsMeanAvailable = false;
    dariusAssetsCentroidCount = 0;
    dariusCentroidWeights.clear();

    if (dariusUI)
        dariusUI->setSteeringAssets(false, 0, {});
}

void Gary4juceAudioProcessorEditor::fetchDariusCheckpoints(const juce::String& repo, const juce::String& revision)
{
    if (dariusBackendUrl.trim().isEmpty())
    {
        showStatusMessage("enter backend url first");
        return;
    }

    juce::String base = dariusBackendUrl.trim();
    if (!base.endsWith("/"))
        base += "/";
    const juce::String endpoint = base + "model/checkpoints";
    const std::weak_ptr<std::atomic<bool>> asyncAlive = editorAsyncAlive;
    auto* editor = this;

    juce::Thread::launch([asyncAlive, editor, repo, revision, endpoint]()
        {
            juce::URL url(endpoint);
            // Add query parameters like the Swift service (repo_id, revision)
            url = url.withParameter("repo_id", repo)
                .withParameter("revision", revision);

            std::unique_ptr<juce::InputStream> stream(ServiceRequests::open(url,
                juce::URL::InputStreamOptions(juce::URL::ParameterHandling::inAddress)
                .withConnectionTimeoutMs(10000) // same 10s as health
            ));

            juce::String responseText;
            int statusCode = 0;
            if (auto* web = dynamic_cast<juce::WebInputStream*>(stream.get()))
                statusCode = web->getStatusCode();

            if (stream != nullptr)
                responseText = stream->readEntireStreamAsString();

            juce::MessageManager::callAsync([asyncAlive, editor, responseText, statusCode]()
                {
                    const auto alive = asyncAlive.lock();
                    if (alive == nullptr || !alive->load(std::memory_order_acquire))
                        return;

                    editor->handleDariusCheckpointsResponse(responseText, statusCode);
                });
        });
}

void Gary4juceAudioProcessorEditor::handleDariusCheckpointsResponse(const juce::String& responseText, int statusCode)
{
    if (responseText.isEmpty())
    {
        const juce::String msg = (statusCode == 0) ? "failed to fetch checkpoints" :
            (statusCode >= 400) ? "checkpoints error (HTTP " + juce::String(statusCode) + ")" :
            "empty checkpoints response";
        DBG(msg);
        showStatusMessage(msg, 3500);
        dariusIsFetchingCheckpoints = false;
        updateDariusModelControlsEnabled();
        return;
    }

    juce::var parsed;
    try { parsed = juce::JSON::parse(responseText); }
    catch (...)
    {
        showStatusMessage("invalid checkpoints payload", 3000);
        dariusIsFetchingCheckpoints = false;
        updateDariusModelControlsEnabled();
        return;
    }

    if (auto* obj = parsed.getDynamicObject())
    {
        dariusCheckpointSteps.clearQuick();
        if (auto stepsVar = obj->getProperty("steps"); stepsVar.isArray())
        {
            auto* arr = stepsVar.getArray();
            for (auto& v : *arr)
                dariusCheckpointSteps.add((int)v);
        }
        int latest = -1;
        if (obj->hasProperty("latest"))
            latest = (int)obj->getProperty("latest");

        dariusLatestCheckpoint = latest;

        dariusIsFetchingCheckpoints = false;
        updateDariusModelControlsEnabled();

        if (dariusUI)
        {
            dariusUI->setCheckpointSteps(dariusCheckpointSteps);
            dariusUI->setSelectedCheckpointStep(dariusSelectedStepStr);
        }

        DBG("[/model/checkpoints] steps=" + juce::String(dariusCheckpointSteps.size())
            + " latest=" + juce::String(dariusLatestCheckpoint));
        showStatusMessage("checkpoints: " + juce::String(dariusCheckpointSteps.size()), 2200);
    }
    else
    {
        showStatusMessage("unexpected checkpoints format", 3000);
        dariusIsFetchingCheckpoints = false;
        updateDariusModelControlsEnabled();
    }
}


void Gary4juceAudioProcessorEditor::updateDariusModelConfigUI()
{
    if (!dariusUI || !lastDariusConfig.isObject())
        return;

    auto* obj = lastDariusConfig.getDynamicObject();
    if (obj == nullptr)
        return;

    const auto size = obj->getProperty("size").toString();
    const auto repo = obj->getProperty("repo").toString();
    const auto step = obj->getProperty("selected_step").toString();
    const bool loaded = (bool)obj->getProperty("loaded");
    const bool warm = (bool)obj->getProperty("warmup_done");

    if (warm && (dariusIsWarming || dariusIsApplying))
    {
        dariusIsApplying = false;
        dariusIsWarming = false;
        dariusUI->stopWarmDots();
        updateDariusModelControlsEnabled();
        showStatusMessage("Model ready (prewarmed)", 2200);
    }

    dariusUI->setModelStatus(size, repo, step, loaded, warm);
}


// MODEL SELECT

void Gary4juceAudioProcessorEditor::startWarmDots()
{
    if (dariusUI)
        dariusUI->startWarmDots();

}


void Gary4juceAudioProcessorEditor::stopWarmDots()
{
    if (dariusUI)
        dariusUI->stopWarmDots();

}



void Gary4juceAudioProcessorEditor::syncDariusRepoFromField()
{
    if (!dariusUI)
        return;

    auto repo = dariusUI->getFinetuneRepo().trim();
    if (repo.isEmpty())
        repo = "thepatch/magenta-ft";

    dariusFinetuneRepo = repo;
    dariusUI->setFinetuneRepo(dariusFinetuneRepo);
}

void Gary4juceAudioProcessorEditor::beginDariusApplyAndWarm()
{
    if (!dariusConnected || !dariusUI)
        return;

    clearDariusSteeringAssets();

    dariusIsApplying = true;
    dariusUI->startWarmDots();
    updateDariusModelControlsEnabled();

    postDariusSelect(makeDariusSelectApplyRequest());
}


void Gary4juceAudioProcessorEditor::postDariusSelect(const juce::var& requestObj)
{
    if (!requestObj.isObject())
    {
        showStatusMessage("invalid select request", 2500);
        return;
    }
    if (dariusBackendUrl.trim().isEmpty())
    {
        showStatusMessage("enter backend url first");
        return;
    }

    juce::String base = dariusBackendUrl.trim();
    if (!base.endsWith("/"))
        base += "/";
    const juce::String endpoint = base + "model/select";
    const juce::String jsonString = juce::JSON::toString(requestObj);
    const std::weak_ptr<std::atomic<bool>> asyncAlive = editorAsyncAlive;
    auto* editor = this;

    juce::Thread::launch([asyncAlive, editor, endpoint, jsonString]()
        {
            juce::URL url(endpoint);
            juce::URL postUrl = url.withPOSTData(jsonString);

            juce::String responseText;
            int statusCode = 0;

            try
            {
                auto options = juce::URL::InputStreamOptions(juce::URL::ParameterHandling::inAddress)
                    .withConnectionTimeoutMs(180000)
                    .withExtraHeaders("Content-Type: application/json");

                auto stream = ServiceRequests::open(postUrl, options);

                if (auto* web = dynamic_cast<juce::WebInputStream*>(stream.get()))
                    statusCode = web->getStatusCode();

                if (stream != nullptr)
                    responseText = stream->readEntireStreamAsString();
            }
            catch (const std::exception& e)
            {
                DBG("select exception: " + juce::String(e.what()));
            }

            juce::MessageManager::callAsync([asyncAlive, editor, responseText, statusCode]()
                {
                    const auto alive = asyncAlive.lock();
                    if (alive == nullptr || !alive->load(std::memory_order_acquire))
                        return;

                    editor->handleDariusSelectResponse(responseText, statusCode);
                });
        });
}

juce::var Gary4juceAudioProcessorEditor::makeDariusSelectApplyRequest()
{
    // Determine size target. If you already added a size picker, read it; otherwise default.
    juce::String size = "large";
    if (lastDariusConfig.isObject())
        if (auto* o = lastDariusConfig.getDynamicObject())
            if (!o->getProperty("size").toString().isEmpty())
                size = o->getProperty("size").toString();

    // Step logic: base model => "none"; finetune => dariusSelectedStepStr or "latest"
    juce::String stepStr;
    if (dariusUseBaseModel) stepStr = "none";
    else stepStr = (dariusSelectedStepStr.isNotEmpty() ? dariusSelectedStepStr : "latest");

    // Ensure the repo string is synced from the field
    syncDariusRepoFromField();
    const juce::String repo = dariusUseBaseModel ? juce::String() : dariusFinetuneRepo;
    const juce::String revision = dariusUseBaseModel ? juce::String() : dariusFinetuneRevision;

    auto o = new juce::DynamicObject();
    o->setProperty("size", size);
    if (!dariusUseBaseModel) {
        o->setProperty("repo_id", repo);
        o->setProperty("revision", revision);
        o->setProperty("assets_repo_id", repo);
    }
    o->setProperty("step", stepStr);
    o->setProperty("sync_assets", !dariusUseBaseModel); // match Swift default; adjust if you add a toggle
    o->setProperty("prewarm", true);                    // ← key UX: run synchronous warmup server-side
    o->setProperty("stop_active", true);
    o->setProperty("dry_run", false);

    return juce::var(o);
}


void Gary4juceAudioProcessorEditor::handleDariusSelectResponse(const juce::String& responseText, int statusCode)
{
    if (responseText.isEmpty())
    {
        // Likely a client timeout while server is still warming. Keep UX optimistic and poll.
        DBG("select: empty/timeout response; continuing to poll /model/config");
        // Mark POST phase done, enter warm polling
        dariusIsApplying = false;
        dariusIsWarming = true;
        updateDariusModelControlsEnabled();
        startDariusWarmPolling(0);
        return;
    }

    juce::var parsed;
    try { parsed = juce::JSON::parse(responseText); }
    catch (...) { showStatusMessage("invalid select response", 3500); return; }

    lastDariusSelectResp = parsed;

    bool ok = false, dryRun = false, warmDone = false;
    if (auto* obj = parsed.getDynamicObject())
    {
        ok = (bool)obj->getProperty("ok");
        dryRun = (bool)obj->getProperty("dry_run");
        warmDone = (bool)obj->getProperty("warmup_done"); // server returns this when prewarm=true
    }

    // Old UI messages (keep if you like)
    if (!ok) { showStatusMessage(dryRun ? "validation failed" : "select failed", 3500); }

    // Refresh snapshot
    fetchDariusConfig();
    fetchDariusAssetsStatus();

    // NEW: finish-or-poll flow
    onDariusApplyFinished(ok, warmDone);
}

void Gary4juceAudioProcessorEditor::onDariusApplyFinished(bool ok, bool warmAlready)
{
    // We are done with the POST
    dariusIsApplying = false;

    if (!ok)
    {
        // Fail → spinner off, controls back
        dariusIsWarming = false;
        stopWarmDots();
        updateDariusModelControlsEnabled();
        return;
    }

    // If server reports warmed (prewarm finished), we're done
    if (warmAlready)
    {
        dariusIsWarming = false;
        stopWarmDots();
        updateDariusModelControlsEnabled();
        showStatusMessage("Model ready (prewarmed)", 2200);
        return;
    }

    // Otherwise, poll /model/config until warmup_done==true
    dariusIsWarming = true;
    updateDariusModelControlsEnabled();
    startDariusWarmPolling(0);
}

void Gary4juceAudioProcessorEditor::startDariusWarmPolling(int attempt)
{
    // Re-fetch config; the select handler already did one fetch, but we keep polling.
    fetchDariusConfig();

    // Inspect the latest snapshot after a short delay (let network return)
    juce::Component::SafePointer<Gary4juceAudioProcessorEditor> safeThis(this);
    juce::Timer::callAfterDelay(300, [safeThis, attempt]()
        {
            if (safeThis == nullptr)
                return;

            bool warmed = false;
            if (safeThis->lastDariusConfig.isObject())
            {
                if (auto* o = safeThis->lastDariusConfig.getDynamicObject())
                    warmed = (bool)o->getProperty("warmup_done");
            }

            if (warmed)
            {
                safeThis->dariusIsWarming = false;
                safeThis->stopWarmDots();
                safeThis->updateDariusModelControlsEnabled();
                safeThis->showStatusMessage("Model ready (prewarmed)", 2200);
                safeThis->updateDariusModelConfigUI();
                return;
            }

            // Keep polling up to ~20 seconds (e.g., 40 * 500ms)
            if (attempt >= 40)
            {
                // Give up gracefully but leave UI enabled
                safeThis->dariusIsWarming = false;
                safeThis->stopWarmDots();
                safeThis->updateDariusModelControlsEnabled();
                safeThis->showStatusMessage("Still warming... try again or check backend logs", 3000);
                return;
            }

            // Schedule another tick
            juce::Timer::callAfterDelay(500, [safeThis, attempt]() {
                if (safeThis != nullptr)
                    safeThis->startDariusWarmPolling(attempt + 1);
            });
        });
}



void Gary4juceAudioProcessorEditor::updateDariusModelControlsEnabled()
{
    if (!dariusUI)
        return;

    dariusUI->setConnected(dariusConnected);
    dariusUI->setUsingBaseModel(dariusUseBaseModel);
    dariusUI->setIsFetchingCheckpoints(dariusIsFetchingCheckpoints);
    dariusUI->setApplyInProgress(dariusIsApplying);
    dariusUI->setWarmInProgress(dariusIsWarming);
    dariusUI->setSelectedCheckpointStep(dariusSelectedStepStr);
}

void Gary4juceAudioProcessorEditor::setupAceMusicUI()
{
    aceMusicUI = std::make_unique<YueyUI>(YueyUI::Model::AceMusic);
    auto& ui = *aceMusicUI;
    ui.setIsStandalone(juce::JUCEApplicationBase::isStandaloneApp());
    if (!juce::JUCEApplicationBase::isStandaloneApp() && audioProcessor.getCurrentBPM() > 0.0)
        ui.setBpm(audioProcessor.getCurrentBPM());
    ui.setAudioSourceRecording(transformRecording);
    restoreAceMusicState(pendingAceMusicState);
    pendingAceMusicState = juce::var();
    addChildComponent(ui);

    ui.onLayoutHeightChanged = [this]()
    {
        if (currentTab == ModelTab::Carey && careyShowsAceMusic && usingWideLayout())
        {
            resized();
            repaint();
        }
    };
    ui.onSubTabChanged = [this](YueyUI::SubTab)
    {
        updateAceMusicEnablementSnapshot();
        persistEditorState();
    };
    ui.onContinuationMethodChanged = [this](YueyUI::ContinuationMethod) { persistEditorState(); };
    ui.onPromptChanged = [this](YueyUI::SubTab, const juce::String& text) { setAceMusicPrompt(text); };
    ui.onLyricsChanged = [this](const juce::String& text) { setSharedLyrics(text); };
    ui.onLyricsLanguageChanged = [this](const juce::String& code) { setSharedLyricsLanguage(code); };
    ui.onAudioSourceChanged = [this](bool useRecording) { setTerryAudioSource(useRecording); };
    ui.onPlanningChanged = [this]()
    {
        // The tempo and meter the midi score is written at may have just changed.
        if (aceMusicUI->getMidiSourceSelected())
            refreshYueyMidi();
        persistEditorState();
    };
    ui.onMidiSourceChanged = [this](bool)
    {
        refreshYueyMidi();
        persistEditorState();
    };
    ui.onMidiFile = [this](YueyUI::MidiLane lane, const juce::File& file) { loadYueyMidiFile(lane, file); };
    ui.onMidiCleared = [this](YueyUI::MidiLane lane) { clearYueyMidi(lane); };
    ui.onDice = [this](YueyUI::SubTab tab)
    {
        // Create has its own instrumental toggle; remix and continue share one.
        const bool instrumental = tab == YueyUI::SubTab::Create ? aceMusicUI->getCreateInstrumental()
                                                                : aceMusicUI->getRemixInstrumental();
        setAceMusicPrompt(ace_music_prompts::pick(instrumental, aceMusicUI->getCreatePrompt(),
                                                  juce::Random::getSystemRandom()));
        persistEditorState();
    };
    ui.onCreate = [this]() { sendToAceMusic(); };
    ui.onRemix = [this]() { sendToAceMusic(); };
    ui.onContinue = [this]() { sendToAceMusic(); };
}

void Gary4juceAudioProcessorEditor::setSharedLyrics(const juce::String& text)
{
    currentCareyLyrics = text;
    audioProcessor.setCareyLyrics(text);
    if (careyUI)
        careyUI->setLyricsText(text);
    for (auto* ui : { yueyUI.get(), aceMusicUI.get() })
        if (ui != nullptr)
            ui->setLyricsText(text);
}

void Gary4juceAudioProcessorEditor::setSharedLyricsLanguage(const juce::String& code)
{
    currentCareyLanguage = code;
    audioProcessor.setCareyLanguage(code);
    if (careyUI)
        careyUI->setLyricsLanguage(code);
    if (aceMusicUI)
        aceMusicUI->setLyricsLanguage(code);
}

void Gary4juceAudioProcessorEditor::showCareySubTab(bool showCarey)
{
    careySubTabStep.setVisible(showCarey);
    careySubTabMusic.setVisible(showCarey);
    aceMusicHelpButton.setVisible(showCarey && careyShowsAceMusic);
    careySubTabStep.setButtonStyle(careyShowsAceMusic ? CustomButton::ButtonStyle::Inactive
                                                    : CustomButton::ButtonStyle::Standard);
    careySubTabMusic.setButtonStyle(careyShowsAceMusic ? CustomButton::ButtonStyle::Standard
                                                     : CustomButton::ButtonStyle::Inactive);
    if (careyUI)
        careyUI->setVisibleForTab(showCarey && !careyShowsAceMusic);
    if (aceMusicUI)
        aceMusicUI->setVisibleForTab(showCarey && careyShowsAceMusic);
}

void Gary4juceAudioProcessorEditor::switchDariusSubTab(DariusSubTab sub)
{
    if (dariusSubTab == sub && currentTab == ModelTab::Darius)
        return;
    dariusSubTab = sub;
    if (currentTab != ModelTab::Darius)
    {
        switchToTab(ModelTab::Darius);
        return;
    }
    showDariusSubTab(true);
    updateLanePanel(); // lays out too: MRT2 may have its lanes open
    repaint();
    persistEditorState();
}

void Gary4juceAudioProcessorEditor::showDariusSubTab(bool showDarius)
{
    const bool mrt3 = dariusSubTab == DariusSubTab::MRT3;
    const bool mrt2 = dariusSubTab == DariusSubTab::MRT2;
    const bool mrt1 = dariusSubTab == DariusSubTab::MRT1;
    dariusSubTabMRT3.setVisible(showDarius);
    dariusSubTabMRT2.setVisible(showDarius);
    dariusSubTabMRT1.setVisible(showDarius);
    updateDariusSubTabStates();
    if (dariusMrt3UI)
    {
        dariusMrt3UI->setVisibleForTab(showDarius && mrt3);
        if (showDarius && mrt3)
            updateDariusMrt3Status();
    }
    if (dariusMrt2UI)
    {
        dariusMrt2UI->setVisibleForTab(showDarius && mrt2);
        if (showDarius && mrt2)
        {
            updateDariusMrt2Status();
            checkDariusMrt2Models();
        }
    }
    if (dariusUI)
    {
        dariusUI->setVisible(showDarius && mrt1);
        // Only fetch when showing MRT1 (avoid needless calls otherwise)
        if (showDarius && mrt1)
            fetchDariusAssetsStatus();
    }
}

void Gary4juceAudioProcessorEditor::updateDariusSubTabStates()
{
    dariusSubTabMRT3.setButtonStyle(dariusSubTab == DariusSubTab::MRT3
        ? CustomButton::ButtonStyle::Darius : CustomButton::ButtonStyle::Inactive);
    dariusSubTabMRT2.setButtonStyle(dariusSubTab == DariusSubTab::MRT2
        ? CustomButton::ButtonStyle::Darius : CustomButton::ButtonStyle::Inactive);
    dariusSubTabMRT1.setButtonStyle(dariusSubTab == DariusSubTab::MRT1
        ? CustomButton::ButtonStyle::Darius : CustomButton::ButtonStyle::Inactive);
    dariusSubTabMRT3.setTooltip(!audioProcessor.getIsUsingLocalhost()
        ? juce::String("magenta-realtime 3 on the remote backend")
        : !localDariusOnline ? "MRT3 " + getLocalServiceLabel(ServiceType::Darius) + " offline"
        : juce::String("magenta-realtime 3, run by gary4local"));
    dariusSubTabMRT2.setTooltip(!audioProcessor.getIsUsingLocalhost()
        ? juce::String("magenta-realtime 2 needs gary4local")
        : !localDariusOnline ? "MRT2 " + getLocalServiceLabel(ServiceType::Darius) + " offline"
        : juce::String("magenta-realtime 2, run by gary4local"));
}

void Gary4juceAudioProcessorEditor::updateDariusMrt3Status()
{
    if (!dariusMrt3UI)
        return;

    // MRT3 runs on the remote backend or in gary4local, on this computer or on the
    // one gary4juce is paired with. Only gary4local has a health to watch here: the
    // remote one says it is down when a render is submitted.
    if (!audioProcessor.getIsUsingLocalhost())
    {
        dariusMrt3UI->setServerStatus({}, {});
        return;
    }
    const auto location = getLocalServiceLabel(ServiceType::Darius);
    juce::String problem;
    if (!localDariusOnline)
        problem = "start darius in gary4local (" + location + ")";
    dariusMrt3UI->setServerStatus(problem, location);
}

void Gary4juceAudioProcessorEditor::updateDariusMrt2Status()
{
    if (!dariusMrt2UI)
        return;
    if (!audioProcessor.getIsUsingLocalhost())
    {
        dariusMrt2UI->setServerStatus("MRT2 isn't on the remote backend yet - switch to localhost", {});
        return;
    }
    const auto location = getLocalServiceLabel(ServiceType::Darius);
    juce::String problem;
    if (!localDariusOnline)
        problem = "start darius in gary4local (" + location + ")";
    else if (dariusMrt2Models == DariusMrt2Models::Unknown)
        problem = "checking for MRT2 models...";
    else if (dariusMrt2Models == DariusMrt2Models::Unsupported)
        problem = "MRT2 needs a newer darius - update gary4local";
    else if (dariusMrt2Models == DariusMrt2Models::None)
        problem = "darius has no MRT2 model yet";
    dariusMrt2UI->setServerStatus(problem, location);
}

bool Gary4juceAudioProcessorEditor::dariusLanePanelShown() const
{
    return stemsPanel == nullptr && dariusLaneEditor != nullptr && dariusMrt2UI->getStyles().getLanes().open
        && currentTab == ModelTab::Darius && dariusSubTab == DariusSubTab::MRT2;
}

void Gary4juceAudioProcessorEditor::updateDariusLaneTimeline()
{
    const auto& meter = dariusMrt2UI->getMeter();
    dariusLaneEditor->setTimeline(dariusMrt2UI->getRangeSeconds(), meter.bpm, meter.beatsPerBar);
    const bool playing = isPlayingOutput && activePlaybackSource == PlaybackSource::Output;
    dariusLaneEditor->setPlayhead(playing ? currentPlaybackPosition : -1.0);
}

void Gary4juceAudioProcessorEditor::checkDariusMrt2Models()
{
    if (!dariusMrt2UI || !audioProcessor.getIsUsingLocalhost() || !localDariusOnline
        || dariusMrt2CheckInFlight.exchange(true))
        return;
    const juce::URL health(getServiceUrl(ServiceType::Darius, "/health"));
    const std::weak_ptr<std::atomic<bool>> asyncAlive = editorAsyncAlive;
    auto* editor = this;
    juce::Thread::launch([asyncAlive, editor, health]()
    {
        int status = 0;
        juce::var reply;
        try { reply = DariusRender::getJson(health, 5000, status); }
        catch (...) {}
        juce::MessageManager::callAsync([asyncAlive, editor, status, reply]()
        {
            const auto alive = asyncAlive.lock();
            if (alive == nullptr || !alive->load(std::memory_order_acquire))
                return;
            editor->dariusMrt2CheckInFlight.store(false);
            if (status != 200 || !reply.isObject())
                return; // the next poll asks again
            const auto models = reply.getProperty("generateModels", {});
            const auto* list = models.getArray();
            editor->dariusMrt2Models = list == nullptr ? DariusMrt2Models::Unsupported
                                     : list->isEmpty() ? DariusMrt2Models::None : DariusMrt2Models::Ready;
            editor->dariusMrt2UI->setModels(models);
            editor->dariusMrt2UI->setAudioProblem(
                !reply.hasProperty("transcribes") ? "using audio needs a newer darius - update gary4local"
                : !static_cast<bool>(reply["transcribes"]) ? "add the audio tools to darius in gary4local first" : "");
            editor->dariusMaxSeconds = juce::jlimit(1, 600, static_cast<int>(reply.getProperty("maxSeconds", 600)));
            editor->dariusMrt2UI->setServerLimits(editor->dariusMaxSeconds, static_cast<bool>(reply["styleCurves"]));
            editor->updateDariusMrt2Status();
        });
    });
}













// GENERATION STUFF


































// Generation: which file to upload to /generate
juce::String Gary4juceAudioProcessorEditor::getGenAudioFilePath() const
{
    const bool useRec = audioProcessor.getTransformRecording(); // shared Terry flag
    const auto audioFile = useRec ? getGaryBufferFile() : getGaryOutputFile();
    DBG("darius generate path: " + audioFile.getFullPathName());
    return audioFile.getFullPathName();
}

juce::String Gary4juceAudioProcessorEditor::centroidWeightsCSV() const
{
    juce::StringArray arr;
    if (dariusUI)
    {
        auto weights = dariusUI->getCentroidWeights();
        arr.ensureStorageAllocated((int)weights.size());
        for (double v : weights)
            arr.add(juce::String(v, 4));
        const_cast<Gary4juceAudioProcessorEditor*>(this)->dariusCentroidWeights = weights;
    }
    else
    {
        for (double v : dariusCentroidWeights)
            arr.add(juce::String(v, 4));
    }
    return arr.joinIntoString(",");
}



void Gary4juceAudioProcessorEditor::onClickGenerate()
{
    if (genIsGenerating)
        return;

    if (!ensureGaryDataDirectoryAvailable())
        return;

    if (dariusBackendUrl.trim().isEmpty())
    {
        showStatusMessage("enter backend url first");
        return;
    }

    const juce::File loopFile(getGenAudioFilePath());
    if (!loopFile.existsAsFile())
    {
        showStatusMessage("no loop audio found (record or render first)");
        return;
    }

    genIsGenerating = true;
    if (dariusUI)
        dariusUI->setGenerating(true);

    isGenerating = true;
    generationProgress = 0;
    updateAllGenerationButtonStates();

    postDariusGenerate();
}

void Gary4juceAudioProcessorEditor::onClickDariusMrt3Generate()
{
    if (dariusRendering || isGenerating || !dariusMrt3UI)
        return;
    if (!ensureGaryDataDirectoryAvailable())
        return;
    updateDariusMrt3Status();
    if (audioProcessor.getIsUsingLocalhost() && !localDariusOnline)
    {
        showStatusMessage("start darius in gary4local first");
        return;
    }

    const juce::File source(getGenAudioFilePath());
    if (!source.existsAsFile())
    {
        showStatusMessage("no audio to accompany (record or render first)");
        return;
    }
    postDariusAccompaniment(source);
}

void Gary4juceAudioProcessorEditor::postDariusAccompaniment(const juce::File& source)
{
    const bool remote = !audioProcessor.getIsUsingLocalhost();
    const auto base = getServiceUrl(ServiceType::Darius, {});
    const auto endpoint = juce::URL(getServiceUrl(ServiceType::Darius, "/render"));
    const auto request = DariusRender::settings(dariusMrt3UI->getRole(), dariusMrt3UI->getStyles(),
                                                dariusMrt3UI->getPrimeBars(),
                                                audioProcessor.getDariusBeatBpm(), audioProcessor.getDariusBeatsPerBar());
    if (auto* settings = request.getDynamicObject())
        dariusMrt3UI->addSoundSettings(*settings);
    runDariusRender("accompaniment", request,
        [remote, base, endpoint, source, request](const DariusReport& report, const std::function<bool()>& abandoned)
        {
            return remote ? DariusRender::renderRemote(base, source, request, report, abandoned)
                          : DariusRender::render(endpoint, source, request);
        });
}

void Gary4juceAudioProcessorEditor::onClickDariusMrt2Generate()
{
    if (dariusRendering || isGenerating || !dariusMrt2UI || !dariusMrt2UI->canGenerate())
        return;
    if (!ensureGaryDataDirectoryAvailable())
        return;

    const auto from = dariusMrt2UI->getSource();
    const auto source = from == DariusMrt2UI::Source::Recording ? getGaryBufferFile() : getGaryOutputFile();
    if (from != DariusMrt2UI::Source::Midi && !source.existsAsFile())
    {
        showStatusMessage("no audio to take notes from (record or render first)");
        return;
    }
    const auto request = dariusMrt2UI->makeRequest();
    const auto endpoint = juce::URL(getServiceUrl(ServiceType::Darius, "/generate"));
    if (from == DariusMrt2UI::Source::Midi)
    {
        runDariusRender("generation", request, [endpoint, request](const DariusReport&, const std::function<bool()>&)
        {
            return DariusRender::generate(endpoint, request);
        });
        return;
    }

    const auto transcriber = juce::URL(getServiceUrl(ServiceType::Darius, "/transcribe"));
    const auto name = juce::String(from == DariusMrt2UI::Source::Recording ? "recording" : "output");
    runDariusRender("generation", request,
        [endpoint, transcriber, request, source, name, heard = dariusHeard, maxSeconds = dariusMaxSeconds]
        (const DariusReport& report, const std::function<bool()>& abandoned)
        {
            DariusRender::Result result;
            const auto bpm = static_cast<double>(request["bpm"]);
            const auto key = source.getFullPathName() + "|" + juce::String(source.getLastModificationTime().toMilliseconds())
                + "|" + juce::String(source.getSize()) + "|" + juce::String(bpm, 6) + "|" + juce::String(maxSeconds);
            juce::var notes;
            {
                const juce::ScopedLock lock(heard->lock);
                if (heard->key == key) notes = heard->notes;
            }
            if (notes.isVoid())
            {
                report(-1, "writing out the notes in your " + name + "...");
                const auto next = DariusRender::transcribe(transcriber, source, bpm, maxSeconds);
                if (next.error.isNotEmpty())
                {
                    result.status = next.status;
                    result.error = next.error;
                    return result;
                }
                notes = next.notes;
                const juce::ScopedLock lock(heard->lock);
                heard->key = key;
                heard->notes = notes;
            }
            const auto complete = DariusRender::addHeard(request, notes);
            if (complete.isVoid())
            {
                const auto parts = request["parts"].toString();
                result.error = "darius heard no " + (parts == "both" ? juce::String("melody or chords") : parts) + " in your " + name;
                return result;
            }
            if (abandoned())
                return result;
            report(-1, "playing " + juce::String(complete["notes"].size()) + " notes from your " + name + "...");
            result = DariusRender::generate(endpoint, complete);
            result.truncatedSeconds = notes["trimmedTo"];
            return result;
        });
}

void Gary4juceAudioProcessorEditor::runDariusRender(const juce::String& operation, const juce::var& request, DariusWork work)
{
    const bool remote = !audioProcessor.getIsUsingLocalhost();
    isGenerating = true;
    dariusRendering = true;
    setActiveOp(ActiveOp::DariusGenerate);
    generationProgress = 0;
    targetProgress = 0;
    lastKnownProgress = 0;
    smoothProgressAnimation = false;
    if (dariusMrt3UI)
        dariusMrt3UI->setGenerating(true);
    if (dariusMrt2UI)
        dariusMrt2UI->setGenerating(true);
    updateAllGenerationButtonStates();

    const auto generationToken = beginGenerationAsyncWork();
    captureGenerationRequest(generationToken, "darius", operation, request);
    const std::weak_ptr<std::atomic<bool>> asyncAlive = editorAsyncAlive;
    auto* editor = this;
    const auto rendering = std::make_shared<std::atomic<bool>>(true);

    // Shows a render's percent, which never goes back, and any status line.
    const auto report = [asyncAlive, editor, generationToken](int percent, const juce::String& status)
    {
        juce::MessageManager::callAsync([asyncAlive, editor, generationToken, percent, status]()
        {
            const auto alive = asyncAlive.lock();
            if (alive == nullptr || !alive->load(std::memory_order_acquire)
                || !editor->isGenerationAsyncWorkCurrent(generationToken)
                || !editor->dariusRendering)
                return;
            if (status.isNotEmpty())
                editor->showStatusMessage(status, 5000);
            // 100% waits for the audio to arrive and be saved.
            const int clamped = juce::jmin(99, percent);
            if (clamped <= editor->targetProgress)
                return;
            editor->lastKnownProgress = editor->generationProgress;
            editor->targetProgress = clamped;
            editor->smoothProgressAnimation = true;
        });
    };

    // A local render answers only when it's done. Meanwhile darius reports the
    // render's progress in /health, so poll that for the progress bar. The remote
    // render is a job whose polls carry its progress instead.
    if (!remote)
    {
        const auto health = juce::URL(getServiceUrl(ServiceType::Darius, "/health"));
        juce::Thread::launch([health, rendering, report]()
        {
            while (rendering->load())
            {
                int status = 0;
                const auto options = juce::URL::InputStreamOptions(juce::URL::ParameterHandling::inAddress)
                    .withConnectionTimeoutMs(2000)
                    .withStatusCode(&status);
                const auto stream = ServiceRequests::open(health, options);
                const auto progress = stream != nullptr && status == 200
                    ? juce::JSON::parse(stream->readEntireStreamAsString()).getProperty("progress", {}) : juce::var();
                if (progress.isObject() && rendering->load())
                    report(juce::jmax(0, static_cast<int>(progress.getProperty("percent", 0))), {});
                for (int i = 0; i < 10 && rendering->load(); ++i)
                    juce::Thread::sleep(50);
            }
        });
    }

    juce::Thread::launch([asyncAlive, editor, generationToken, report, rendering, work = std::move(work)]()
    {
        DariusRender::Result result;
        try
        {
            const auto abandoned = [asyncAlive]
            {
                const auto alive = asyncAlive.lock();
                return alive == nullptr || !alive->load(std::memory_order_acquire);
            };
            result = work(report, abandoned);
        }
        catch (const std::exception& e)
        {
            DBG("darius render: " + juce::String(e.what()));
            result.error = "darius render failed";
        }
        rendering->store(false);
        juce::MessageManager::callAsync([asyncAlive, editor, generationToken, result = std::move(result)]()
        {
            const auto alive = asyncAlive.lock();
            if (alive == nullptr || !alive->load(std::memory_order_acquire)
                || !editor->isGenerationAsyncWorkCurrent(generationToken))
                return;

            if (result.status == 401)
                editor->reportPairingTokenRejected();
            auto response = std::make_unique<juce::DynamicObject>();
            response->setProperty("primed_frames", result.primedFrames);
            const bool saved = result.error.isEmpty()
                && editor->saveGeneratedAudio(result.wav, juce::var(response.release()));
            if (!saved)
                editor->showStatusMessage(result.error.isNotEmpty() ? result.error : "could not save the darius WAV");
            else if (result.truncatedSeconds > 0)
                editor->showStatusMessage("darius accompanied the first " + juce::String(result.truncatedSeconds)
                                          + " seconds (its limit)", 6000);
            editor->finishDariusRender(saved);
        });
    });
}

void Gary4juceAudioProcessorEditor::finishDariusRender(bool success)
{
    dariusRendering = false;
    if (dariusMrt3UI)
        dariusMrt3UI->setGenerating(false);
    if (dariusMrt2UI)
        dariusMrt2UI->setGenerating(false);
    isGenerating = false;
    generationProgress = success ? 100 : 0;
    setActiveOp(ActiveOp::None);
    updateAllGenerationButtonStates();
    resized();
    repaint();
}


juce::URL Gary4juceAudioProcessorEditor::makeGenerateURL(const juce::String& requestId) const
{
    juce::String base = dariusBackendUrl.trim();
    if (!base.endsWith("/")) base += "/";
    juce::URL url(base + "generate");

    const juce::File originalFile(getGenAudioFilePath());
    const double bpm = dariusUI ? dariusUI->getBpm() : audioProcessor.getCurrentBPM();
    const int    beatsPerBar = 4;

    // NEW: trim to whole bars AND ≤ maxSeconds (only writes a copy when needed)
    const double maxSeconds = 9.9; // MRT wants <10s context
    juce::File uploadFile = makeBarAlignedMaxSecondsCopy(originalFile, bpm, beatsPerBar, maxSeconds);

    // Defensive fallback
    if (!uploadFile.existsAsFile() || uploadFile.getSize() <= 0)
        uploadFile = originalFile;

    DBG("Generate upload: " + uploadFile.getFullPathName()
        + " (" + juce::String((int)uploadFile.getSize()) + " bytes)");

    url = url.withFileToUpload("loop_audio", uploadFile, "audio/wav");

    const int bars = dariusUI ? dariusUI->getBars() : 4;
    const juce::String styles = dariusUI ? dariusUI->getStylesCSV() : juce::String();
    const juce::String styleWeights = dariusUI ? dariusUI->getStyleWeightsCSV() : juce::String();
    const double loopInfluence = dariusUI ? dariusUI->getLoopInfluence() : 0.5;
    const double guidance = dariusUI ? dariusUI->getGuidance() : 5.0;
    const double temperature = dariusUI ? dariusUI->getTemperature() : 1.2;
    const int topK = dariusUI ? dariusUI->getTopK() : 40;

    url = url
        .withParameter("bpm", juce::String(bpm, 3))
        .withParameter("bars", juce::String(bars))
        .withParameter("beats_per_bar", "4")
        .withParameter("styles", styles)
        .withParameter("style_weights", styleWeights)
        .withParameter("loop_weight", juce::String(loopInfluence, 3))
        .withParameter("guidance_weight", juce::String(guidance, 3))
        .withParameter("temperature", juce::String(temperature, 3))
        .withParameter("topk", juce::String(topK))
        .withParameter("loudness_mode", "none")
        .withParameter("loudness_headroom_db", "1.0")
        .withParameter("intro_bars_to_drop", "0")
        .withParameter("request_id", requestId);

    if (genAssetsAvailable())
    {
        if (dariusAssetsMeanAvailable && dariusUI)
            url = url.withParameter("mean", juce::String(dariusUI->getMean(), 4));

        if (dariusAssetsCentroidCount > 0 && dariusUI)
            url = url.withParameter("centroid_weights", centroidWeightsCSV());
    }

    return url;
}


void Gary4juceAudioProcessorEditor::postDariusGenerate()
{
    // Create request_id and start polling immediately so UI shows 0%
    const juce::String reqId = juce::Uuid().toString();
    startDariusProgressPoll(reqId);

    // mark UI busy state (reuse your existing flags)
    isGenerating = true;
    genIsGenerating = true;
    setActiveOp(ActiveOp::DariusGenerate);
    generationProgress = 0;
    targetProgress = 0;
    lastKnownProgress = 0;
    smoothProgressAnimation = false;
    if (dariusUI) dariusUI->setGenerating(true);

    // Build the URL with request_id included
    juce::URL url = makeGenerateURL(reqId);
    const auto generationToken = beginGenerationAsyncWork();
    auto metadataRequest = juce::DynamicObject::Ptr(new juce::DynamicObject());
    for (int i = 0; i < url.getParameterNames().size(); ++i)
        metadataRequest->setProperty(url.getParameterNames()[i], url.getParameterValues()[i]);
    captureGenerationRequest(generationToken, "darius", "generate", juce::var(metadataRequest.get()));

    // Fire the POST on a worker thread
    const std::weak_ptr<std::atomic<bool>> asyncAlive = editorAsyncAlive;
    auto* editor = this;

    juce::Thread::launch([asyncAlive, editor, generationToken, url]()
        {
            juce::String responseText;
            int statusCode = 0;

            try
            {
                auto options = juce::URL::InputStreamOptions(juce::URL::ParameterHandling::inPostData)
                    .withHttpRequestCmd("POST")
                    .withConnectionTimeoutMs(180000);

                auto stream = ServiceRequests::open(url, options);

                if (auto* web = dynamic_cast<juce::WebInputStream*>(stream.get()))
                    statusCode = web->getStatusCode();

                if (stream != nullptr)
                    responseText = stream->readEntireStreamAsString();
            }
            catch (const std::exception& e)
            {
                DBG("generate exception: " + juce::String(e.what()));
            }

            juce::MessageManager::callAsync([asyncAlive, editor, generationToken, responseText, statusCode]()
                {
                    const auto alive = asyncAlive.lock();
                    if (alive == nullptr || !alive->load(std::memory_order_acquire))
                        return;

                    if (!editor->isGenerationAsyncWorkCurrent(generationToken)) return;
                    editor->handleDariusGenerateResponse(responseText, statusCode);
                });
        });
}


void Gary4juceAudioProcessorEditor::handleDariusGenerateResponse(const juce::String& responseText, int statusCode)
{
    auto finish = [this]()
        {
            stopDariusProgressPoll();            // <-- ensure we stop polling

            genIsGenerating = false;
            if (dariusUI) dariusUI->setGenerating(false);

            isGenerating = false;

            // snap to 100 on success; on error we’ll reset below
            // (if you prefer, leave whatever the poller last reported)
            updateAllGenerationButtonStates();
            resized();
            repaint();
        };

    if (responseText.isEmpty())
    {
        showStatusMessage(statusCode == 0 ? "generate: no connection"
            : "generate error (HTTP " + juce::String(statusCode) + ")", 3500);
        generationProgress = 0;             // reset on error
        finish();
        return;
    }

    juce::var parsed;
    try { parsed = juce::JSON::parse(responseText); }
    catch (...) {
        showStatusMessage("invalid generate response", 3000);
        generationProgress = 0;
        finish();
        return;
    }

    juce::String audio64;
    if (auto* o = parsed.getDynamicObject())
        audio64 = o->getProperty("audio_base64").toString();

    if (audio64.isEmpty())
    {
        showStatusMessage("generate failed (no audio)", 3000);
        generationProgress = 0;
        finish();
        return;
    }

    // success
    saveGeneratedAudio(audio64, parsed);
    generationProgress = 100;               // snap to full
    showStatusMessage("Generated!", 1500);
    finish();
}


juce::URL Gary4juceAudioProcessorEditor::makeDariusProgressURL(const juce::String& reqId) const
{
    juce::URL u(dariusBackendUrl);                    // from DariusUI
    return u.withNewSubPath("progress")
        .withParameter("request_id", reqId);
}

void Gary4juceAudioProcessorEditor::startDariusProgressPoll(const juce::String& requestId)
{
    dariusProgressRequestId = requestId;
    dariusIsPollingProgress = true;
    dariusProgressPollTick = 0;
    // ensure the main 50ms timer is running (you already startTimer(50) in ctor)
}

void Gary4juceAudioProcessorEditor::stopDariusProgressPoll()
{
    dariusIsPollingProgress = false;
    dariusProgressRequestId.clear();
}

void Gary4juceAudioProcessorEditor::pollDariusProgress()
{
    if (!dariusIsPollingProgress || dariusProgressRequestId.isEmpty())
        return;

    auto url = makeDariusProgressURL(dariusProgressRequestId);

    const std::weak_ptr<std::atomic<bool>> asyncAlive = editorAsyncAlive;
    auto* editor = this;

    juce::Thread::launch([asyncAlive, editor, url]()
        {
            auto options = juce::URL::InputStreamOptions(juce::URL::ParameterHandling::inAddress)
                .withConnectionTimeoutMs(10000);
            std::unique_ptr<juce::InputStream> s(ServiceRequests::open(url, options));
            if (!s) return;

            auto jsonText = s->readEntireStreamAsString();
            juce::var resp = juce::JSON::parse(jsonText);
            if (!resp.isObject()) return;

            if (auto* obj = resp.getDynamicObject())
            {
                // Use Identifiers and guard missing values
                const juce::var pctVar = obj->getProperty(juce::Identifier("percent"));
                const juce::var stageVar = obj->getProperty(juce::Identifier("stage"));

                const int pct = pctVar.isVoid() ? 0 : (int)pctVar;
                const juce::String stage = stageVar.toString();

                juce::MessageManager::callAsync([asyncAlive, editor, pct, stage]()
                    {
                        const auto alive = asyncAlive.lock();
                        if (alive == nullptr || !alive->load(std::memory_order_acquire))
                            return;

                        if (!editor->dariusIsPollingProgress) return;

                        // feed your smoothing fields
                        editor->lastKnownProgress = editor->generationProgress;
                        editor->targetProgress = juce::jlimit(0, 100, pct);
                        editor->lastProgressUpdateTime = juce::Time::getCurrentTime().toMilliseconds();
                        editor->smoothProgressAnimation = true;

                        if (stage == "done" || stage == "error" || pct >= 100)
                        {
                            editor->stopDariusProgressPoll();
                            // leave isGenerating changes to the POST response handler
                        }
                    });
            }
        });
}





void Gary4juceAudioProcessorEditor::fetchDariusAssetsStatus()
{
    clearDariusSteeringAssets();

    if (dariusBackendUrl.trim().isEmpty())
        return;

    juce::String base = dariusBackendUrl.trim();
    if (!base.endsWith("/")) base += "/";
    const juce::String assetsStatusUrl = base + "model/assets/status";
    const std::weak_ptr<std::atomic<bool>> asyncAlive = editorAsyncAlive;
    auto* editor = this;

    juce::Thread::launch([asyncAlive, editor, assetsStatusUrl]()
        {
            juce::URL url(assetsStatusUrl);

            juce::String responseText;
            int statusCode = 0;

            std::unique_ptr<juce::InputStream> stream(ServiceRequests::open(url,
                juce::URL::InputStreamOptions(juce::URL::ParameterHandling::inAddress)
                .withConnectionTimeoutMs(10000)
            ));
            if (auto* web = dynamic_cast<juce::WebInputStream*>(stream.get()))
                statusCode = web->getStatusCode();
            if (stream) responseText = stream->readEntireStreamAsString();

            juce::MessageManager::callAsync([asyncAlive, editor, responseText, statusCode]() {
                const auto alive = asyncAlive.lock();
                if (alive == nullptr || !alive->load(std::memory_order_acquire))
                    return;

                editor->handleDariusAssetsStatusResponse(responseText, statusCode);
                });
        });
}

void Gary4juceAudioProcessorEditor::handleDariusAssetsStatusResponse(const juce::String& responseText, int statusCode)
{
    if (responseText.isEmpty())
        return;

    juce::var parsed;
    try { parsed = juce::JSON::parse(responseText); }
    catch (...) { return; }

    if (auto* o = parsed.getDynamicObject())
    {
        const bool meanLoaded = (bool)o->getProperty("mean_loaded");
        int centroidCount = 0;
        if (o->hasProperty("centroid_count") && !o->getProperty("centroid_count").isVoid())
            centroidCount = (int)o->getProperty("centroid_count");

        std::vector<double> weights;
        if (auto weightsVar = o->getProperty("centroid_weights"); weightsVar.isArray())
        {
            if (auto* arr = weightsVar.getArray())
            {
                weights.reserve(arr->size());
                for (const auto& v : *arr)
                    weights.push_back((double)v);
            }
        }

        dariusAssetsMeanAvailable = meanLoaded;
        dariusAssetsCentroidCount = juce::jmax(0, centroidCount);

        if (!weights.empty())
            dariusCentroidWeights = weights;
        else
            dariusCentroidWeights.assign((size_t)dariusAssetsCentroidCount, 0.0);

        if ((int)dariusCentroidWeights.size() > dariusAssetsCentroidCount)
            dariusCentroidWeights.resize((size_t)dariusAssetsCentroidCount);
        if ((int)dariusCentroidWeights.size() < dariusAssetsCentroidCount)
            dariusCentroidWeights.resize((size_t)dariusAssetsCentroidCount, 0.0);

        if (dariusUI)
            dariusUI->setSteeringAssets(dariusAssetsMeanAvailable, dariusAssetsCentroidCount, dariusCentroidWeights);
    }
}

































void Gary4juceAudioProcessorEditor::clearRecordingBuffer()
{
    if (activePlaybackSource == PlaybackSource::Input)
    {
        stopInputPlayback();
        activePlaybackSource = PlaybackSource::None;
    }
    inputPlaybackDuration = 0.0;
    inputPlaybackSnapshotSamples = 0;
    lastDraggedAudioFile = juce::File();
    lastSelectionStartTime = 0.0;
    audioProcessor.clearRecordingBuffer();
    savedSamples = audioProcessor.getSavedSamples();  // Will be 0 after clear
    updateRecordingStatus();
}

void Gary4juceAudioProcessorEditor::changeListenerCallback(juce::ChangeBroadcaster* source)
{
    if (source != &audioProcessor || !isEditorValid.load())
        return;

    const auto hostStateRevision = audioProcessor.getHostStateRevision();
    if (hostStateRevision != lastAppliedHostStateRevision)
    {
        lastAppliedHostStateRevision = hostStateRevision;
        applyProcessorStateToEditor();

        // The model list is backend-owned rather than preset state. Refresh it
        // explicitly after a host restore so Jerry cannot remain on the combo
        // box's initial "loading models..." placeholder.
        fetchJerryAvailableModels(true);

        // Host preset loading deliberately resets connectivity to unknown.
        // Revalidate immediately so an open editor does not remain stuck on
        // "disconnected" after the restored controls have been applied.
        audioProcessor.checkBackendHealth();
        if (audioProcessor.getIsUsingLocalhost())
        {
            resetLocalServiceHealthSnapshot();
            triggerLocalServiceHealthPoll(true);
        }
    }

    updateConnectionStatus(audioProcessor.isBackendConnected());
}

// ========== UPDATED CONNECTION STATUS METHOD ==========
void Gary4juceAudioProcessorEditor::updateConnectionStatus(bool connected)
{
    if (isConnected != connected)
    {
        isConnected = connected;
        DBG("Backend connection status updated: " + juce::String(connected ? "Connected" : "Disconnected"));

        // Update ALL button states when connection changes
        updateAllGenerationButtonStates();

        // Fetch Gary models when connection is established
        if (connected)
        {
            fetchGaryAvailableModels();

            // A preset may also switch the remote backend while Jerry is
            // visible. Its first refresh is skipped while connectivity is
            // unknown, so retry as soon as that backend is confirmed healthy.
            if (currentTab == ModelTab::Jerry && jerrySubTab == JerrySubTab::SAOS)
                fetchJerryAvailableModels();

            if (currentTab == ModelTab::Jerry && jerrySubTab == JerrySubTab::SA3)
            {
                refreshSA3AvailableLoras(true);
                updateSA3EnablementSnapshot();
            }
        }

        repaint(); // Trigger a redraw to update tab section border

        // Re-enable check button if it was disabled
        if (!checkConnectionButton.isEnabled())
        {
            checkConnectionButton.setButtonText("check backend connection");
            checkConnectionButton.setEnabled(true);
        }
    }
}

void Gary4juceAudioProcessorEditor::loadOutputAudioFile()
{
    if (!outputAudioFile.exists())
    {
        if (activePlaybackSource == PlaybackSource::Output)
        {
            stopOutputPlayback();
            activePlaybackSource = PlaybackSource::None;
        }

        hasOutputAudio = false;
        playOutputButton.setEnabled(false);
        stopOutputButton.setEnabled(false);
        clearOutputButton.setEnabled(false);
        cropButton.setEnabled(false);
        totalAudioDuration = 0.0;
        currentAudioSampleRate = 44100.0;
        updateGaryButtonStates(!isGenerating);
        updateSA3EnablementSnapshot();
        updateLaneBackdrops();
        return;
    }

    // Read the audio file for waveform display
    juce::AudioFormatManager formatManager;
    formatManager.registerBasicFormats();
    std::unique_ptr<juce::AudioFormatReader> reader(formatManager.createReaderFor(outputAudioFile));

    if (reader != nullptr)
    {
        // Load into editor buffer for waveform visualization
        outputAudioBuffer.setSize((int)reader->numChannels, (int)reader->lengthInSamples);
        reader->read(&outputAudioBuffer, 0, (int)reader->lengthInSamples, 0, true, true);

        // Store properties
        totalAudioDuration = (double)reader->lengthInSamples / reader->sampleRate;
        currentAudioSampleRate = reader->sampleRate;

        // Loading a new output replaces any input-buffer snapshot in the
        // shared host playback engine.
        isPlayingInput = false;
        isPausedInput = false;
        currentInputPlaybackPosition = 0.0;
        updateInputPlayButtonIcon();

        isPlayingOutput = false;
        isPausedOutput = false;
        currentPlaybackPosition = 0.0;
        pausedPosition = 0.0;

        audioProcessor.loadOutputAudioForPlayback(outputAudioFile);
        activePlaybackSource = PlaybackSource::Output;
        updatePlayButtonIcon();

        hasOutputAudio = true;
        currentOutputGenerationMetadata = loadOutputGenerationMetadata();
        updateYueyScoreOverlayState();
        playOutputButton.setEnabled(true);
        stopOutputButton.setEnabled(true);
        clearOutputButton.setEnabled(true);
        cropButton.setEnabled(true);
        updateLaneBackdrops();

        DBG("Loaded output audio: " + juce::String(reader->lengthInSamples) + " samples, " +
            juce::String(reader->numChannels) + " channels, " +
            juce::String(totalAudioDuration, 2) + " seconds at " +
            juce::String(reader->sampleRate) + " Hz");

        updateGaryButtonStates(!isGenerating);
        updateSA3EnablementSnapshot();
    }
    else
    {
        DBG("Failed to read output audio file");
        if (activePlaybackSource == PlaybackSource::Output)
        {
            stopOutputPlayback();
            activePlaybackSource = PlaybackSource::None;
        }
        hasOutputAudio = false;
        playOutputButton.setEnabled(false);
        stopOutputButton.setEnabled(false);
        clearOutputButton.setEnabled(false);
        cropButton.setEnabled(false);
        totalAudioDuration = 0.0;
        currentAudioSampleRate = 44100.0;
        updateGaryButtonStates(!isGenerating);
        updateSA3EnablementSnapshot();
    }
}

juce::String Gary4juceAudioProcessorEditor::currentOperationVerb() const
{
    switch (getActiveOp())
    {
        case ActiveOp::TerryTransform:
        case ActiveOp::SA3Transform:
            return "transforming";
        case ActiveOp::SA3Continue:
        case ActiveOp::YueyContinue:
        case ActiveOp::AceMusicContinue:
            return "continuing";
        case ActiveOp::AceMusicScoreTranscribe:
        case ActiveOp::AceMusicRemixTranscribe:
        case ActiveOp::YueyScoreTranscribe:
        case ActiveOp::YueyRemixTranscribe:
            return "transcribing";
        case ActiveOp::GaryGenerate:
        case ActiveOp::GaryContinue:
        case ActiveOp::GaryRetry:
        case ActiveOp::JerryGenerate:
            return "cooking";
        case ActiveOp::CareyGenerate:
        case ActiveOp::AceMusicGenerate:
        case ActiveOp::AceMusicRemix:
        case ActiveOp::FoundationGenerate:
        case ActiveOp::SA3Generate:
        case ActiveOp::YueyGenerate:
        case ActiveOp::YueyRemix:
            return "generating";
        default:
            return "processing";
    }
}

void Gary4juceAudioProcessorEditor::drawOutputWaveform(juce::Graphics& g, const juce::Rectangle<int>& area)
{
    // Black background
    g.setColour(juce::Colours::black);
    g.fillRect(area);

    // Draw border
    g.setColour(juce::Colour(0x40, 0x40, 0x40));
    g.drawRect(area, 1);

    if (isGenerating)
    {
        const int displayedProgress = getWaveformGenerationProgress();
        const bool displayedQueued = getWaveformGenerationQueued();
        const bool aceMusic = isAceMusicOp(getActiveOp());
        const bool indeterminate = aceMusic && !aceMusicHasProgress;

        // PROGRESS VISUALIZATION during generation

        // If we have existing output, draw it first (dimmed)
        if (hasOutputAudio && outputAudioBuffer.getNumSamples() > 0)
        {
            drawExistingOutput(g, area, 0.3f); // 30% opacity
        }

        // ENHANCED: Different visual treatment for queued vs processing
        if (displayedQueued || indeterminate)
        {
            // Pulse while queued or while the backend reports activity without a counter.
            auto time = juce::Time::getCurrentTime().toMilliseconds();
            float pulse = (std::sin(time * 0.003f) + 1.0f) * 0.5f; // Slower pulse for queue

            // Subtle pulsing background
            g.setColour(juce::Colours::orange.withAlpha(0.2f + pulse * 0.2f));
            g.fillRect(area.getX() + 1, area.getY() + 1, area.getWidth() - 2, area.getHeight() - 2);

            // Pulsing border
            g.setColour(juce::Colours::orange.withAlpha(0.5f + pulse * 0.3f));
            g.drawRect(area.getX() + 1, area.getY() + 1, area.getWidth() - 2, area.getHeight() - 2, 1);
        }
        else
        {
            // PROCESSING STATE - Show traditional progress bar
            const int progressWidth = (area.getWidth() - 2) * displayedProgress / 100;

            if (progressWidth > 0)
            {
                // Progress background
                g.setColour(juce::Colours::red.withAlpha(0.4f));
                g.fillRect(area.getX() + 1, area.getY() + 1, progressWidth, area.getHeight() - 2);

                // Progress border (growing edge)
                g.setColour(juce::Colours::white.withAlpha(0.8f));
                g.drawVerticalLine(area.getX() + 1 + progressWidth, (float)area.getY(), (float)area.getBottom());
            }
        }

        // ENHANCED: Smart progress text based on queue state
        g.setFont(juce::FontOptions(14.0f, juce::Font::bold));
        g.setColour(juce::Colours::white);

        juce::String displayText;
        if (displayedQueued)
        {
            // Show queue status instead of confusing "cooking: 0%"
            switch (getActiveOp())
            {
                case ActiveOp::TerryTransform:
                case ActiveOp::SA3Transform:
                    displayText = "queued for transform";
                    break;
                case ActiveOp::SA3Continue:
                case ActiveOp::YueyContinue:
                case ActiveOp::AceMusicContinue:
                    displayText = "queued for continuation";
                    break;
                case ActiveOp::YueyScoreTranscribe:
                case ActiveOp::YueyRemixTranscribe:
                case ActiveOp::AceMusicScoreTranscribe:
                case ActiveOp::AceMusicRemixTranscribe:
                    displayText = "queued for transcription";
                    break;
                case ActiveOp::GaryGenerate:
                case ActiveOp::GaryContinue:
                case ActiveOp::GaryRetry:
                case ActiveOp::JerryGenerate:
                case ActiveOp::FoundationGenerate:
                case ActiveOp::SA3Generate:
                case ActiveOp::YueyGenerate:
                case ActiveOp::YueyRemix:
                case ActiveOp::AceMusicGenerate:
                case ActiveOp::AceMusicRemix:
                    displayText = "queued for generation";
                    break;
                default:
                    displayText = "queued for processing";
                    break;
            }
        }
        else
        {
            // Show traditional progress when actually processing
            switch (getActiveOp())
            {
                case ActiveOp::TerryTransform:
                case ActiveOp::SA3Transform:
                    displayText = "transforming: " + juce::String(displayedProgress) + "%";
                    break;
                case ActiveOp::SA3Continue:
                case ActiveOp::YueyContinue:
                    displayText = "continuing: " + juce::String(displayedProgress) + "%";
                    break;
                case ActiveOp::YueyScoreTranscribe:
                case ActiveOp::YueyRemixTranscribe:
                    displayText = "transcribing: " + juce::String(displayedProgress) + "%";
                    break;
                case ActiveOp::GaryGenerate:
                case ActiveOp::GaryContinue:
                case ActiveOp::GaryRetry:
                case ActiveOp::JerryGenerate:
                    displayText = "cooking: " + juce::String(displayedProgress) + "%";
                    break;
                case ActiveOp::FoundationGenerate:
                case ActiveOp::SA3Generate:
                case ActiveOp::YueyGenerate:
                case ActiveOp::YueyRemix:
                    displayText = "generating: " + juce::String(displayedProgress) + "%";
                    break;
                case ActiveOp::AceMusicGenerate:
                case ActiveOp::AceMusicRemix:
                case ActiveOp::AceMusicContinue:
                case ActiveOp::AceMusicScoreTranscribe:
                case ActiveOp::AceMusicRemixTranscribe:
                    // Older servers report no percentage, so say only what is happening.
                    displayText = currentOperationVerb()
                        + (aceMusicHasProgress ? ": " + juce::String(displayedProgress) + "%" : juce::String("..."));
                    break;
                default:
                    displayText = "processing: " + juce::String(displayedProgress) + "%";
                    break;
            }
        }

        g.drawText(displayText, area, juce::Justification::centred);
    }
    else if (hasOutputAudio && outputAudioBuffer.getNumSamples() > 0)
    {
        // NORMAL OUTPUT WAVEFORM display
        drawExistingOutput(g, area, 1.0f); // Full opacity

        // Add drag feedback overlay
        if (isDragging)
        {
            // Drag highlight overlay
            g.setColour(juce::Colours::yellow.withAlpha(0.3f));
            g.fillRoundedRectangle(area.toFloat(), 4.0f);

            // Drag border
            g.setColour(juce::Colours::yellow);
            g.drawRoundedRectangle(area.toFloat(), 4.0f, 2.0f);

            // Drag text
            g.setFont(juce::FontOptions(12.0f, juce::Font::bold));
            g.setColour(juce::Colours::white);
            g.drawText("dragging to DAW...", area, juce::Justification::centred);
        }
        else
        {
            g.setFont(juce::FontOptions(13.0f));
            g.setColour(juce::Colours::lightgrey.withAlpha(0.8f));
            // Bottom left; the stems handle has the bottom right.
            auto hintArea = juce::Rectangle<int>(
                area.getX() + 4, area.getBottom() - 15, area.getWidth() - 8, 15);
            g.drawText("double-click to select range", hintArea,
                       juce::Justification::centredLeft);
        }
    }
    else
    {
        // NO OUTPUT state
        g.setFont(juce::FontOptions(14.0f));
        g.setColour(juce::Colours::darkgrey);
        g.drawText("output audio will appear here", area, juce::Justification::centred);
    }
}

void Gary4juceAudioProcessorEditor::drawExistingOutput(juce::Graphics& g, const juce::Rectangle<int>& area, float opacity)
{
    const int waveWidth = area.getWidth() - 2;
    const int waveHeight = area.getHeight() - 2;
    const int centerY = area.getCentreY();

    if (waveWidth <= 0 || outputAudioBuffer.getNumSamples() <= 0)
        return;

    // Calculate samples per pixel
    const int samplesPerPixel = juce::jmax(1, outputAudioBuffer.getNumSamples() / waveWidth);

    // Draw waveform in brand red color
    g.setColour(juce::Colours::red.withAlpha(opacity));

    for (int x = 0; x < waveWidth; ++x)
    {
        const int startSample = x * samplesPerPixel;
        const int endSample = juce::jmin(startSample + samplesPerPixel, outputAudioBuffer.getNumSamples());

        if (endSample > startSample)
        {
            // Find min/max in this pixel's worth of samples
            float minVal = 0.0f, maxVal = 0.0f;

            for (int sample = startSample; sample < endSample; ++sample)
            {
                // Average across channels
                float sampleValue = 0.0f;
                for (int ch = 0; ch < outputAudioBuffer.getNumChannels(); ++ch)
                {
                    sampleValue += outputAudioBuffer.getSample(ch, sample);
                }
                sampleValue /= outputAudioBuffer.getNumChannels();

                minVal = juce::jmin(minVal, sampleValue);
                maxVal = juce::jmax(maxVal, sampleValue);
            }

            // Scale to display area
            const int minY = juce::jlimit(area.getY(), area.getBottom(),
                centerY - (int)(minVal * waveHeight * 0.4f));
            const int maxY = juce::jlimit(area.getY(), area.getBottom(),
                centerY - (int)(maxVal * waveHeight * 0.4f));

            const int drawX = area.getX() + 1 + x;

            // Draw waveform line
            if (maxY != minY)
            {
                g.drawVerticalLine(drawX, (float)maxY, (float)minY);
            }
            else
            {
                g.fillRect(drawX, centerY - 1, 1, 2);
            }
        }
    }

    // Draw playback cursor when playing, paused, OR when we have a seek position
    if ((isPlayingOutput || isPausedOutput || currentPlaybackPosition > 0.0) && totalAudioDuration > 0.0)
    {
        // Calculate cursor position as a percentage of total duration
        double progressPercent = currentPlaybackPosition / totalAudioDuration;
        progressPercent = juce::jlimit(0.0, 1.0, progressPercent);

        // Convert to pixel position
        int cursorX = area.getX() + 1 + (int)(progressPercent * waveWidth);

        // Different cursor appearance for different states
        if (isPlayingOutput)
        {
            // Playing cursor - bright white
            g.setColour(juce::Colours::white.withAlpha(0.9f));
        }
        else if (isPausedOutput)
        {
            // Paused cursor - slightly dimmer but still visible
            g.setColour(juce::Colours::white.withAlpha(0.7f));
        }
        else
        {
            // Seek position cursor - dimmer still but visible
            g.setColour(juce::Colours::white.withAlpha(0.5f));
        }

        g.drawVerticalLine(cursorX, (float)area.getY() + 1, (float)area.getBottom() - 1);

        // Add glow effect
        g.setColour(juce::Colours::white.withAlpha(0.3f));
        if (cursorX > area.getX() + 1)
            g.drawVerticalLine(cursorX - 1, (float)area.getY() + 1, (float)area.getBottom() - 1);
        if (cursorX < area.getRight() - 1)
            g.drawVerticalLine(cursorX + 1, (float)area.getY() + 1, (float)area.getBottom() - 1);
    }
}

void Gary4juceAudioProcessorEditor::playOutputAudio()
{
    if (!hasOutputAudio || !outputAudioFile.exists())
    {
        showStatusMessage("no output audio to play");
        return;
    }

    if (activePlaybackSource != PlaybackSource::Output)
    {
        audioProcessor.stopOutputPlayback();
        isPlayingInput = false;
        isPausedInput = false;
        currentInputPlaybackPosition = 0.0;
        updateInputPlayButtonIcon();

        audioProcessor.loadOutputAudioForPlayback(outputAudioFile);
        activePlaybackSource = PlaybackSource::Output;
        isPlayingOutput = false;
        isPausedOutput = false;
        currentPlaybackPosition = 0.0;
        pausedPosition = 0.0;
    }

    const bool processorIsPlaying = audioProcessor.getIsPlayingOutput();
    const bool processorIsPaused = audioProcessor.getIsPausedOutput();

    if (isPlayingOutput && processorIsPlaying)
    {
        // Currently playing -> pause it
        audioProcessor.pauseOutputPlayback();
        isOutputPlaybackPending = false;
        hasShownPlaybackPendingHint = false;
        isPausedOutput = true;
        isPlayingOutput = false;
        pausedPosition = audioProcessor.getOutputPlaybackPosition();
        currentPlaybackPosition = pausedPosition;
        updatePlayButtonIcon();
        showStatusMessage("paused", 1500);
        repaint();
    }
    else if (processorIsPaused || isPausedOutput || currentPlaybackPosition > 0.0)
    {
        // Paused or has seek position -> resume from that position
        audioProcessor.startOutputPlayback(currentPlaybackPosition);
        requestedPlaybackPosition = currentPlaybackPosition;
        outputPlaybackStartRenderPulse = audioProcessor.getOutputPlaybackRenderPulse();
        outputPlaybackRequestTimeMs = juce::Time::getCurrentTime().toMilliseconds();
        isOutputPlaybackPending = true;
        hasShownPlaybackPendingHint = false;
        isPlayingOutput = false;
        isPausedOutput = false;
        updatePlayButtonIcon();
        showStatusMessage("resumed from " + juce::String(currentPlaybackPosition, 1) + "s", 1500);
    }
    else
    {
        // Fresh start from beginning
        audioProcessor.startOutputPlayback(0.0);
        requestedPlaybackPosition = 0.0;
        outputPlaybackStartRenderPulse = audioProcessor.getOutputPlaybackRenderPulse();
        outputPlaybackRequestTimeMs = juce::Time::getCurrentTime().toMilliseconds();
        isOutputPlaybackPending = true;
        hasShownPlaybackPendingHint = false;
        isPlayingOutput = false;
        isPausedOutput = false;
        currentPlaybackPosition = 0.0;
        updatePlayButtonIcon();
        showStatusMessage("starting playback...", 2000);
    }
}

// The recording buffer's player plays the saved buffer (myBuffer.wav), what every model reads; a
// take you just recorded is one you just heard.
bool Gary4juceAudioProcessorEditor::loadSavedBufferForInputPlayback()
{
    // This player is leaving output, including any request still waiting for a host callback.
    isOutputPlaybackPending = false;
    hasShownPlaybackPendingHint = false;
    outputPlaybackRequestTimeMs = 0;
    updatePlayButtonIcon();

    const auto file = getGaryBufferFile();
    audioProcessor.loadOutputAudioForPlayback(file);
    inputPlaybackDuration = audioProcessor.getOutputAudioDuration();
    if (inputPlaybackDuration <= 0.0)
        return false;
    activePlaybackSource = PlaybackSource::Input;
    inputPlaybackSnapshotSamples = juce::jmax(1, savedSamples);
    inputPlaybackFileTime = file.getLastModificationTime();
    isPlayingInput = false;
    isPausedInput = false;
    return true;
}

bool Gary4juceAudioProcessorEditor::inputPlaybackIsCurrent() const
{
    return activePlaybackSource == PlaybackSource::Input && inputPlaybackSnapshotSamples > 0
        && inputPlaybackFileTime == getGaryBufferFile().getLastModificationTime();
}

void Gary4juceAudioProcessorEditor::playInputAudio()
{
    if (!hasSavedRecordingBuffer())
    {
        showStatusMessage(isRecording ? "stop recording before playing the buffer"
                                      : "save the buffer to play it");
        return;
    }

    const bool needsFreshSnapshot = !inputPlaybackIsCurrent();

    if (needsFreshSnapshot)
    {
        audioProcessor.stopOutputPlayback();

        isPlayingOutput = false;
        isPausedOutput = false;
        currentPlaybackPosition = 0.0;
        pausedPosition = 0.0;
        updatePlayButtonIcon();

        if (!loadSavedBufferForInputPlayback())
        {
            showStatusMessage("could not load the saved buffer for playback");
            activePlaybackSource = PlaybackSource::None;
            return;
        }
        currentInputPlaybackPosition = 0.0;
    }

    if (isPlayingInput && audioProcessor.getIsPlayingOutput())
    {
        audioProcessor.pauseOutputPlayback();
        isPlayingInput = false;
        isPausedInput = true;
        currentInputPlaybackPosition = audioProcessor.getOutputPlaybackPosition();
        updateInputPlayButtonIcon();
        showStatusMessage("buffer playback paused", 1500);
        repaint();
    }
    else if (isPausedInput || audioProcessor.getIsPausedOutput())
    {
        audioProcessor.startOutputPlayback(currentInputPlaybackPosition);
        isPlayingInput = true;
        isPausedInput = false;
        updateInputPlayButtonIcon();
        showStatusMessage("resumed buffer playback", 1500);
    }
    else
    {
        audioProcessor.startOutputPlayback(0.0);
        isPlayingInput = true;
        isPausedInput = false;
        currentInputPlaybackPosition = 0.0;
        updateInputPlayButtonIcon();
        showStatusMessage("playing saved buffer...", 2000);
    }
}

double Gary4juceAudioProcessorEditor::getInputWaveformDisplayDuration() const
{
    const double sampleRate = juce::jmax(1.0, audioProcessor.getCurrentSampleRate());
    const double fullBufferDuration = juce::jmax(1.0,
        (double)audioProcessor.getMaxRecordingSamples() / sampleRate);
    const double contentDuration = juce::jmax(
        (double)recordedSamples / sampleRate,
        (double)savedSamples / sampleRate);
    return contentDuration > 30.0 ? juce::jmax(fullBufferDuration, contentDuration)
                                  : juce::jmin(30.0, fullBufferDuration);
}

int Gary4juceAudioProcessorEditor::getSA3MaximumDurationSeconds() const
{
    return audioProcessor.getIsUsingLocalhost()
        ? SA3UI::kLocalMaximumDurationSeconds : SA3UI::kRemoteMaximumDurationSeconds;
}

double Gary4juceAudioProcessorEditor::getRecordingSelectionMaximumDuration() const
{
    const double modelLimit = getCurrentModelInputLimit();
    return modelLimit > 0.0
        ? juce::jmin(modelLimit, Gary4juceAudioProcessor::kMaximumImportedAudioSeconds)
        : Gary4juceAudioProcessor::kMaximumImportedAudioSeconds;
}

double Gary4juceAudioProcessorEditor::getCurrentModelInputLimit() const
{
    switch (currentTab)
    {
        case ModelTab::Gary:
        case ModelTab::Terry: return 30.0;
        case ModelTab::Carey:
            if (careyShowsAceMusic && aceMusicUI)
            {
                if (aceMusicUI->getMidiSourceSelected())
                    return 0.0;
                // Appending to the audio takes less of it than transcribing does.
                return aceMusicUI->getCurrentSubTab() == YueyUI::SubTab::Continue
                    && aceMusicUI->getContinuationMethod() == YueyUI::ContinuationMethod::Audio
                    ? YueyUI::kAceMusicMaximumAudioSourceSeconds : 600.0;
            }
            return audioProcessor.getIsUsingLocalhost()
            ? CareyUI::kLocalMaximumDurationSeconds : CareyUI::kRemoteMaximumDurationSeconds;
        case ModelTab::Jerry: return jerrySubTab == JerrySubTab::SA3
            ? getSA3MaximumDurationSeconds() : (jerrySubTab == JerrySubTab::Foundation ? 240.0 : 0.0);
        case ModelTab::Yuey: return currentYueyMidiSelected ? 0.0 : 240.0;
        default: return 0.0;   // darius already creates its short, bar-aligned context copy.
    }
}

juce::String Gary4juceAudioProcessorEditor::getInputDurationHint() const
{
    const double limit = getCurrentModelInputLimit();
    const double seconds = (double)audioProcessor.getRecordedSamples()
        / juce::jmax(1.0, audioProcessor.getCurrentSampleRate());
    if (limit <= 0.0 || seconds <= limit + 0.001)
        return {};
    return "full track for stems; double-click: model input max " + juce::String(limit, 0) + "s";
}

bool Gary4juceAudioProcessorEditor::validateAudioDurationForModel(const juce::File& file,
    double maximumSeconds, const juce::String& modelName)
{
    juce::AudioFormatManager formats;
    formats.registerBasicFormats();
    std::unique_ptr<juce::AudioFormatReader> reader(formats.createReaderFor(file));
    if (reader == nullptr || reader->sampleRate <= 0.0 || reader->lengthInSamples <= 0)
    {
        showStatusMessage("could not read audio for " + modelName, 5000);
        return false;
    }
    const double seconds = (double)reader->lengthInSamples / reader->sampleRate;
    if (seconds <= maximumSeconds + 0.001)
        return true;
    showStatusMessage(modelName + " input is limited to " + juce::String(maximumSeconds, 0)
        + "s on " + audioProcessor.getCurrentBackendType()
        + ". double-click buffer / crop output to select shorter audio", 9000);
    return false;   // never upload or silently crop an oversized source
}

void Gary4juceAudioProcessorEditor::seekInputToPosition(double timeInSeconds)
{
    if (!hasSavedRecordingBuffer())
        return;

    if (!inputPlaybackIsCurrent())
    {
        audioProcessor.stopOutputPlayback();
        isPlayingOutput = false;
        isPausedOutput = false;
        currentPlaybackPosition = 0.0;
        pausedPosition = 0.0;
        updatePlayButtonIcon();

        if (!loadSavedBufferForInputPlayback())
            return;
    }

    const bool keepPlaying = isPlayingInput && audioProcessor.getIsPlayingOutput();
    timeInSeconds = juce::jlimit(0.0, inputPlaybackDuration, timeInSeconds);
    audioProcessor.seekOutputPlayback(timeInSeconds);
    currentInputPlaybackPosition = timeInSeconds;
    isPlayingInput = keepPlaying;
    isPausedInput = !keepPlaying;
    updateInputPlayButtonIcon();
    repaint(waveformArea);
}

juce::File Gary4juceAudioProcessorEditor::getInputReselectionFile() const
{
    if (lastDraggedAudioFile.existsAsFile())
        return lastDraggedAudioFile;

    return getGaryBufferFile();
}

void Gary4juceAudioProcessorEditor::stopInputPlayback()
{
    if (activePlaybackSource == PlaybackSource::Input)
        audioProcessor.stopOutputPlayback();

    isPlayingInput = false;
    isPausedInput = false;
    currentInputPlaybackPosition = 0.0;
    updateInputPlayButtonIcon();
    repaint();
}

// Updated stopOutputPlayback() - distinguish between pause and full stop
void Gary4juceAudioProcessorEditor::stopOutputPlayback()
{
    if (activePlaybackSource == PlaybackSource::Output)
        audioProcessor.stopOutputPlayback();

    isOutputPlaybackPending = false;
    hasShownPlaybackPendingHint = false;
    outputPlaybackRequestTimeMs = 0;
    isPlayingOutput = false;
    isPausedOutput = false;
    currentPlaybackPosition = 0.0;
    pausedPosition = 0.0;

    updatePlayButtonIcon();
    repaint();

    DBG("Stopped output playback");
}

// New function: Full stop (different from pause)
void Gary4juceAudioProcessorEditor::fullStopOutputPlayback()
{
    stopOutputPlayback(); // This does everything we need for a full stop
}

// Updated checkPlaybackStatus() - full stop when audio finishes naturally
void Gary4juceAudioProcessorEditor::checkPlaybackStatus()
{
    checkStemPlaybackStatus();

    if (isPlayingInput && activePlaybackSource == PlaybackSource::Input)
    {
        currentInputPlaybackPosition = audioProcessor.getOutputPlaybackPosition();

        if (!audioProcessor.getIsPlayingOutput())
        {
            isPlayingInput = false;
            isPausedInput = false;
            currentInputPlaybackPosition = 0.0;
            updateInputPlayButtonIcon();
            showStatusMessage("buffer playback finished", 1500);
        }

        repaint();
        return;
    }

    if (isOutputPlaybackPending)
    {
        currentPlaybackPosition = audioProcessor.getOutputPlaybackPosition();

        if (!audioProcessor.getIsPlayingOutput())
        {
            isOutputPlaybackPending = false;
            hasShownPlaybackPendingHint = false;
            updatePlayButtonIcon();
            repaint();
            return;
        }

        const bool hostRenderedPlayback =
            audioProcessor.getOutputPlaybackRenderPulse() != outputPlaybackStartRenderPulse
            || currentPlaybackPosition > requestedPlaybackPosition + 0.01;

        if (hostRenderedPlayback)
        {
            isOutputPlaybackPending = false;
            hasShownPlaybackPendingHint = false;
            isPlayingOutput = true;
            updatePlayButtonIcon();
            repaint();
            return;
        }

        const auto nowMs = juce::Time::getCurrentTime().toMilliseconds();
        if (!hasShownPlaybackPendingHint && nowMs - outputPlaybackRequestTimeMs >= 600)
        {
            hasShownPlaybackPendingHint = true;
#if JUCE_MAC
            showStatusMessage("waiting for host audio callback... if you're in GarageBand, press play once", 5000);
#else
            showStatusMessage("waiting for host audio callback...", 5000);
#endif
        }

        return;
    }

    // Update position from processor
    if (isPlayingOutput)
    {
        currentPlaybackPosition = audioProcessor.getOutputPlaybackPosition();

        // Check if processor has stopped (reached end)
        if (!audioProcessor.getIsPlayingOutput())
        {
            isPlayingOutput = false;
            isPausedOutput = false;
            isOutputPlaybackPending = false;
            hasShownPlaybackPendingHint = false;
            currentPlaybackPosition = 0.0;
            updatePlayButtonIcon();
            showStatusMessage("playback finished", 1500);
        }

        repaint();
    }
}

void Gary4juceAudioProcessorEditor::clearOutputAudio()
{
    currentOutputGenerationMetadata = juce::var();
    getGaryOutputFile().withFileExtension(".metadata.json").deleteFile();
    if (activePlaybackSource == PlaybackSource::Output)
    {
        stopOutputPlayback();
        activePlaybackSource = PlaybackSource::None;
    }

    hasOutputAudio = false;
    outputAudioBuffer.clear();
    playOutputButton.setEnabled(false);
    stopOutputButton.setEnabled(false);
    clearOutputButton.setEnabled(false);
    cropButton.setEnabled(false);
    updateGaryButtonStates(!isGenerating);

    // Reset playback tracking
    isOutputPlaybackPending = false;
    hasShownPlaybackPendingHint = false;
    currentPlaybackPosition = 0.0;
    totalAudioDuration = 0.0;
    updateSA3EnablementSnapshot();

    // Optionally delete the file
    if (outputAudioFile.exists())
    {
        outputAudioFile.deleteFile();
    }

    clearYueyScore();

    showStatusMessage("output cleared", 2000);
    repaint();
}

void Gary4juceAudioProcessorEditor::mouseDown(const juce::MouseEvent& event)
{
    // SAFETY: Validate component state early
    if (!isEditorValid.load())
    {
        DBG("MouseDown ignored - editor not valid");
        return;
    }

    // Reset drag state
    isDragging = false;
    dragStarted = false;
    dragStartPosition = event.getPosition();

    if (waveformArea.contains(event.getPosition()) && recordedSamples > 0 && !isRecording)
    {
        const int waveformWidth = juce::jmax(1, waveformArea.getWidth() - 2);
        const double clickPercent = juce::jlimit(0.0, 1.0,
            (double)(event.x - waveformArea.getX() - 1) / waveformWidth);
        seekInputToPosition(clickPercent * getInputWaveformDisplayDuration());
        return;
    }

    // Check if click is within the output waveform area
    if (outputWaveformArea.contains(event.getPosition()) && hasOutputAudio && totalAudioDuration > 0.0)
    {
        // Calculate click position relative to waveform area
        auto clickPos = event.getPosition();
        auto relativeX = clickPos.x - outputWaveformArea.getX() - 1; // Account for border
        auto waveformWidth = outputWaveformArea.getWidth() - 2; // Account for borders

        // Convert click position to percentage (0.0 to 1.0)
        double clickPercent = (double)relativeX / (double)waveformWidth;
        clickPercent = juce::jlimit(0.0, 1.0, clickPercent);

        // Convert percentage to time in seconds
        double seekTime = clickPercent * totalAudioDuration;

        // Store click for potential drag - only seek if it's not a drag
        // The actual seek will happen in mouseUp if no drag occurred

        return; // We handled this click
    }

    // If we didn't handle it, pass to parent
    juce::Component::mouseDown(event);
}

void Gary4juceAudioProcessorEditor::mouseDrag(const juce::MouseEvent& event)
{
    // SAFETY: Early validation
    if (!isEditorValid.load())
    {
        DBG("MouseDrag ignored - editor not valid");
        return;
    }

    if (waveformArea.contains(dragStartPosition) && recordedSamples > 0 && !isRecording)
    {
        const int waveformWidth = juce::jmax(1, waveformArea.getWidth() - 2);
        const double dragPercent = juce::jlimit(0.0, 1.0,
            (double)(event.x - waveformArea.getX() - 1) / waveformWidth);
        seekInputToPosition(dragPercent * getInputWaveformDisplayDuration());
        return;
    }

    // Check if we're dragging from the output waveform area
    if (isMouseOverOutputWaveform(dragStartPosition) && hasOutputAudio && outputAudioFile.existsAsFile())
    {
        // SAFETY: Additional file validation before starting drag
        if (outputAudioFile.getSize() < 1000)
        {
            DBG("Output file too small for drag");
            return;
        }

        // Calculate drag distance to determine if this is a drag operation
        auto dragDistance = dragStartPosition.getDistanceFrom(event.getPosition());

        if (dragDistance > 10 && !dragStarted) // 10 pixel threshold for drag
        {
            // SAFETY: Check if we're already dragging
            if (isDragInProgress.load())
            {
                DBG("Already dragging, ignoring new drag attempt");
                return;
            }

            isDragging = true;
            repaint(); // Update visual feedback

            startAudioDrag();

            dragStarted = true;
            isDragging = false;
            repaint(); // Remove visual feedback

            return;
        }
    }

    juce::Component::mouseDrag(event);
}

void Gary4juceAudioProcessorEditor::mouseUp(const juce::MouseEvent& event)
{
    if (waveformArea.contains(dragStartPosition) && recordedSamples > 0 && !isRecording)
    {
        const int waveformWidth = juce::jmax(1, waveformArea.getWidth() - 2);
        const double releasePercent = juce::jlimit(0.0, 1.0,
            (double)(event.x - waveformArea.getX() - 1) / waveformWidth);
        seekInputToPosition(releasePercent * getInputWaveformDisplayDuration());
        dragStartPosition = {};
        return;
    }

    // If we didn't drag, and we're in the output waveform area, perform seek
    if (!dragStarted && isMouseOverOutputWaveform(event.getPosition()) && 
        hasOutputAudio && totalAudioDuration > 0.0)
    {
        // Calculate click position relative to waveform area (same as original logic)
        auto clickPos = event.getPosition();
        auto relativeX = clickPos.x - outputWaveformArea.getX() - 1;
        auto waveformWidth = outputWaveformArea.getWidth() - 2;

        double clickPercent = (double)relativeX / (double)waveformWidth;
        clickPercent = juce::jlimit(0.0, 1.0, clickPercent);

        double seekTime = clickPercent * totalAudioDuration;
        seekToPosition(seekTime);

        DBG("Click-to-seek: " + juce::String(clickPercent * 100.0, 1) + "% = " +
            juce::String(seekTime, 2) + "s");
    }
    
    // Reset drag state
    isDragging = false;
    dragStarted = false;
    repaint();
    
    juce::Component::mouseUp(event);
}

void Gary4juceAudioProcessorEditor::mouseDoubleClick(const juce::MouseEvent& event)
{
    // Check if double-click is on the recorded audio waveform area
    if (waveformArea.contains(event.getPosition()))
    {
        if (recordedSamples <= 0 || isRecording)
        {
            showStatusMessage("finish recording before selecting a range", 2500);
            return;
        }

        auto selectionSource = getInputReselectionFile();
        if (!lastDraggedAudioFile.existsAsFile())
        {
            if (!ensureGaryDataDirectoryAvailable())
                return;

            selectionSource = getGaryBufferFile();
            if (!audioProcessor.saveRecordingToFile(selectionSource))
            {
                showStatusMessage("could not prepare the recording buffer for editing", 4000);
                return;
            }
            savedSamples = audioProcessor.getSavedSamples();
        }

        if (selectionSource.existsAsFile())
        {
            DBG("Double-click on waveform - reopening selection dialog for: " +
                selectionSource.getFileName());
            loadAudioFileIntoBuffer(selectionSource, true);
        }
        else
        {
            showStatusMessage("source audio is no longer available", 2500);
        }
        return;
    }

    if (outputWaveformArea.contains(event.getPosition()) && hasOutputAudio)
    {
        showOutputAudioSelectionDialog();
        return;
    }

    // Call parent implementation for other areas
    juce::Component::mouseDoubleClick(event);
}

void Gary4juceAudioProcessorEditor::showOutputAudioSelectionDialog()
{
    if (!hasOutputAudio || !outputAudioFile.existsAsFile() || totalAudioDuration <= 0.0)
    {
        showStatusMessage("output audio is no longer available", 2500);
        return;
    }

    auto* dialog = new AudioSelectionDialog();
    dialog->setSelectionWindowConstraints(1.0, totalAudioDuration, totalAudioDuration);

    if (!dialog->loadAudioFile(outputAudioFile))
    {
        delete dialog;
        showStatusMessage("failed to load output audio", 3000);
        return;
    }
    const auto selectedSourceMetadata = loadOutputGenerationMetadata();

    juce::DialogWindow::LaunchOptions options;
    options.content.setOwned(dialog);
    options.dialogTitle = "Select Output Audio Range";
    options.dialogBackgroundColour = juce::Colour(0x1e, 0x1e, 0x1e);
    options.escapeKeyTriggersCloseButton = true;
    options.useNativeTitleBar = true;
    options.resizable = true;
    options.useBottomRightCornerResizer = false;

    auto dialogWindow = options.launchAsync();
    trackEditorModalWindow(dialogWindow);

    const std::weak_ptr<std::atomic<bool>> asyncAlive = editorAsyncAlive;
    auto* editor = this;

    dialog->onConfirm = [asyncAlive, editor, dialogWindow, selectedSourceMetadata](
        const juce::AudioBuffer<float>& selectedBuffer,
        double sourceSampleRate,
        double selectionStartTime) mutable
    {
        const auto alive = asyncAlive.lock();
        if (alive == nullptr || !alive->load(std::memory_order_acquire))
            return;

        editor->fullStopOutputPlayback();

        if (!editor->writeAudioBufferToFileSafely(
                selectedBuffer, sourceSampleRate, editor->outputAudioFile))
        {
            editor->showStatusMessage("failed to save selected output range", 4000);
            return;
        }

        editor->persistOutputGenerationMetadata(generation_metadata::cropped(selectedSourceMetadata,
            selectionStartTime, selectedBuffer.getNumSamples() / juce::jmax(1.0, sourceSampleRate)));
        editor->loadOutputAudioFile();
        editor->markYueyScoreUnaligned();
        editor->audioProcessor.clearCurrentSessionId();
        editor->audioProcessor.setUndoTransformAvailable(false);
        editor->audioProcessor.setRetryAvailable(false);
        editor->updateRetryButtonState();
        editor->updateTerryEnablementSnapshot();

        const double selectedDuration = selectedBuffer.getNumSamples()
            / juce::jmax(1.0, sourceSampleRate);
        editor->showStatusMessage(
            "selected " + juce::String(selectionStartTime, 1) + "s to "
                + juce::String(selectionStartTime + selectedDuration, 1) + "s from output",
            3500);
        editor->repaint();

        if (dialogWindow != nullptr)
        {
            dialogWindow->exitModalState(0);
            dialogWindow->setVisible(false);
        }
    };

    dialog->onCancel = [dialogWindow]() mutable
    {
        if (dialogWindow != nullptr)
        {
            dialogWindow->exitModalState(0);
            dialogWindow->setVisible(false);
        }
    };
}

// ============================================================================
// FileDragAndDropTarget Interface (for dragging audio INTO recording buffer)
// ============================================================================

bool Gary4juceAudioProcessorEditor::isInterestedInFileDrag(const juce::StringArray& files)
{
    // Only accept single audio files
    if (files.size() != 1)
        return false;

    juce::File file(files[0]);

    // Accept common audio formats
    juce::String extension = file.getFileExtension().toLowerCase();
    return extension == ".wav" || extension == ".mp3" ||
           extension == ".aiff" || extension == ".flac" ||
           extension == ".ogg" || extension == ".m4a";
}

void Gary4juceAudioProcessorEditor::fileDragEnter(const juce::StringArray& files, int x, int y)
{
    // Only show hover if dragging over the recording waveform area
    if (waveformArea.contains(x, y))
    {
        isDragHoveringInput = true;
        repaint();
    }
}

void Gary4juceAudioProcessorEditor::fileDragExit(const juce::StringArray& files)
{
    isDragHoveringInput = false;
    repaint();
}

void Gary4juceAudioProcessorEditor::filesDropped(const juce::StringArray& files, int x, int y)
{
    isDragHoveringInput = false;
    repaint();

    // Only accept drops on the recording waveform area
    if (!waveformArea.contains(x, y))
    {
        showStatusMessage("drop audio files on the recording buffer", 3000);
        return;
    }

    if (files.isEmpty())
        return;

    // Take the first file only
    loadAudioFileIntoBuffer(juce::File(files[0]));
}

// The whole of `reader`'s audio, resampled to the host's rate when it differs.
bool Gary4juceAudioProcessorEditor::readAudioAtHostRate(juce::AudioFormatReader& reader,
                                                        juce::AudioBuffer<float>& buffer) const
{
    const int channels = (int) reader.numChannels;
    const int length = (int) reader.lengthInSamples;
    buffer.setSize(channels, length);
    if (!reader.read(&buffer, 0, length, 0, true, true))
        return false;

    const double fileSampleRate = reader.sampleRate;
    const double hostSampleRate = audioProcessor.getCurrentSampleRate();
    if (std::abs(fileSampleRate - hostSampleRate) <= 1.0)
        return true;

    DBG("Resampling from " + juce::String(fileSampleRate) + "Hz to " + juce::String(hostSampleRate) + "Hz");
    const int resampledLength = (int) ((double) length * hostSampleRate / fileSampleRate);
    juce::AudioBuffer<float> resampled(channels, resampledLength);
    for (int channel = 0; channel < channels; ++channel)
    {
        juce::LagrangeInterpolator interpolator;
        interpolator.reset();
        interpolator.process(fileSampleRate / hostSampleRate, buffer.getReadPointer(channel),
                             resampled.getWritePointer(channel), resampledLength, length, 0);
    }
    buffer = std::move(resampled);
    return true;
}

// A plugin that opens with nothing recorded shows the saved buffer, which is what its tools read:
// myBuffer.wav loaded into the recording buffer, saved as it is.
void Gary4juceAudioProcessorEditor::restoreSavedBufferIntoRecording()
{
    if (audioProcessor.isRecording() || audioProcessor.getRecordedSamples() > 0)
        return;

    const auto file = getGaryBufferFile();
    if (!file.existsAsFile())
        return;

    juce::AudioFormatManager formatManager;
    formatManager.registerBasicFormats();
    std::unique_ptr<juce::AudioFormatReader> reader(formatManager.createReaderFor(file));
    if (reader == nullptr || reader->sampleRate <= 0.0 || reader->lengthInSamples <= 0 || reader->numChannels > 2
        || (double) reader->lengthInSamples / reader->sampleRate > Gary4juceAudioProcessor::kMaximumImportedAudioSeconds)
        return;

    juce::AudioBuffer<float> buffer;
    if (!readAudioAtHostRate(*reader, buffer) || !audioProcessor.loadAudioIntoRecordingBuffer(buffer))
        return;

    audioProcessor.markRecordingSaved(buffer.getNumSamples());
    savedSamples = audioProcessor.getSavedSamples();
    DBG("Opened with the saved buffer: " + juce::String(buffer.getNumSamples()) + " samples");
}

void Gary4juceAudioProcessorEditor::loadAudioFileIntoBuffer(const juce::File& audioFile, bool forceSelectionDialog)
try
{
    // If this is a different file than the last one, reset the selection position
    if (audioFile != lastDraggedAudioFile)
    {
        lastSelectionStartTime = 0.0;
        DBG("New file detected - resetting selection position to start");
    }

    // Store for double-click reselection (do this after checking, before any early returns)
    lastDraggedAudioFile = audioFile;

    if (!audioFile.existsAsFile())
    {
        showStatusMessage("file not found", 2000);
        return;
    }

    // Use existing format manager pattern from loadOutputAudioFile()
    juce::AudioFormatManager formatManager;
    formatManager.registerBasicFormats();

    std::unique_ptr<juce::AudioFormatReader> reader(formatManager.createReaderFor(audioFile));

    if (!reader)
    {
        showStatusMessage("couldn't read audio file", 3000);
        return;
    }

    // Calculate duration
    double fileDuration = (double)reader->lengthInSamples / reader->sampleRate;

    DBG("Dropped file: " + audioFile.getFileName() +
        " - Duration: " + juce::String(fileDuration, 2) + "s");

    if (!std::isfinite(fileDuration) || fileDuration <= 0.0 || reader->numChannels > 2
        || reader->lengthInSamples > std::numeric_limits<int>::max())
    {
        showStatusMessage("import a readable mono or stereo audio file", 5000);
        return;
    }
    // Import length is independent of the selected generator or backend.
    // Each request validates its own conditioning limit before reading/uploading audio.
    const double maxBufferDuration = Gary4juceAudioProcessor::kMaximumImportedAudioSeconds;
    const double directLoadLimit = maxBufferDuration;

    if (fileDuration <= directLoadLimit && !forceSelectionDialog)
    {
        // File is short enough - load directly
        DBG("File ≤" + juce::String(directLoadLimit, 0) + "s - loading directly into buffer");

        juce::AudioBuffer<float> tempBuffer;
        if (!readAudioAtHostRate(*reader, tempBuffer))
        {
            showStatusMessage("couldn't decode audio file", 5000);
            return;
        }

        // Load into processor's recording buffer
        if (activePlaybackSource == PlaybackSource::Input)
        {
            stopInputPlayback();
            activePlaybackSource = PlaybackSource::None;
        }
        inputPlaybackSnapshotSamples = 0;
        inputPlaybackDuration = 0.0;
        if (!audioProcessor.loadAudioIntoRecordingBuffer(tempBuffer))
        {
            showStatusMessage("couldn't load audio: maximum 10 minutes or insufficient memory", 6000);
            return;
        }
        savedSamples = 0;
        tempBuffer.setSize(0, 0);   // release the import copy before saving a snapshot

        if (!ensureGaryDataDirectoryAvailable())
            return;
        auto bufferFile = getGaryBufferFile();

        // Use the processor's existing saveRecordingToFile method to maintain consistency
        if (!audioProcessor.saveRecordingToFile(bufferFile))
        {
            showStatusMessage("audio loaded, but the input buffer could not be saved", 7000);
            return;
        }

        // Update savedSamples and UI state
        savedSamples = audioProcessor.getSavedSamples();

        showStatusMessage("loaded " + juce::String(fileDuration, 1) + "s from " +
                         audioFile.getFileNameWithoutExtension(), 3000);

        updateAllGenerationButtonStates();
        repaint();
    }
    else
    {
        // File exceeds direct-load limit - show selection dialog
        DBG("File >" + juce::String(directLoadLimit, 0) + "s (" + juce::String(fileDuration, 1) + "s) - showing selection dialog");

        // Create the AudioSelectionDialog
        auto* dialog = new AudioSelectionDialog();

        const double selectionLimit = forceSelectionDialog
            ? getRecordingSelectionMaximumDuration() : maxBufferDuration;
        const double editableDuration = juce::jmin(fileDuration, selectionLimit);
        dialog->setSelectionWindowConstraints(1.0, editableDuration, editableDuration);

        // Load the audio file into the dialog
        if (!dialog->loadAudioFile(audioFile))
        {
            delete dialog;
            showStatusMessage("failed to load audio file", 3000);
            return;
        }

        // If we're reopening the same file, restore the previous selection position
        if (lastSelectionStartTime > 0.0)
        {
            dialog->setInitialSelectionStartTime(lastSelectionStartTime);
            DBG("Restoring previous selection position: " + juce::String(lastSelectionStartTime, 2) + "s");
        }

        // Store filename for the confirm callback
        juce::String filename = audioFile.getFileNameWithoutExtension();

        // Create a DialogWindow to hold the dialog
        juce::DialogWindow::LaunchOptions options;
        options.content.setOwned(dialog);
        options.dialogTitle = "Select Audio Segment - " + filename;
        options.dialogBackgroundColour = juce::Colour(0x1e, 0x1e, 0x1e);
        options.escapeKeyTriggersCloseButton = true;
        options.useNativeTitleBar = true;
        options.resizable = true;
        options.useBottomRightCornerResizer = false;

        // Launch the dialog and capture the window reference
        auto dialogWindow = options.launchAsync();
        trackEditorModalWindow(dialogWindow);

        const std::weak_ptr<std::atomic<bool>> asyncAlive = editorAsyncAlive;
        auto* editor = this;

        // Set up the confirm callback to process the selected segment and close the dialog
        dialog->onConfirm = [asyncAlive, editor, filename, dialogWindow](const juce::AudioBuffer<float>& selectedBuffer,
                                                              double sourceSampleRate,
                                                              double selectionStartTime) mutable
        {
            const auto alive = asyncAlive.lock();
            if (alive == nullptr || !alive->load(std::memory_order_acquire))
                return;

            DBG("Processing selected segment from " + filename + " starting at " + juce::String(selectionStartTime, 2) + "s");
            DBG("Source sample rate: " + juce::String(sourceSampleRate) + " Hz");

            // Store the selection start time for future reopening
            editor->lastSelectionStartTime = selectionStartTime;

            // Make a copy of the selected buffer
            juce::AudioBuffer<float> tempBuffer;
            try
            {
                tempBuffer.setSize(selectedBuffer.getNumChannels(), selectedBuffer.getNumSamples());
            }
            catch (const std::bad_alloc&)
            {
                editor->showStatusMessage("not enough memory to load this selection", 6000);
                return;
            }
            for (int ch = 0; ch < selectedBuffer.getNumChannels(); ++ch)
            {
                tempBuffer.copyFrom(ch, 0, selectedBuffer, ch, 0, selectedBuffer.getNumSamples());
            }

            // Check if resampling is needed (match existing pattern from loadOutputAudioForPlayback)
            double hostSampleRate = editor->audioProcessor.getCurrentSampleRate();
            DBG("Host sample rate: " + juce::String(hostSampleRate) + " Hz");

            if (std::abs(sourceSampleRate - hostSampleRate) > 1.0)  // Different sample rates
            {
                DBG("Resampling from " + juce::String(sourceSampleRate) +
                    " Hz to " + juce::String(hostSampleRate) + " Hz");

                // Calculate resampled size
                double sizeRatio = hostSampleRate / sourceSampleRate;
                int resampledNumSamples = (int)((double)tempBuffer.getNumSamples() * sizeRatio);
                double speedRatio = sourceSampleRate / hostSampleRate;

                DBG("Size ratio: " + juce::String(sizeRatio) +
                    ", Speed ratio: " + juce::String(speedRatio));
                DBG("Original samples: " + juce::String(tempBuffer.getNumSamples()) +
                    ", Resampled samples: " + juce::String(resampledNumSamples));

                // Create resampled buffer
                juce::AudioBuffer<float> resampledBuffer;
                try
                {
                    resampledBuffer.setSize(tempBuffer.getNumChannels(), resampledNumSamples);
                }
                catch (const std::bad_alloc&)
                {
                    editor->showStatusMessage("not enough memory to resample this selection", 6000);
                    return;
                }

                // Resample each channel using JUCE's Lagrange interpolator
                for (int channel = 0; channel < tempBuffer.getNumChannels(); ++channel)
                {
                    juce::LagrangeInterpolator interpolator;
                    interpolator.reset();

                    const float* readPtr = tempBuffer.getReadPointer(channel);
                    float* writePtr = resampledBuffer.getWritePointer(channel);

                    interpolator.process(
                        speedRatio,             // Speed ratio for reading input
                        readPtr,                // Source data
                        writePtr,               // Destination data
                        resampledNumSamples,    // Number of output samples
                        tempBuffer.getNumSamples(), // Number of input samples available
                        0                       // Wrap (0 = no wrap)
                    );
                }

                DBG("Resampling complete");
                tempBuffer = std::move(resampledBuffer);
            }
            else
            {
                DBG("Sample rates match - no resampling needed");
            }

            // Load into processor's recording buffer (now at correct host rate)
            if (editor->activePlaybackSource == PlaybackSource::Input)
            {
                editor->stopInputPlayback();
                editor->activePlaybackSource = PlaybackSource::None;
            }
            editor->inputPlaybackSnapshotSamples = 0;
            editor->inputPlaybackDuration = 0.0;
            const double finalDuration = (double)tempBuffer.getNumSamples() / hostSampleRate;
            if (!editor->audioProcessor.loadAudioIntoRecordingBuffer(tempBuffer))
            {
                editor->showStatusMessage("couldn't load selection: maximum 10 minutes or insufficient memory", 6000);
                return;
            }
            editor->savedSamples = 0;
            tempBuffer.setSize(0, 0);

            if (!editor->ensureGaryDataDirectoryAvailable())
                return;
            auto bufferFile = editor->getGaryBufferFile();

            // Use the processor's existing saveRecordingToFile method
            if (!editor->audioProcessor.saveRecordingToFile(bufferFile))
            {
                editor->showStatusMessage("selection loaded, but the input buffer could not be saved", 7000);
                return;
            }

            // Update savedSamples and UI state
            editor->savedSamples = editor->audioProcessor.getSavedSamples();

            // Calculate actual duration from the final buffer
            editor->showStatusMessage("loaded " + juce::String(finalDuration, 1) + "s from " + filename, 3000);

            editor->updateAllGenerationButtonStates();
            editor->repaint();

            // Close the dialog
            if (dialogWindow != nullptr)
            {
                dialogWindow->exitModalState(0);
                dialogWindow->setVisible(false);
            }
        };

        // Set up the cancel callback to close the dialog window
        dialog->onCancel = [dialogWindow]() mutable
        {
            if (dialogWindow != nullptr)
            {
                dialogWindow->exitModalState(0);
                dialogWindow->setVisible(false);
            }
        };
    }
}
catch (const std::bad_alloc&)
{
    showStatusMessage("not enough memory to import this audio", 6000);
}

void Gary4juceAudioProcessorEditor::seekToPosition(double timeInSeconds)
{
    if (activePlaybackSource != PlaybackSource::Output && outputAudioFile.existsAsFile())
    {
        stopInputPlayback();
        audioProcessor.loadOutputAudioForPlayback(outputAudioFile);
        activePlaybackSource = PlaybackSource::Output;
        isPlayingOutput = false;
        isPausedOutput = false;
        currentPlaybackPosition = 0.0;
        pausedPosition = 0.0;
        updatePlayButtonIcon();
    }

    // Clamp time to valid range
    timeInSeconds = juce::jlimit(0.0, totalAudioDuration, timeInSeconds);

    // Update processor's seek position
    audioProcessor.seekOutputPlayback(timeInSeconds);

    // Update local tracking
    currentPlaybackPosition = timeInSeconds;
    pausedPosition = timeInSeconds;

    if (isPlayingOutput)
    {
        showStatusMessage("seek to " + juce::String(timeInSeconds, 1) + "s", 1500);
    }
    else if (isPausedOutput)
    {
        showStatusMessage("seek to " + juce::String(timeInSeconds, 1) + "s (paused)", 1500);
    }
    else if (hasOutputAudio)
    {
        // Set paused state so next play resumes from here
        isPausedOutput = true;
        showStatusMessage("seek to " + juce::String(timeInSeconds, 1) + "s", 1500);
    }

    repaint();
}

void Gary4juceAudioProcessorEditor::startAudioDrag()
{
    // Prevent multiple simultaneous drags
    if (isDragInProgress.load())
    {
        DBG("Drag already in progress, ignoring request");
        return;
    }

    // SAFETY: Validate component state before starting
    if (!isEditorValid.load())
    {
        DBG("Editor not valid, aborting drag");
        return;
    }

    if (!ensureGaryDataDirectoryAvailable())
        return;

    if (!outputAudioFile.existsAsFile())
    {
        DBG("No output audio file to drag");
        return;
    }

    // SAFETY: Additional file validation
    if (outputAudioFile.getSize() < 1000) // Should be at least 1KB for real audio
    {
        DBG("Output file too small, aborting drag");
        return;
    }

    // Set drag in progress flag
    isDragInProgress.store(true);

    juce::File uniqueDragFile;

    try
    {
        // Protect file operations with critical section
        juce::ScopedLock lock(fileLock);

        auto draggedAudioDir = getGaryDraggedAudioDirectory();

        // Ensure the dragged_audio directory exists
        if (!draggedAudioDir.exists())
        {
            auto result = draggedAudioDir.createDirectory();
            if (!result.wasOk())
            {
                DBG("Failed to create dragged_audio directory: " + result.getErrorMessage());
                showStatusMessage("drag failed - folder creation error", 2000);
                isDragInProgress.store(false);
                return;
            }
        }

        // Create a unique filename with timestamp for the drag
        auto timestamp = juce::String(juce::Time::getCurrentTime().toMilliseconds());
        auto uniqueFileName = "gary4juce_" + timestamp + getDraggedAudioFileExtension();
        uniqueDragFile = draggedAudioDir.getChildFile(uniqueFileName).getNonexistentSibling(false);

        // SAFETY: More robust file copy with validation
        if (!outputAudioFile.existsAsFile())
        {
            DBG("Source file no longer exists during drag preparation");
            isDragInProgress.store(false);
            return;
        }

        // The canonical output remains WAV. Only this user-facing drag artifact
        // is converted when FLAC has explicitly been selected in storage settings.
        if (!createDraggedAudioFile(outputAudioFile, uniqueDragFile))
        {
            DBG("Failed to create dragged audio file");
            showStatusMessage("drag failed - could not create "
                + getDraggedAudioFileExtension().substring(1).toUpperCase()
                + " file", 3000);
            isDragInProgress.store(false);
            return;
        }

        // SAFETY: Validate the copy was successful
        if (!uniqueDragFile.existsAsFile() || uniqueDragFile.getSize() <= 0)
        {
            DBG("Copy validation failed");
            uniqueDragFile.deleteFile();
            uniqueDragFile.withFileExtension(".json").deleteFile();
            isDragInProgress.store(false);
            return;
        }

    } // Release lock after file operations are complete
    catch (const std::exception& e)
    {
        DBG("Exception during drag file preparation: " + juce::String(e.what()));
        showStatusMessage("drag failed - exception occurred", 2000);
        isDragInProgress.store(false);
        return;
    }

    // Small delay to ensure file is fully written
    juce::Thread::sleep(50); // Increased from 10ms

    // Create array of files to drag
    auto filesToDrag = std::make_shared<juce::StringArray>();
    filesToDrag->add(uniqueDragFile.getFullPathName());
    DBG("Starting drag for persistent file: " + uniqueDragFile.getFullPathName());

    const std::weak_ptr<std::atomic<bool>> asyncAlive = editorAsyncAlive;
    auto* editor = this;

    // SAFETY: Enhanced callback with multiple safety checks
    auto success = performExternalDragDropOfFiles(*filesToDrag, kExternalAudioDragCanMove, this, [asyncAlive, editor, uniqueDragFile, filesToDrag]()
        {
            // SAFETY CHECK 1: Component validity
            const auto alive = asyncAlive.lock();
            if (alive == nullptr || !alive->load(std::memory_order_acquire))
            {
                DBG("Drag callback ignored - editor no longer valid");
                return;
            }

            // SAFETY CHECK 2: Use MessageManager to ensure main thread execution
            juce::MessageManager::callAsync([asyncAlive, editor, uniqueDragFile]()
                {
                    // SAFETY CHECK 3: Double-check component validity on main thread
                    const auto alive = asyncAlive.lock();
                    if (alive == nullptr || !alive->load(std::memory_order_acquire))
                    {
                        DBG("Drag callback ignored on main thread - editor no longer valid");
                        return;
                    }

                    DBG("Drag operation completed successfully");
                    editor->showStatusMessage("audio dragged successfully!", 2000);
                    editor->isDragInProgress.store(false);
                });
        });

    if (!success)
    {
        DBG("Failed to start drag operation");
        showStatusMessage("drag failed - try again", 2000);

        // Clean up with lock protection
        try
        {
            juce::ScopedLock lock(fileLock);
            uniqueDragFile.deleteFile();
            uniqueDragFile.withFileExtension(".json").deleteFile();
        }
        catch (...)
        {
            DBG("Exception during drag cleanup - ignoring");
        }
        isDragInProgress.store(false);
    }
}

#if JUCE_LINUX
void Gary4juceAudioProcessorEditor::copyDraggedAudioFileToClipboard()
{
    if (!ensureGaryDataDirectoryAvailable() || !hasOutputAudio || !outputAudioFile.existsAsFile())
    {
        showStatusMessage("no output audio to copy", 2500);
        return;
    }
    juce::ScopedLock lock(fileLock);
    const auto prepared = prepareFileForDrag();
    if (!prepared.first || !prepared.second.existsAsFile())
    {
        showStatusMessage("copy failed - unable to create file", 2500);
        return;
    }
    prepared.second.revealToUser();
    showStatusMessage("saved to dragged_audio: " + prepared.second.getFileName()
        + " (drag from your DAW browser or file manager)", 4500);
}
#endif

std::pair<bool, juce::File> Gary4juceAudioProcessorEditor::prepareFileForDrag()
{
    const std::weak_ptr<std::atomic<bool>> asyncAlive = editorAsyncAlive;
    auto* editor = this;
    auto postDragFailure = [asyncAlive, editor](const juce::String& message)
    {
        juce::MessageManager::callAsync([asyncAlive, editor, message]()
        {
            const auto alive = asyncAlive.lock();
            if (alive == nullptr || !alive->load(std::memory_order_acquire))
                return;

            editor->showStatusMessage(message, 2000);
        });
    };

    try
    {
        auto draggedAudioDir = getGaryDraggedAudioDirectory();

        if (!draggedAudioDir.exists())
        {
            auto result = draggedAudioDir.createDirectory();
            if (!result.wasOk())
            {
                DBG("Failed to create dragged_audio directory: " + result.getErrorMessage());
                postDragFailure("drag failed - folder creation error");
                return { false, juce::File{} };
            }
        }

        // Create unique filename with timestamp
        auto timestamp = juce::String(juce::Time::getCurrentTime().toMilliseconds());
        auto uniqueFileName = "gary4juce_" + timestamp + getDraggedAudioFileExtension();
        auto uniqueDragFile = draggedAudioDir.getChildFile(uniqueFileName).getNonexistentSibling(false);

        if (!createDraggedAudioFile(outputAudioFile, uniqueDragFile))
        {
            DBG("Failed to create dragged audio file");
            postDragFailure("drag failed - audio conversion error");
            return { false, juce::File{} };
        }

        // Verify the copy worked
        if (!uniqueDragFile.existsAsFile() || uniqueDragFile.getSize() <= 0)
        {
            DBG("File copy verification failed");
            uniqueDragFile.deleteFile();
            uniqueDragFile.withFileExtension(".json").deleteFile();
            postDragFailure("drag failed - copy verification failed");
            return { false, juce::File{} };
        }

        DBG("File prepared for drag: " + uniqueDragFile.getFullPathName());
        return { true, uniqueDragFile };
    }
    catch (const std::exception& e)
    {
        DBG("Exception in prepareFileForDrag: " + juce::String(e.what()));
        postDragFailure("drag failed - exception occurred");
        return { false, juce::File{} };
    }
}

bool Gary4juceAudioProcessorEditor::performDragOperation(const juce::File& dragFile)
{
    auto filesToDrag = std::make_shared<juce::StringArray>();
    filesToDrag->add(dragFile.getFullPathName());

    DBG("Starting thread-safe drag for: " + dragFile.getFullPathName());

    // THREAD SAFETY: Use WeakReference to avoid accessing deleted component
    juce::Component::SafePointer<Gary4juceAudioProcessorEditor> safeThis = this;

    auto success = performExternalDragDropOfFiles(*filesToDrag, kExternalAudioDragCanMove, this,
        [safeThis, dragFile, filesToDrag]() {
            // THREAD SAFETY: Always check if component still exists
            if (safeThis.getComponent() == nullptr)
            {
                DBG("Component deleted during drag - preserving handed-off drag file");
                return;
            }

            // THREAD SAFETY: Call UI updates on message thread
            juce::MessageManager::callAsync([safeThis, dragFile]() {
                if (auto* editor = safeThis.getComponent())
                {
                    editor->showStatusMessage("audio dragged successfully!", 2000);
                    DBG("Drag operation completed successfully");
                }
                });
        });

    if (!success)
    {
        DBG("Failed to start drag operation");
        showStatusMessage("drag failed - try again", 2000);
        dragFile.deleteFile();
        dragFile.withFileExtension(".json").deleteFile();
        return false;
    }

    return true;
}

bool Gary4juceAudioProcessorEditor::isMouseOverOutputWaveform(const juce::Point<int>& position) const
{
    return outputWaveformArea.contains(position);
}





void Gary4juceAudioProcessorEditor::updatePlayButtonIcon()
{
    if (!playIcon || !pauseIcon)
        return;

    if (isPlayingOutput)
    {
        // Currently playing -> show pause icon
        playOutputButton.setIcon(pauseIcon->createCopy());
        playOutputButton.setTooltip("pause");
    }
    else
    {
        // Not playing (stopped or paused) -> show play icon
        playOutputButton.setIcon(playIcon->createCopy());
        if (isOutputPlaybackPending)
            playOutputButton.setTooltip("waiting for host audio callback");
        else if (isPausedOutput)
            playOutputButton.setTooltip("resume");
        else
            playOutputButton.setTooltip("play output...duh");
    }
}

void Gary4juceAudioProcessorEditor::updateInputPlayButtonIcon()
{
    if (!playIcon || !pauseIcon)
        return;

    if (isPlayingInput)
    {
        playInputButton.setIcon(pauseIcon->createCopy());
        playInputButton.setTooltip("pause recording buffer");
    }
    else
    {
        playInputButton.setIcon(playIcon->createCopy());
        playInputButton.setTooltip(isPausedInput ? "resume recording buffer"
                                                 : "play recording buffer");
    }
}






void Gary4juceAudioProcessorEditor::cropAudioAtCurrentPosition()
{
    if (!hasOutputAudio || totalAudioDuration <= 0.0)
    {
        showStatusMessage("no audio to crop", 2000);
        return;
    }

    // Get crop position
    double cropPosition = 0.0;

    if (isPlayingOutput)
    {
        cropPosition = currentPlaybackPosition;
        DBG("Cropping at playing position: " + juce::String(cropPosition, 2));
    }
    else if (isPausedOutput)
    {
        cropPosition = pausedPosition;
        DBG("Cropping at paused position: " + juce::String(cropPosition, 2));
    }
    else if (currentPlaybackPosition > 0.0)
    {
        cropPosition = currentPlaybackPosition;
        DBG("Cropping at seek position: " + juce::String(cropPosition, 2));
    }
    else
    {
        // We're in stopped state at beginning - can't crop here
        showStatusMessage("cannot crop at beginning - play or seek to position first", 4000);
        DBG("Cannot crop: audio is stopped at beginning position");
        return;
    }

    // Validate crop position
    if (cropPosition <= 0.1)
    {
        showStatusMessage("cannot crop at very beginning - seek forward first", 3000);
        return;
    }

    if (cropPosition >= (totalAudioDuration - 0.1))
    {
        showStatusMessage("cannot crop at end - seek backward first", 3000);
        return;
    }

    // Stop playback through processor
    fullStopOutputPlayback();

    // Give the system a moment to ensure processor has stopped
    juce::Thread::sleep(50);

    DBG("Starting crop operation at " + juce::String(cropPosition, 2) + "s");

    // Read the CURRENT file into memory first
    juce::AudioFormatManager formatManager;
    formatManager.registerBasicFormats();

    // Create a COPY of the file path to avoid any reference issues
    juce::File sourceFile = outputAudioFile;
    const auto sourceMetadata = loadOutputGenerationMetadata();

    DBG("Reading source file: " + sourceFile.getFullPathName());
    DBG("File exists: " + juce::String(sourceFile.exists() ? "yes" : "no"));
    DBG("File size: " + juce::String(sourceFile.getSize()) + " bytes");

    auto reader = std::unique_ptr<juce::AudioFormatReader>(formatManager.createReaderFor(sourceFile));
    if (!reader)
    {
        showStatusMessage("failed to read audio file for cropping", 3000);
        DBG("ERROR: Could not create reader for file");
        return;
    }

    DBG("Reader created successfully");
    DBG("Reader length: " + juce::String(reader->lengthInSamples) + " samples");
    DBG("Reader sample rate: " + juce::String(reader->sampleRate) + " Hz");
    DBG("Reader channels: " + juce::String(reader->numChannels));

    // Calculate samples to keep
    int samplesToKeep = (int)(cropPosition * reader->sampleRate);

    DBG("Crop position: " + juce::String(cropPosition, 2) + "s");
    DBG("Samples to keep: " + juce::String(samplesToKeep));
    DBG("Original samples: " + juce::String(reader->lengthInSamples));

    if (samplesToKeep <= 0 || samplesToKeep >= reader->lengthInSamples)
    {
        showStatusMessage("invalid crop position", 3000);
        DBG("ERROR: Invalid samples to keep: " + juce::String(samplesToKeep));
        return;
    }

    // Read the cropped portion into buffer
    juce::AudioBuffer<float> croppedBuffer((int)reader->numChannels, samplesToKeep);

    DBG("Created buffer: " + juce::String(croppedBuffer.getNumChannels()) + " channels, " +
        juce::String(croppedBuffer.getNumSamples()) + " samples");

    if (!reader->read(&croppedBuffer, 0, samplesToKeep, 0, true, true))
    {
        showStatusMessage("failed to read audio data", 3000);
        DBG("ERROR: Failed to read audio data into buffer");
        return;
    }

    DBG("Successfully read audio data into buffer");

    // Create a TEMPORARY file for writing (avoid file locking issues)
    auto tempFile = sourceFile.getSiblingFile("temp_crop_" + juce::String(juce::Time::getCurrentTime().toMilliseconds()) + ".wav");

    DBG("Writing to temporary file: " + tempFile.getFullPathName());

    // Write to temporary file
    auto wavFormat = formatManager.findFormatForFileExtension("wav");
    if (!wavFormat)
    {
        showStatusMessage("WAV format not available", 3000);
        DBG("ERROR: WAV format not found");
        return;
    }

    auto fileStream = std::unique_ptr<juce::FileOutputStream>(tempFile.createOutputStream());
    if (!fileStream)
    {
        showStatusMessage("failed to create temp file", 3000);
        DBG("ERROR: Could not create output stream for temp file");
        return;
    }

    auto writer = std::unique_ptr<juce::AudioFormatWriter>(
        wavFormat->createWriterFor(fileStream.get(), reader->sampleRate,
            (unsigned int)reader->numChannels, 16, {}, 0));

    if (!writer)
    {
        showStatusMessage("failed to create audio writer", 3000);
        DBG("ERROR: Could not create audio writer");
        return;
    }

    fileStream.release(); // Writer takes ownership

    DBG("Writing " + juce::String(croppedBuffer.getNumSamples()) + " samples to file");

    bool writeSuccess = writer->writeFromAudioSampleBuffer(croppedBuffer, 0, croppedBuffer.getNumSamples());

    // CRITICAL: Ensure writer is properly closed and flushed
    writer.reset();

    if (!writeSuccess)
    {
        showStatusMessage("failed to write cropped audio", 3000);
        DBG("ERROR: writeFromAudioSampleBuffer failed");
        tempFile.deleteFile(); // Clean up temp file
        return;
    }

    DBG("Successfully wrote audio to temp file");
    DBG("Temp file size: " + juce::String(tempFile.getSize()) + " bytes");

    // Verify temp file was written correctly
    if (!tempFile.exists() || tempFile.getSize() < 1000) // Should be at least 1KB for any real audio
    {
        showStatusMessage("temp file write failed", 3000);
        DBG("ERROR: Temp file doesn't exist or is too small");
        tempFile.deleteFile();
        return;
    }

    // Replace original file with temp file
    if (!sourceFile.deleteFile())
    {
        showStatusMessage("failed to delete original file", 3000);
        DBG("ERROR: Could not delete original file");
        tempFile.deleteFile();
        return;
    }

    DBG("Deleted original file");

    if (!tempFile.moveFileTo(sourceFile))
    {
        showStatusMessage("failed to move temp file", 3000);
        DBG("ERROR: Could not move temp file to original location");
        return;
    }

    DBG("Moved temp file to original location");
    DBG("Final file size: " + juce::String(sourceFile.getSize()) + " bytes");

    persistOutputGenerationMetadata(generation_metadata::cropped(sourceMetadata, 0.0,
        samplesToKeep / reader->sampleRate));
    // Reload the cropped audio (this will update currentAudioSampleRate)
    loadOutputAudioFile();

    // Reset playback position
    currentPlaybackPosition = 0.0;
    pausedPosition = 0.0;
    isPausedOutput = false;

    // FIXED: Use the output file's native sample rate for accurate duration display
    double newDuration = (double)outputAudioBuffer.getNumSamples() / currentAudioSampleRate;
    DBG("New audio duration after reload: " + juce::String(newDuration, 2) + "s");

    showStatusMessage("audio cropped at " + juce::String(cropPosition, 1) + "s", 3000);
    DBG("Crop operation completed successfully");

    // The composition is still the one the user rendered, but bar 1 has moved,
    // so the midi no longer lines up with what they will hear; it is dropped.
    markYueyScoreUnaligned();

    // Store previous state for logging
    juce::String previousSessionId = audioProcessor.getCurrentSessionId();
    bool hadUndo = audioProcessor.getUndoTransformAvailable();
    bool hadRetry = audioProcessor.getRetryAvailable();

    DBG("Previous session ID: '" + previousSessionId + "'");
    DBG("Had undo available: " + juce::String(hadUndo ? "true" : "false"));
    DBG("Had retry available: " + juce::String(hadRetry ? "true" : "false"));

    // Clear session ID - it's no longer valid for the cropped audio
    audioProcessor.clearCurrentSessionId();

    // Clear operation availability - can't undo/retry operations on different audio
    audioProcessor.setUndoTransformAvailable(false);
    audioProcessor.setRetryAvailable(false);
    updateRetryButtonState();
    updateTerryEnablementSnapshot();

    // Force a repaint to update the waveform display
    repaint();
}


// ========== UPDATED PAINT METHOD ==========
void Gary4juceAudioProcessorEditor::paint(juce::Graphics& g)
{
    // Background
    g.fillAll(juce::Colours::black);

    // Title - draw logo image if available, otherwise fallback to text
    if (logoImage.isValid())
    {
        // Calculate aspect ratio and fit logo in title area
        float logoAspect = (float)logoImage.getWidth() / (float)logoImage.getHeight();
        float areaAspect = (float)titleArea.getWidth() / (float)titleArea.getHeight();
        
        juce::Rectangle<int> logoRect = titleArea;
        
        // Scale to fit while maintaining aspect ratio
        if (logoAspect > areaAspect)
        {
            // Logo is wider - fit to width
            int newHeight = (int)(titleArea.getWidth() / logoAspect);
            logoRect = logoRect.withSizeKeepingCentre(titleArea.getWidth(), newHeight);
        }
        else
        {
            // Logo is taller - fit to height  
            int newWidth = (int)(titleArea.getHeight() * logoAspect);
            logoRect = logoRect.withSizeKeepingCentre(newWidth, titleArea.getHeight());
        }
        
        g.drawImage(logoImage, logoRect.toFloat());
    }
    else
    {
        // Fallback to text if logo didn't load
        g.setFont(juce::FontOptions(24.0f, juce::Font::bold));
        g.setColour(juce::Colours::white);
        g.drawFittedText("gary4juce", titleArea, juce::Justification::centred, 1);
    }

    // Connection status display (left side of connection area)

    // Calculate the text area (left side, leaving space for button stack on right)
    auto connectionTextArea = connectionStatusArea.withTrimmedRight(96);

    if (audioProcessor.getIsUsingLocalhost())
    {
        g.setFont(juce::FontOptions(13.5f, juce::Font::bold));
        const auto lineOne = getLocalConnectionLineOne();
        const auto lineTwo = juce::String(localOnlineCount) + "/" + juce::String(std::size(localServices)) + " online";
        const bool anyOnline = localOnlineCount > 0;
        const bool activeOnline = isActiveLocalServiceOnline();

        if (!anyOnline)
            // Paired with gary4local's listener but no service running yet: lit, not green.
            g.setColour(localListenerAnswered ? juce::Colour(0xffa9c4dc) : juce::Colour(0xff666666));
        else if (activeOnline)
            g.setColour(connectionFlashState ? juce::Colours::white : juce::Colour(0xffb7ffd1));
        else
            g.setColour(juce::Colour(0xffe1c46d)); // Yellow/amber for partial

        g.drawFittedText(lineOne + "\n" + lineTwo, connectionTextArea, juce::Justification::centredLeft, 2);
    }
    else if (isConnected)
    {
        g.setFont(juce::FontOptions(16.0f, juce::Font::bold));
        // White flashing for connected state
        g.setColour(connectionFlashState ? juce::Colours::white : juce::Colour(0xffcccccc));
        juce::String statusText = "connected (" + audioProcessor.getCurrentBackendType() + ")";
        g.drawFittedText(statusText, connectionTextArea, juce::Justification::centredLeft, 1);
    }
    else
    {
        g.setFont(juce::FontOptions(16.0f, juce::Font::bold));
        // Static grey for disconnected state
        g.setColour(juce::Colour(0xff666666));
        juce::String statusText = "disconnected (" + audioProcessor.getCurrentBackendType() + ")";
        g.drawFittedText(statusText, connectionTextArea, juce::Justification::centredLeft, 1);
    }

    // Recording status section header (using reserved area)
    g.setFont(juce::FontOptions(16.0f, juce::Font::bold));
    g.setColour(juce::Colours::white);
    g.drawFittedText("recording buffer", recordingLabelArea, juce::Justification::centred, 1);

    // Draw the INPUT waveform
    drawWaveform(g, waveformArea);

    // Add drag hover feedback for input waveform
    if (isDragHoveringInput)
    {
        g.setColour(juce::Colours::yellow.withAlpha(0.3f));
        g.fillRoundedRectangle(waveformArea.toFloat(), 4.0f);

        g.setColour(juce::Colours::yellow);
        g.drawRoundedRectangle(waveformArea.toFloat(), 4.0f, 2.0f);

        g.setFont(juce::FontOptions(14.0f, juce::Font::bold));
        g.setColour(juce::Colours::white);
        g.drawText("drop audio file here", waveformArea, juce::Justification::centred);
    }

    // Draw upload icon overlay on recording waveform
    if (uploadIcon && !isRecording)
    {
        auto uploadBounds = uploadButton.getBounds();

        g.setColour(juce::Colours::black.withAlpha(0.6f));
        g.fillRoundedRectangle(uploadBounds.toFloat(), 3.0f);

        if (uploadButton.isOver() || uploadButton.isDown())
        {
            g.setColour(juce::Colours::orange.withAlpha(0.8f));
            g.drawRoundedRectangle(uploadBounds.toFloat(), 3.0f, 1.5f);
        }

        auto iconArea = uploadBounds.reduced(6);
        uploadIcon->drawWithin(g, iconArea.toFloat(),
            juce::RectanglePlacement::centred, 1.0f);
    }

    // Status text below input waveform (using reserved area)
    g.setFont(juce::FontOptions(12.0f));

    if (hasStatusMessage && !statusMessage.isEmpty())
    {
        g.setColour(juce::Colours::white);
        g.drawText(statusMessage, inputStatusArea, juce::Justification::centred);
    }
    else
    {
        juce::String statusText;
        if (isRecording)
        {
            statusText = "RECORDING";
            g.setColour(juce::Colours::red);
        }
        else if (recordedSamples > 0)
        {
            statusText = getInputDurationHint();
            const bool oversized = statusText.isNotEmpty();
            if (!oversized)
                statusText = "READY";
            g.setColour(oversized ? juce::Colours::orange : juce::Colours::white);
        }
        else
        {
            bool isStandalone = juce::JUCEApplicationBase::isStandaloneApp();
            statusText = isStandalone
                ? "drag an audio file here to use with gary, carey, terry, or darius"
                : "press PLAY in DAW to start recording";
            g.setColour(juce::Colours::grey);
        }
        g.drawFittedText(statusText, inputStatusArea, juce::Justification::centred, 1, 0.75f);
    }

    if (recordedSamples > 0)
    {
        // FIXED: Use actual sample rate instead of hardcoded 44100
        const double currentSampleRate = audioProcessor.getCurrentSampleRate();
        double recordedSeconds = (double)recordedSamples / currentSampleRate;
        double savedSeconds = (double)savedSamples / currentSampleRate;

        juce::String infoText;
        if (isRecording || audioProcessor.isRecordingUnsaved())
        {
            const double savedBufferSeconds = savedBufferPreview.peaks.empty() ? savedSeconds : savedBufferPreview.seconds;
            infoText = savedBufferSeconds > 0.0
                ? juce::String::formatted("%.1fs - unsaved (saved buffer %.1fs)", recordedSeconds, savedBufferSeconds)
                : juce::String::formatted("%.1fs - unsaved", recordedSeconds);
        }
        else
        {
            infoText = juce::String::formatted("%.1fs - %d samples - saved",
                recordedSeconds, recordedSamples);
        }

        g.setFont(juce::FontOptions(11.0f));
        g.setColour(juce::Colours::lightgrey);
        // Remove this line: auto infoArea = juce::Rectangle<int>(0, statusArea.getBottom() + 5, getWidth(), 15);
        g.drawText(infoText, inputInfoArea, juce::Justification::centred);
    }

    // ========== DRAW TAB SECTION BACKGROUND ==========
    auto fullTabArea = fullTabAreaRect;
    g.setColour(juce::Colour(0x15, 0x15, 0x15));
    g.fillRoundedRectangle(fullTabArea.toFloat(), 5.0f);

    // Tab section border - gary's red for every tab. Giving each model its own colour
    // meant wide mode drew, say, a green divider down the middle of a red plugin.
    const bool tabBorderOnline = audioProcessor.getIsUsingLocalhost() ? isActiveLocalServiceOnline() : isConnected;
    g.setColour(tabBorderOnline
        ? juce::Colours::darkred.withAlpha(0.6f)
        : juce::Colour(0x30, 0x30, 0x30));
    g.drawRoundedRectangle(fullTabArea.toFloat(), 5.0f, 1.0f);

    // Draw the OUTPUT waveform
    drawOutputWaveform(g, outputWaveformArea);

    // Output info below output waveform
    if (hasOutputAudio && outputAudioBuffer.getNumSamples() > 0)
    {
        // FIXED: Use stored output file sample rate instead of hardcoded 44100
        double outputSeconds = (double)outputAudioBuffer.getNumSamples() / currentAudioSampleRate;
        juce::String outputInfo = juce::String::formatted("output: %.1fs - %d samples",
            outputSeconds, outputAudioBuffer.getNumSamples());
        g.setFont(juce::FontOptions(11.0f));
        g.setColour(juce::Colours::lightgrey);
        // auto outputInfoArea = juce::Rectangle<int>(0, outputWaveformArea.getBottom() + 5, getWidth(), 15);
        g.drawText(outputInfo, outputInfoArea, juce::Justification::centred);
    }

    // Draw crop icon overlay
    if (cropIcon && hasOutputAudio)
    {
        auto cropBounds = cropButton.getBounds();

        g.setColour(juce::Colours::black.withAlpha(0.6f));
        g.fillRoundedRectangle(cropBounds.toFloat(), 3.0f);

        if (cropButton.isOver() || cropButton.isDown())
        {
            g.setColour(juce::Colours::orange.withAlpha(0.8f));
            g.drawRoundedRectangle(cropBounds.toFloat(), 3.0f, 1.5f);
        }

        auto iconArea = cropBounds.reduced(6);
        cropIcon->drawWithin(g, iconArea.toFloat(),
            juce::RectanglePlacement::centred, 1.0f);
    }

    // The score handles, drawn the same way as the crop overlay opposite them.
    const auto drawScoreHandle = [&g](const juce::DrawableButton& button,
                                      const juce::String& text)
    {
        if (!button.isVisible())
            return;

        auto bounds = button.getBounds().toFloat();
        const bool lit = button.isOver() || button.isDown();
        // Dimmed while it cannot run: stems before setup (a click opens its settings) or during a
        // generation (disabled). Its tooltip says why.
        const bool enabled = button.isEnabled() && !(bool) button.getProperties()["needsSetup"];

        g.setColour(juce::Colours::black.withAlpha(0.6f));
        g.fillRoundedRectangle(bounds, 3.0f);
        g.setColour(lit ? juce::Colours::orange.withAlpha(0.85f)
                        : juce::Colours::white.withAlpha(enabled ? 0.35f : 0.15f));
        g.drawRoundedRectangle(bounds, 3.0f, 1.0f);

        g.setFont(juce::FontOptions(11.0f, juce::Font::bold));
        g.setColour(lit ? juce::Colours::orange : juce::Colours::white.withAlpha(enabled ? 0.85f : 0.3f));
        auto label = button.getBounds();
        if (button.getProperties()["menu"])
        {
            const auto arrow = label.removeFromRight(15).toFloat().withSizeKeepingCentre(7.0f, 4.0f).translated(-2.0f, 0.5f);
            juce::Path triangle;
            triangle.addTriangle(arrow.getTopLeft(), arrow.getTopRight(), { arrow.getCentreX(), arrow.getBottom() });
            g.fillPath(triangle);
            label.removeFromLeft(3);
        }
        g.drawText(text, label, juce::Justification::centred);
    };

    drawScoreHandle(yueyMidiButton, "midi");
    drawScoreHandle(midiInputButton, "midi");
    drawScoreHandle(yueyScoreButton, "score");
    drawScoreHandle(stemsButton, "stems");
    drawScoreHandle(stemsInputButton, "stems");
}

// ========== UPDATED RESIZED METHOD ==========
void Gary4juceAudioProcessorEditor::resized()
{
    // Restore model controls before laying out either mode. Wide stems hides the controls it
    // covers so keyboard navigation and accessibility cannot reach fields behind the panel.
    restoreStemsCoveredControls();

    // The midi panel hangs under its handle, wherever this puts it.
    const juce::ScopeGuard placeMidiPanel { [this] { positionMidiPanel(); } };

    auto bounds = getLocalBounds();

    // Automation lanes take a column on the right; the layouts keep their size beside it.
    for (auto [editor, shown] : { std::pair { sa3LaneEditor.get(), sa3LanePanelShown() },
                                  { dariusLaneEditor.get(), dariusLanePanelShown() } })
    {
        if (editor == nullptr)
            continue;
        editor->setVisible(shown);
        if (shown)
            editor->setBounds(bounds.removeFromRight(kLanePanelWidth).reduced(6, 10));
    }

    if (stemsPanel != nullptr && !usingWideLayout())
        stemsPanel->setBounds(bounds.removeFromRight(kStemsPanelWidth).reduced(6, 10));

    if (usingWideLayout())
    {
        auto leftColumn = bounds.removeFromLeft(kWideLeftColumnWidth);
        bounds.removeFromLeft(kWideColumnGap);

        layoutInputSection(leftColumn.removeFromTop(kWideInputSectionHeight));
        layoutOutputSection(leftColumn);
        layoutModelSection(bounds);
        // Wide mode borrows the model column; closing stems reveals the current tab again.
        if (stemsPanel != nullptr)
        {
            for (auto* child : getChildren())
                if (child != stemsPanel.get() && child != midiPanel.get() && child->isVisible()
                    && bounds.contains(child->getBounds().getCentre()))
                {
                    modelControlsCoveredByStems.emplace_back(child);
                    child->setVisible(false);
                }
            stemsPanel->setBounds(bounds.reduced(6, 10));
        }
        return;
    }

    const auto availableHeight = bounds.getHeight();
    const auto inputSectionHeight = juce::jmin(320, availableHeight - 380);

    // The model section takes whatever is left rather than a fixed 320, so the
    // slack under the panel goes to the panel instead of sitting empty above
    // the output divider. Output is pinned to its own minimum (waveform
    // minHeight 80 plus 100 of fixed rows), so it is claimed from the bottom
    // first and never squeezed.
    layoutInputSection(bounds.removeFromTop(inputSectionHeight));
    auto outputSectionBounds = bounds.removeFromBottom(200);
    layoutModelSection(bounds);
    layoutOutputSection(outputSectionBounds);
}

void Gary4juceAudioProcessorEditor::layoutInputSection(juce::Rectangle<int> sectionBounds)
{
    auto topSectionBounds = sectionBounds;

    // ========== TOP SECTION (FlexBox Implementation) ==========
// This replaces the manual "removeFromTop(300)" approach

// Create main FlexBox for entire top section (vertical layout)
    juce::FlexBox topSectionFlexBox;
    topSectionFlexBox.flexDirection = juce::FlexBox::Direction::column;
    topSectionFlexBox.justifyContent = juce::FlexBox::JustifyContent::flexStart;

    // 1. Title area (fixed height)
    juce::Component titleComponent;
    juce::FlexItem titleItem(titleComponent);
    titleItem.height = 40;  // Title + some padding
    titleItem.margin = juce::FlexItem::Margin(8, 0, 0, 0);  // 10px top margin

    // 2. Connection status area (fixed height) - backend toggle + check connection icon
    juce::Component connectionComponent;
    juce::FlexItem connectionItem(connectionComponent);
    connectionItem.height = 60;
    connectionItem.margin = juce::FlexItem::Margin(5, 20, 5, 20);

    // 3. Recording label area (fixed height)
    juce::Component recordingLabelComponent;
    juce::FlexItem recordingLabelItem(recordingLabelComponent);
    recordingLabelItem.height = 20;  // "Recording Buffer" label
    recordingLabelItem.margin = juce::FlexItem::Margin(8, 0, 0, 0);  // 10px top margin

    // 4. Waveform area (flexible - but with constraints)
    juce::Component waveformDisplayComponent;
    juce::FlexItem waveformDisplayItem(waveformDisplayComponent);
    waveformDisplayItem.flexGrow = 1;  // Can grow
    waveformDisplayItem.minHeight = 80;  // Minimum waveform height
    waveformDisplayItem.maxHeight = 180;  // Maximum waveform height
    waveformDisplayItem.margin = juce::FlexItem::Margin(8, 20, 8, 20);  // Margins: top, right, bottom, left

    // 5. Status message area (fixed height - for "RECORDING", "READY", etc.)
    juce::Component statusComponent;
    juce::FlexItem statusItem(statusComponent);
    statusItem.height = 25;  // Status text height
    statusItem.margin = juce::FlexItem::Margin(0, 0, 0, 0);

    // 6. Input info area (fixed height - for sample count info)
    juce::Component inputInfoComponent;
    juce::FlexItem inputInfoItem(inputInfoComponent);
    inputInfoItem.height = 20;  // Sample info text height
    inputInfoItem.margin = juce::FlexItem::Margin(3, 0, 8, 0);  // 5px top, 10px bottom

    // 7. Buffer control buttons area (fixed height) - now just 1 row
    juce::Component bufferControlsComponent;
    juce::FlexItem bufferControlsItem(bufferControlsComponent);
    bufferControlsItem.height = 40;  // Height for 1 row of buttons
    bufferControlsItem.margin = juce::FlexItem::Margin(0, 20, 15, 20);  // Margins around buttons

    // Add all items to the top section FlexBox
    topSectionFlexBox.items.add(titleItem);
    topSectionFlexBox.items.add(connectionItem);
    topSectionFlexBox.items.add(recordingLabelItem);
    topSectionFlexBox.items.add(waveformDisplayItem);
    topSectionFlexBox.items.add(statusItem);
    topSectionFlexBox.items.add(inputInfoItem);
    topSectionFlexBox.items.add(bufferControlsItem);

    // Perform the layout for top section
    topSectionFlexBox.performLayout(topSectionBounds);

    // Extract the calculated bounds for each area
    titleArea = topSectionFlexBox.items[0].currentBounds.toNearestInt();
    connectionStatusArea = topSectionFlexBox.items[1].currentBounds.toNearestInt();
    recordingLabelArea = topSectionFlexBox.items[2].currentBounds.toNearestInt();
    waveformArea = topSectionFlexBox.items[3].currentBounds.toNearestInt();

    auto updatesButtonBounds = juce::Rectangle<int>(
        titleArea.getX() + 16,
        titleArea.getY() + (titleArea.getHeight() - 24) / 2,
        112,
        24);
    checkUpdatesButton.setBounds(updatesButtonBounds);

    auto licenseButtonBounds = juce::Rectangle<int>(
        titleArea.getRight() - 72,
        titleArea.getY() + (titleArea.getHeight() - 24) / 2,
        56,
        24);
    licenseButton.setBounds(licenseButtonBounds);

    auto settingsButtonBounds = juce::Rectangle<int>(
        licenseButtonBounds.getX() - 38,
        titleArea.getY() + (titleArea.getHeight() - 30) / 2,
        30,
        30);
    settingsButton.setBounds(settingsButtonBounds);

    // Upload button overlay on recording waveform (top-right corner, matching crop button style)
    auto uploadOverlayArea = juce::Rectangle<int>(
        waveformArea.getRight() - 50,
        waveformArea.getY() + 5,
        45, 25
    );
    uploadButton.setBounds(uploadOverlayArea);

    inputStatusArea = topSectionFlexBox.items[4].currentBounds.toNearestInt();
    inputInfoArea = topSectionFlexBox.items[5].currentBounds.toNearestInt();

    // Manual layout for connection status area: stacked buttons on the right
    auto buttonStackArea = connectionStatusArea.removeFromRight(96).reduced(0, 2);
    constexpr int stackGap = 4;

    auto toggleButtonBounds = buttonStackArea.removeFromTop(22).withSizeKeepingCentre(82, 22);
    buttonStackArea.removeFromTop(stackGap);
    auto checkButtonBounds = buttonStackArea.removeFromTop(34).withSizeKeepingCentre(40, 34);

    // Position the buttons
    backendToggleButton.setBounds(toggleButtonBounds);
    checkConnectionButton.setBounds(checkButtonBounds);

    // Layout buffer control buttons within their allocated space
    auto bufferControlsBounds = topSectionFlexBox.items[6].currentBounds.toNearestInt();

    // Keep the audition controls compact so Save Buffer remains the primary
    // action in this single-row layout.
    juce::FlexBox bufferButtonsFlexBox;
    bufferButtonsFlexBox.flexDirection = juce::FlexBox::Direction::row;
    bufferButtonsFlexBox.justifyContent = juce::FlexBox::JustifyContent::center;
    bufferButtonsFlexBox.alignItems = juce::FlexBox::AlignItems::center;

    bool isStandalone = juce::JUCEApplicationBase::isStandaloneApp();

    juce::FlexItem playInputItem(playInputButton);
    playInputItem.width = 30;
    playInputItem.height = 30;
    playInputItem.margin = juce::FlexItem::Margin(0, 4, 0, 0);
    bufferButtonsFlexBox.items.add(playInputItem);

    juce::FlexItem stopInputItem(stopInputButton);
    stopInputItem.width = 30;
    stopInputItem.height = 30;
    stopInputItem.margin = juce::FlexItem::Margin(0, 12, 0, 0);
    bufferButtonsFlexBox.items.add(stopInputItem);

    // Save buffer button (only in plugin mode - not needed in standalone with drag & drop)
    if (!isStandalone)
    {
        juce::FlexItem saveItem(saveBufferButton);
        saveItem.width = 150;  // Fixed width
        saveItem.height = 35;
        saveItem.margin = juce::FlexItem::Margin(0, 10, 0, 0);
        bufferButtonsFlexBox.items.add(saveItem);
    }

    // Clear buffer button (right side) - more square proportions
    juce::FlexItem clearBufferItem(clearBufferButton);
    clearBufferItem.width = 50;   // Much narrower
    clearBufferItem.height = 35;  // Same height
    clearBufferItem.margin = juce::FlexItem::Margin(0, 0, 0, 10);

    bufferButtonsFlexBox.items.add(clearBufferItem);
    bufferButtonsFlexBox.performLayout(bufferControlsBounds);

}

void Gary4juceAudioProcessorEditor::layoutModelSection(juce::Rectangle<int> sectionBounds)
{
    // ========== TAB AREA ==========
    auto tabSectionBounds = sectionBounds.reduced(20, 10);

    if (usingWideLayout())
    {
        int preferredHeight = tabSectionBounds.getHeight();

        switch (currentTab)
        {
        case ModelTab::Gary:
            // Gary's advanced block is only three rows, so grow to fit it rather than
            // swallowing the whole section the way sa3 and carey do. The 45 covers the
            // tab row and the vertical inset taken off below.
            preferredHeight = garyUI != nullptr
                ? juce::jmax(310, garyUI->getPreferredHeight() + 45)
                : 310;
            break;
        case ModelTab::Carey:
        {
            if (careyShowsAceMusic)
            {
                // The 45 is the tab row and the inset, as for yuey; the 24 is the sub-tab row.
                preferredHeight = aceMusicUI != nullptr
                    ? aceMusicUI->getPreferredHeight(tabSectionBounds.getWidth()) + 45 + 24
                    : 470;
                break;
            }
            bool advancedOpen = false;
            if (careyUI != nullptr)
            {
                switch (careyUI->getCurrentSubTab())
                {
                case CareyUI::SubTab::Lego:     advancedOpen = careyUI->getLegoAdvancedOpen(); break;
                case CareyUI::SubTab::Continue:
                case CareyUI::SubTab::Generate: advancedOpen = careyUI->getCompleteAdvancedOpen(); break;
                case CareyUI::SubTab::Cover:    advancedOpen = careyUI->getCoverAdvancedOpen(); break;
                case CareyUI::SubTab::Complete: advancedOpen = careyUI->getArrangeAdvancedOpen(); break;
                case CareyUI::SubTab::Extract:  advancedOpen = careyUI->getExtractAdvancedOpen(); break;
                }
            }
            preferredHeight = advancedOpen ? tabSectionBounds.getHeight() : 548;
            break;
        }
        case ModelTab::Terry:  preferredHeight = 430; break;
        case ModelTab::Yuey:
            preferredHeight = yueyUI != nullptr
                ? yueyUI->getPreferredHeight(tabSectionBounds.getWidth()) + 45
                : 470;
            break;
        case ModelTab::Darius: break;
        case ModelTab::Jerry:
            if (jerrySubTab == JerrySubTab::SA3)
                preferredHeight = sa3UI != nullptr && sa3UI->getAdvancedOpen()
                    ? tabSectionBounds.getHeight() : 560;
            else if (jerrySubTab == JerrySubTab::SAOS)
                preferredHeight = tabSectionBounds.getHeight();
            break;
        }

        preferredHeight = juce::jmin(preferredHeight, tabSectionBounds.getHeight());
        tabSectionBounds = tabSectionBounds.withSizeKeepingCentre(
            tabSectionBounds.getWidth(), preferredHeight);
    }

    fullTabAreaRect = tabSectionBounds.expanded(20, 10); // Expand back to account for the reduced margins

    // Tab buttons area (6 main tabs)
    tabArea = tabSectionBounds.removeFromTop(35);
    auto tabButtonWidth = tabArea.getWidth() / 6;

    garyTabButton.setBounds(tabArea.removeFromLeft(tabButtonWidth).reduced(2, 2));
    jerryTabButton.setBounds(tabArea.removeFromLeft(tabButtonWidth).reduced(2, 2));
    careyTabButton.setBounds(tabArea.removeFromLeft(tabButtonWidth).reduced(2, 2));
    yueyTabButton.setBounds(tabArea.removeFromLeft(tabButtonWidth).reduced(2, 2));
    terryTabButton.setBounds(tabArea.removeFromLeft(tabButtonWidth).reduced(2, 2));
    dariusTabButton.setBounds(tabArea.reduced(2, 2));

    // Jerry sub-tab row (between main tabs and model controls — only when Jerry is active)
    if (currentTab == ModelTab::Jerry)
    {
        auto subTabRow = tabSectionBounds.removeFromTop(24);
        int subPad = subTabRow.getWidth() / 6; // indent to roughly align under jerry tab
        auto subArea = subTabRow.reduced(subPad / 2, 1);
        constexpr int helpSize = 20;
        constexpr int helpInset = 2;

        int btnW = (subArea.getWidth() - 8) / 3;
        auto sa3Btn = subArea.withWidth(btnW);
        auto saosBtn = subArea.withLeft(subArea.getX() + btnW + 4).withWidth(btnW);
        auto foundationBtn = subArea.withLeft(subArea.getX() + (btnW + 4) * 2).withWidth(btnW);

        jerrySubTabSA3.setBounds(sa3Btn);
        jerrySubTabSAOS.setBounds(saosBtn);
        jerrySubTabFoundation.setBounds(foundationBtn);
        jerrySubTabSA3.toFront(false);
        jerrySubTabSAOS.toFront(false);
        jerrySubTabFoundation.toFront(false);

        if (helpIcon)
        {
            if (jerrySubTab == JerrySubTab::SA3)
            {
                sa3HelpButton.setBounds(sa3Btn.getRight() - helpSize - helpInset,
                                        sa3Btn.getCentreY() - helpSize / 2,
                                        helpSize, helpSize);
                sa3HelpButton.toFront(false);
            }
            else if (jerrySubTab == JerrySubTab::SAOS)
            {
                jerryHelpButton.setBounds(saosBtn.getRight() - helpSize - helpInset,
                                           saosBtn.getCentreY() - helpSize / 2,
                                           helpSize, helpSize);
                jerryHelpButton.toFront(false);
            }
            else
            {
                foundationHelpButton.setBounds(foundationBtn.getRight() - helpSize - helpInset,
                                                foundationBtn.getCentreY() - helpSize / 2,
                                                helpSize, helpSize);
                foundationHelpButton.toFront(false);
            }
        }
    }

    // darius sub-tab row, laid out like Jerry's
    if (currentTab == ModelTab::Darius)
    {
        auto subTabRow = tabSectionBounds.removeFromTop(24);
        auto subArea = subTabRow.reduced(subTabRow.getWidth() / 4, 1);
        const int btnW = (subArea.getWidth() - 8) / 3;
        dariusSubTabMRT3.setBounds(subArea.withWidth(btnW));
        dariusSubTabMRT2.setBounds(subArea.withLeft(subArea.getX() + btnW + 4).withWidth(btnW));
        dariusSubTabMRT1.setBounds(subArea.withLeft(subArea.getX() + 2 * (btnW + 4)).withWidth(btnW));
        dariusSubTabMRT3.toFront(false);
        dariusSubTabMRT2.toFront(false);
        dariusSubTabMRT1.toFront(false);
    }

    if (currentTab == ModelTab::Carey)
    {
        auto row = tabSectionBounds.removeFromTop(24);
        auto buttons = row.reduced(row.getWidth() / 6, 1);  // leaves room for the help icon beside the name
        careySubTabStep.setBounds(buttons.removeFromLeft(buttons.getWidth() / 2).reduced(2, 0));
        careySubTabMusic.setBounds(buttons.reduced(2, 0));
        aceMusicHelpButton.setBounds(careySubTabMusic.getRight() - 22, careySubTabMusic.getBounds().getCentreY() - 10, 20, 20);
        aceMusicHelpButton.toFront(false);
    }

    // Model controls area (below tabs + optional sub-tab row)
    modelControlsArea = tabSectionBounds.reduced(0, 5);

    // ========== GARY CONTROLS LAYOUT ==========
    if (garyUI)
    {
        garyUI->setBounds(modelControlsArea);
    }

    if (helpIcon && currentTab == ModelTab::Gary && garyUI)
    {
        auto titleBounds = garyUI->getTitleBounds().translated(garyUI->getX(), garyUI->getY());
        juce::Font titleFont(juce::FontOptions(16.0f, juce::Font::bold));
        const int textWidth = juce::roundToInt(titleFont.getStringWidthFloat("gary (musicgen)"));
        auto textStartX = titleBounds.getX() + (titleBounds.getWidth() - textWidth) / 2;
        auto helpBounds = juce::Rectangle<int>(
            textStartX + textWidth + 5,
            titleBounds.getY() + (titleBounds.getHeight() - 20) / 2,
            20, 20);
        garyHelpButton.setBounds(helpBounds);
    }

    if (jerryUI)
        jerryUI->setBounds(modelControlsArea);

    // When on Jerry tab, hide the title labels since sub-tab buttons serve as headers
    if (currentTab == ModelTab::Jerry)
    {
        if (sa3UI) sa3UI->setTitleVisible(false);
        if (jerryUI) jerryUI->setTitleVisible(false);
        if (foundationUI) foundationUI->setTitleVisible(false);
    }
    else
    {
        if (sa3UI) sa3UI->setTitleVisible(true);
        if (jerryUI) jerryUI->setTitleVisible(true);
        if (foundationUI) foundationUI->setTitleVisible(true);
    }

    if (sa3UI)
        sa3UI->setBounds(modelControlsArea);

    if (careyUI)
        careyUI->setBounds(modelControlsArea);
    if (aceMusicUI)
        aceMusicUI->setBounds(modelControlsArea);

    if (yueyUI)
        yueyUI->setBounds(modelControlsArea);

    if (helpIcon && currentTab == ModelTab::Yuey && yueyUI)
    {
        auto bounds = yueyUI->getTitleBounds().translated(yueyUI->getX(), yueyUI->getY());
        yueyHelpButton.setBounds(bounds.getRight() - 24, bounds.getY() + 2, 20, 20);
    }

    if (terryUI)
        terryUI->setBounds(modelControlsArea);

    if (helpIcon && currentTab == ModelTab::Terry && terryUI)
    {
        auto titleBounds = terryUI->getTitleBounds().translated(terryUI->getX(), terryUI->getY());
        juce::Font titleFont(juce::FontOptions(16.0f, juce::Font::bold));
        const int textWidth = juce::roundToInt(titleFont.getStringWidthFloat("terry (melodyflow)"));
        auto textStartX = titleBounds.getX() + (titleBounds.getWidth() - textWidth) / 2;
        auto helpBounds = juce::Rectangle<int>(
            textStartX + textWidth + 5,
            titleBounds.getY() + (titleBounds.getHeight() - 20) / 2,
            20, 20);
        terryHelpButton.setBounds(helpBounds);
    }

    if (dariusUI)
        dariusUI->setBounds(modelControlsArea);
    if (dariusMrt3UI)
        dariusMrt3UI->setBounds(modelControlsArea);
    if (dariusMrt2UI)
        dariusMrt2UI->setBounds(modelControlsArea);

    if (helpIcon && currentTab == ModelTab::Darius && dariusUI && dariusMrt3UI && dariusMrt2UI)
    {
        const bool mrt1 = dariusSubTab == DariusSubTab::MRT1;
        const bool mrt2 = dariusSubTab == DariusSubTab::MRT2;
        auto titleBounds = mrt1 ? dariusUI->getTitleBounds().translated(dariusUI->getX(), dariusUI->getY())
                         : mrt2 ? dariusMrt2UI->getTitleBounds().translated(dariusMrt2UI->getX(), dariusMrt2UI->getY())
                                : dariusMrt3UI->getTitleBounds().translated(dariusMrt3UI->getX(), dariusMrt3UI->getY());
        juce::Font titleFont(juce::FontOptions(16.0f, juce::Font::bold));
        const int textWidth = juce::roundToInt(titleFont.getStringWidthFloat(mrt1 ? "darius (magentaRT)" : mrt2 ? "darius (MRT2)" : "darius (MRT3)"));
        auto textStartX = titleBounds.getX() + (titleBounds.getWidth() - textWidth) / 2;
        auto helpBounds = juce::Rectangle<int>(
            textStartX + textWidth + 5,
            titleBounds.getY() + (titleBounds.getHeight() - 20) / 2,
            20, 20);
        dariusHelpButton.setBounds(helpBounds);
    }

    if (foundationUI)
        foundationUI->setBounds(modelControlsArea);
    // Foundation help button is positioned alongside Jerry sub-tab buttons (handled above)

}

void Gary4juceAudioProcessorEditor::layoutOutputSection(juce::Rectangle<int> sectionBounds)
{
    // ========== OUTPUT SECTION (FlexBox Implementation) ==========
    auto outputSection = sectionBounds.reduced(20, 10);

    // Create main FlexBox for output section (vertical layout)
    juce::FlexBox outputFlexBox;
    outputFlexBox.flexDirection = juce::FlexBox::Direction::column;
    outputFlexBox.justifyContent = juce::FlexBox::JustifyContent::flexStart;

    // 1. Output label (fixed height)
    juce::FlexItem labelItem(outputLabel);
    labelItem.height = 25;  // Fixed height for the label
    labelItem.margin = juce::FlexItem::Margin(0, 0, 5, 0);  // 5px bottom margin

    // 2. Waveform area (flexible - grows to fill available space)
    juce::Component waveformComponent;  // Dummy component for sizing
    juce::FlexItem waveformItem(waveformComponent);
    waveformItem.flexGrow = 1;  // This will grow to fill available space
    waveformItem.minHeight = 80;  // Minimum height so it's always visible
    waveformItem.margin = juce::FlexItem::Margin(0, 0, 10, 0);  // 10px bottom margin

    // 3. Output info text area (fixed height)
    juce::Component outputInfoComponent;  // Dummy component for text area
    juce::FlexItem outputInfoItem(outputInfoComponent);
    outputInfoItem.height = 20;  // Fixed height for info text
    outputInfoItem.margin = juce::FlexItem::Margin(0, 0, 5, 0);  // 5px bottom margin

    // 4. Button container (fixed height)
    juce::Component buttonContainer;  // Dummy component for button area
    juce::FlexItem buttonItem(buttonContainer);
    buttonItem.height = 35;  // Fixed height for buttons

    // Add items to main FlexBox
    outputFlexBox.items.add(labelItem);
    outputFlexBox.items.add(waveformItem);
    outputFlexBox.items.add(outputInfoItem);
    outputFlexBox.items.add(buttonItem);

    // Perform the layout
    outputFlexBox.performLayout(outputSection);

    // Extract the calculated bounds
    auto labelBounds = outputFlexBox.items[0].currentBounds.toNearestInt();
    auto waveformBounds = outputFlexBox.items[1].currentBounds.toNearestInt();
    auto outputInfoBounds = outputFlexBox.items[2].currentBounds.toNearestInt();
    auto buttonContainerBounds = outputFlexBox.items[3].currentBounds.toNearestInt();

    // Set component bounds based on FlexBox calculations
#if JUCE_LINUX
    copyDraggedAudioButton.setBounds(labelBounds.removeFromRight(64).reduced(2, 0));
#endif
    outputLabel.setBounds(labelBounds);
    outputWaveformArea = waveformBounds;
    outputInfoArea = outputInfoBounds;  // Store this for use in paint()

    // Create FlexBox for the three buttons (horizontal layout)
    juce::FlexBox buttonFlexBox;
    buttonFlexBox.flexDirection = juce::FlexBox::Direction::row;
    buttonFlexBox.justifyContent = juce::FlexBox::JustifyContent::spaceAround;

    // Create flex items for the three buttons (equal width)
    juce::FlexItem playItem(playOutputButton);
    playItem.flexGrow = 1;
    playItem.margin = juce::FlexItem::Margin(0, 2, 0, 2);  // 2px left/right margins

    juce::FlexItem stopItem(stopOutputButton);
    stopItem.flexGrow = 1;
    stopItem.margin = juce::FlexItem::Margin(0, 2, 0, 2);

    juce::FlexItem clearItem(clearOutputButton);
    clearItem.flexGrow = 1;
    clearItem.margin = juce::FlexItem::Margin(0, 2, 0, 2);

    // Add button items to button FlexBox
    buttonFlexBox.items.add(playItem);
    buttonFlexBox.items.add(stopItem);
    buttonFlexBox.items.add(clearItem);

    // Layout the buttons within their container
    buttonFlexBox.performLayout(buttonContainerBounds);

    // The buttons will automatically get their bounds set by FlexBox

    // Crop button as overlay (keep existing logic - positioned relative to waveform)
    auto cropOverlayArea = juce::Rectangle<int>(
        outputWaveformArea.getRight() - 50,
        outputWaveformArea.getY() + 5,
        45, 25
    );
    cropButton.setBounds(cropOverlayArea);

    // Mirrors the crop overlay at the opposite corner. The score belongs to the
    // render, so it sits on the waveform rather than in the yuey tab.
    yueyMidiButton.setBounds(outputWaveformArea.getX() + 5,
                             outputWaveformArea.getY() + 5, 50, 25);
    midiInputButton.setBounds(waveformArea.getX() + 5, waveformArea.getY() + 5, 50, 25);
    yueyScoreButton.setBounds(outputWaveformArea.getX() + 59,
                              outputWaveformArea.getY() + 5, 48, 25);

    // The stem separator's handles, bottom right of each waveform (the output's below its crop overlay).
    stemsButton.setBounds(outputWaveformArea.getRight() - 55,
                          outputWaveformArea.getBottom() - 30, 50, 25);
    stemsInputButton.setBounds(waveformArea.getRight() - 55,
                               waveformArea.getBottom() - 30, 50, 25);
}

void Gary4juceAudioProcessorEditor::updateRetryButtonState()
{
    juce::String sessionId = audioProcessor.getCurrentSessionId();  // Validates automatically
    bool hasValidSession = !sessionId.isEmpty();  // Empty if stale
    bool retryAvailable = audioProcessor.getRetryAvailable();  // Get the explicit flag

    // FIXED: Include retryAvailable in the canRetry calculation
    bool canRetry = hasValidSession && retryAvailable && !isGenerating && isServiceReachable(ServiceType::Gary);

    updateGaryButtonStates(false);
    if (garyUI)
        garyUI->setRetryButtonText("retry");

    DBG("=== RETRY BUTTON STATE UPDATE ===");
    DBG("Session ID (validated): '" + sessionId + "'");
    DBG("Has valid session: " + juce::String(hasValidSession ? "true" : "false"));
    DBG("Retry available flag: " + juce::String(retryAvailable ? "true" : "false"));
    DBG("Is generating: " + juce::String(isGenerating ? "true" : "false"));
    DBG("Is connected: " + juce::String(isConnected ? "true" : "false"));
    DBG("Can retry: " + juce::String(canRetry ? "true" : "false"));
}

void Gary4juceAudioProcessorEditor::updateContinueButtonState()
{
    updateGaryButtonStates(false);
    if (garyUI)
        garyUI->setContinueButtonText("continue");
}
