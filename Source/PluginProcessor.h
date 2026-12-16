// SPDX-FileCopyrightText: 2025-2026 Kevin Griffing
// SPDX-License-Identifier: AGPL-3.0-only

/*
  ==============================================================================
    This file contains the basic framework code for a JUCE plugin processor.
  ==============================================================================
*/
#pragma once
#include <JuceHeader.h>
#include "Utils/ServiceRequests.h"
#include <atomic>  // ADD THIS FOR ATOMIC TYPES
#include <cstdint>
#include <memory>

//==============================================================================
/**
*/
class Gary4juceAudioProcessor : public juce::AudioProcessor,
                                public juce::ChangeBroadcaster
{
public:
    //==============================================================================
    Gary4juceAudioProcessor();
    ~Gary4juceAudioProcessor() override;

    // Backend connection methods
    void checkBackendHealth();
    bool isBackendConnected() const { return backendConnected.load(); }
    void setBackendConnectionStatus(bool connected);
    void stopHealthChecks();

    // Service type enum for different ports
    enum class ServiceType { Gary, Jerry, Terry, Carey, Foundation, SA3, Yuey, Darius, AceMusic };

    struct LocalServiceHealthSnapshot
    {
        bool valid = false;
        bool garyOnline = false;
        bool terryOnline = false;
        bool jerryOnline = false;
        bool careyOnline = false;
        bool foundationOnline = false;
        bool sa3Online = false;
        bool yueyOnline = false;
        bool aceMusicOnline = false;
        bool dariusOnline = false;
        juce::int64 updatedAtMs = 0;

        int getOnlineCount() const
        {
            return (garyOnline ? 1 : 0) + (terryOnline ? 1 : 0)
                + (jerryOnline ? 1 : 0) + (careyOnline ? 1 : 0)
                + (foundationOnline ? 1 : 0) + (sa3Online ? 1 : 0)
                + (yueyOnline ? 1 : 0) + (dariusOnline ? 1 : 0) + (aceMusicOnline ? 1 : 0);
        }
    };

    LocalServiceHealthSnapshot getLocalServiceHealthSnapshot() const;
    void setLocalServiceHealthSnapshot(const LocalServiceHealthSnapshot& snapshot);
    void clearLocalServiceHealthSnapshot();
    
    // Backend URL management methods
    void setUsingLocalhost(bool useLocalhost);
    bool getIsUsingLocalhost() const { return isUsingLocalhost; }
    juce::String getCurrentBackendType() const { return isUsingLocalhost ? "local" : "remote"; }
    juce::String getServiceUrl(ServiceType service, const juce::String& endpoint) const;

    // The machine running gary4local for the local backend. Empty means this computer.
    // Per-service ports stay fixed; only the host changes. It is a machine preference
    // the editor restores, not part of the DAW project state.
    void setLocalHost(const juce::String& host);
    juce::String getLocalHost() const;
    static int getLocalServicePort(ServiceType service);
    // Accepts a hostname or IP, with or without http:// or a trailing slash. Returns
    // false for anything else (a port, a path, spaces). "localhost" and 127.0.0.1
    // normalise to the empty "this computer" value; bare IPv6 gains brackets.
    static bool normaliseLocalHost(const juce::String& input, juce::String& normalised);

    // A pairing token from gary4local's network listener (gary `listen on`). With a token and
    // another computer as the host, every service is reached through the listener's one port as
    // /<service>/..., carrying Authorization: Bearer <token>. Without both, nothing changes: the
    // per-service ports and no header, as before. Like the host, a machine preference.
    void setLocalToken(const juce::String& token);
    juce::String getLocalToken() const;
    bool isUsingListener() const;
    // Accepts the token gary4local printed in any case, with or without spaces or dashes.
    // Empty is valid and means no token. Normalises to gary-xxxxx-xxxxx-xxxxx-xxxxx.
    static bool normaliseLocalToken(const juce::String& input, juce::String& normalised);
    // The listener's prefix for a service: gary4juce's tab names.
    static juce::String getListenerRoute(ServiceType service);
    // The pure part of getServiceUrl, so tests can cover every combination. Requests to these
    // URLs open through ServiceRequests::open, which adds the token for the listener.
    static juce::String buildServiceUrl(bool usingLocalhost, const juce::String& host,
        const juce::String& token, ServiceType service, const juce::String& endpoint);

    // Session ID management for undo functionality
    // Enhanced session management with timestamps
    void setCurrentSessionId(const juce::String& sessionId);  // Update signature
    bool isSessionValid() const;  // ADD THIS - check if session is still valid
    juce::String getCurrentSessionId() const;
    void clearCurrentSessionId();

    // State management methods
    void setSavedSamples(int samples) { savedSamples = samples; }
    int getSavedSamples() const { return savedSamples.load(); }
    // Whether the recording buffer holds audio that myBuffer.wav does not: a take or loaded audio
    // not saved since, or a recording that kept going after a save.
    bool isRecordingUnsaved() const
    {
        return recordingUnsaved.load(std::memory_order_acquire)
            || atomicRecordedSamples.load(std::memory_order_acquire) != savedSamples.load();
    }
    // The recording buffer now holds what myBuffer.wav does, without writing it: the editor
    // loaded the file itself.
    void markRecordingSaved(int samples) { savedSamples = samples; recordingUnsaved = false; }
    
    void setTransformRecording(bool useRecording) { transformRecording = useRecording; }
    bool getTransformRecording() const { return transformRecording.load(); }

    // Recording buffer methods - REMOVE INLINE IMPLEMENTATIONS
    bool isRecording() const;  // Declaration only - implementation in .cpp
    float getRecordingProgress() const;  // Declaration only - implementation in .cpp
    bool saveRecordingToFile(const juce::File& file);
    // Imports may be longer than live recording, and grow storage only when needed.
    static constexpr double kMaximumImportedAudioSeconds = 600.0;
    bool loadAudioIntoRecordingBuffer(const juce::AudioBuffer<float>& sourceBuffer);
    void clearRecordingBuffer();
    const juce::AudioBuffer<float>& getRecordingBuffer() const { return recordingBuffer; }
    int getRecordedSamples() const;  // Declaration only - implementation in .cpp
    int getMaxRecordingSamples() const { return maxRecordingSamples; }  // ADD THIS
    double getCurrentSampleRate() const { return currentSampleRate; }

    //==============================================================================
    void prepareToPlay(double sampleRate, int samplesPerBlock) override;
    void releaseResources() override;

#ifndef JucePlugin_PreferredChannelConfigurations
    bool isBusesLayoutSupported(const BusesLayout& layouts) const override;
#endif

    void processBlock(juce::AudioBuffer<float>&, juce::MidiBuffer&) override;

    //==============================================================================
    juce::AudioProcessorEditor* createEditor() override;
    bool hasEditor() const override;

    //==============================================================================
    const juce::String getName() const override;
    bool acceptsMidi() const override;
    bool producesMidi() const override;
    bool isMidiEffect() const override;
    double getTailLengthSeconds() const override;

    //==============================================================================
    int getNumPrograms() override;
    int getCurrentProgram() override;
    void setCurrentProgram(int index) override;
    const juce::String getProgramName(int index) override;
    void changeProgramName(int index, const juce::String& newName) override;

    //==============================================================================
    void getStateInformation(juce::MemoryBlock& destData) override;
    void setStateInformation(const void* data, int sizeInBytes) override;

    void setUndoTransformAvailable(bool available) { undoTransformAvailable = available; }
    bool getUndoTransformAvailable() const { return undoTransformAvailable.load(); }

    // Retry availability methods (similar to undo methods)
    void setRetryAvailable(bool available) { retryAvailable.store(available); }
    bool getRetryAvailable() const { return retryAvailable.load(); }

    double getCurrentBPM() const { return currentBPM.load(); }
    int getDariusBeatsPerBar() const { return dariusBeatsPerBar.load(); }
    double getDariusBeatBpm() const { return dariusBeatBpm.load(); }

    // Carey lyrics persistence - one shared lyrics text across all tabs (message thread only)
    void setCareyLyrics(const juce::String& text) { careyLyrics = text; DBG("[carey-processor] lyrics saved: '" + text.substring(0, 40) + "'"); }
    juce::String getCareyLyrics() const { return careyLyrics; }

    void setCareyLanguage(const juce::String& lang) { careyLanguage = lang; }
    juce::String getCareyLanguage() const { return careyLanguage; }

    // Foundation UI state persistence
    void setFoundationState(const juce::String& json) { foundationState = json; }
    juce::String getFoundationState() const { return foundationState; }

    // Versioned editor configuration. The editor is a disposable host-owned
    // view, so durable control state must live with the processor.
    void setEditorState(const juce::String& json);
    juce::String getEditorState() const;
    std::uint64_t getHostStateRevision() const noexcept
    {
        return hostStateRevision.load(std::memory_order_acquire);
    }

    // Output audio playback control (for host audio)
    void loadOutputAudioForPlayback(const juce::File& audioFile);
    bool loadRecordingAudioForPlayback();
    void startOutputPlayback(double fromPosition = 0.0);
    void pauseOutputPlayback();
    void stopOutputPlayback();
    void seekOutputPlayback(double positionInSeconds);
    bool getIsPlayingOutput() const { return isPlayingOutputAudio.load(); }
    bool getIsPausedOutput() const { return isPausedOutputAudio.load(); }
    double getOutputPlaybackPosition() const { return outputPlaybackPosition.load(); }
    double getOutputAudioDuration() const { return outputAudioDuration.load(); }
    int getOutputPlaybackRenderPulse() const { return outputPlaybackRenderPulse.load(); }

private:
    //==============================================================================
    JUCE_DECLARE_NON_COPYABLE_WITH_LEAK_DETECTOR(Gary4juceAudioProcessor)

    class BackendHealthChecker;

    // Backend connection state
    std::atomic<bool> backendConnected{ false };
    std::unique_ptr<BackendHealthChecker> backendHealthChecker;
    std::shared_ptr<std::atomic<bool>> backendHealthCallbackToken;
    
    // Backend URL management
    bool isUsingLocalhost = false;
    juce::String backendBaseUrl = "https://g4l.thecollabagepatch.com"; // Default to remote
    mutable juce::SpinLock localHostLock;
    juce::String localHost; // empty = this computer
    juce::String localToken; // empty = no listener; guarded by localHostLock
    void localTargetChanged();
    mutable juce::SpinLock localHealthSnapshotLock;
    LocalServiceHealthSnapshot localHealthSnapshot;

    // Thread safety - PUT THESE FIRST
    juce::CriticalSection bufferLock;
    std::atomic<int> atomicRecordedSamples{ 0 };
    std::atomic<bool> atomicRecording{ false };
    std::atomic<bool> recordingStartPending{ false };
    std::atomic<bool> recordingStopPending{ false };
    std::atomic<bool> recordingUnsaved{ false };

    // Recording buffer state
    juce::AudioBuffer<float> recordingBuffer;
    juce::AudioBuffer<float> deferredRecordingBuffer;
    int bufferWritePosition = 0;
    int recordedSamples = 0;
    int deferredRecordingSamples = 0;
    int maxDeferredRecordingSamples = 0;
    bool deferredRecordingOverflowed = false;
    bool recording = false;
    bool wasPlaying = false;  // To detect transport state changes
    double currentSampleRate = 44100.0;  // Default fallback, updated in prepareToPlay()

    // Recording settings
    static constexpr double recordingLengthSeconds = 300.0;  // Supports localhost Carey generation up to five minutes
    static constexpr double deferredRecordingLengthSeconds = 2.0;
    int maxRecordingSamples = 0;  // Will be calculated based on sample rate

    std::atomic<double> currentBPM{ 120.0 };  // Thread-safe BPM storage
    std::atomic<int> dariusBeatsPerBar{ 0 };
    std::atomic<double> dariusBeatBpm{ 0.0 };

    // Session ID for undo functionality (persists even when UI is destroyed)
    juce::String currentSessionId;
    juce::int64 sessionTimestamp{ 0 };
    static constexpr juce::int64 SESSION_TIMEOUT_MS = 3600000;  // ADD THIS

    // State that needs to survive editor destruction
    std::atomic<int> savedSamples{0};
    std::atomic<bool> transformRecording{ false };  // Default to output (to match UI default)
    std::atomic<bool> undoTransformAvailable{ false };
    std::atomic<bool> retryAvailable{ false };

    // Carey lyrics/language persistence - shared across all tabs (survives editor destruction + plugin restart)
    juce::String careyLyrics;
    juce::String careyLanguage = "en";

    // Foundation UI state persistence
    juce::String foundationState;

    mutable juce::CriticalSection editorStateLock;
    juce::String editorState;
    std::atomic<std::uint64_t> hostStateRevision { 0 };

    struct OutputPlaybackData
    {
        juce::AudioBuffer<float> buffer;
        double sampleRate = 44100.0;
        double durationSeconds = 0.0;
    };

    // Output audio playback state (for host audio mixing)
    std::shared_ptr<const OutputPlaybackData> outputPlaybackData;
    std::atomic<bool> isPlayingOutputAudio{false};
    std::atomic<bool> isPausedOutputAudio{false};
    std::atomic<double> outputPlaybackPosition{0.0};  // In seconds
    std::atomic<double> outputAudioDuration{0.0};     // Total duration in seconds
    std::atomic<double> outputAudioSampleRate{44100.0};
    std::atomic<int> outputPlaybackReadPosition{ 0 };  // In samples
    std::atomic<int> outputPlaybackRenderPulse{ 0 };

    // Private methods
    void startRecording();
    void stopRecording();
    void requestRecordingStartFromAudioThread() noexcept;
    void requestRecordingStopFromAudioThread() noexcept;
    void applyPendingRecordingStateFromAudioThread(int totalNumInputChannels, bool& stoppedThisBlock);
    void copyInputBlockToRecordingBuffer(const juce::AudioBuffer<float>& sourceBuffer,
                                         int totalNumInputChannels,
                                         int numSamples);
    void appendDeferredRecordingBlock(const juce::AudioBuffer<float>& sourceBuffer,
                                      int totalNumInputChannels,
                                      int numSamples);
    void flushDeferredRecordingBlocks(int totalNumInputChannels);
    void stopRecordingNonBlocking() noexcept;
};
