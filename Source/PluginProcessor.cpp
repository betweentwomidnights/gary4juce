// SPDX-FileCopyrightText: 2025-2026 Kevin Griffing
// SPDX-License-Identifier: AGPL-3.0-only

/*
  ==============================================================================
    This file contains the basic framework code for a JUCE plugin processor.
  ==============================================================================
*/

#include "PluginProcessor.h"
#include "PluginEditor.h"

namespace
{
    bool backendHealthBodyLooksOnline(const juce::String& responseText)
    {
        const auto trimmed = responseText.trim();
        if (trimmed.isEmpty())
            return false;

        auto parsed = juce::JSON::parse(trimmed);
        auto* jsonObj = parsed.getDynamicObject();
        if (jsonObj == nullptr)
            return false;

        const auto status = jsonObj->getProperty("status").toString().trim().toLowerCase();
        if (status.isEmpty())
            return false;

        if (status == "unhealthy" || status == "failed" || status == "down" || status == "error")
            return false;

        return status == "live" || status == "healthy" || status == "ok"
            || status == "ready" || status == "online";
    }

    bool backendHealthResponseLooksOnline(int statusCode, const juce::String& responseText)
    {
        if (statusCode != 0 && (statusCode < 200 || statusCode >= 400))
            return false;

        return backendHealthBodyLooksOnline(responseText);
    }
}

class Gary4juceAudioProcessor::BackendHealthChecker final : public juce::Thread
{
public:
    struct Result
    {
        bool success = false;
    };

    using Callback = std::function<void(Result)>;

    BackendHealthChecker()
        : juce::Thread("gary4juce backend health checker")
    {
        startThread();
    }

    ~BackendHealthChecker() override
    {
        stop();
    }

    void startCheck(const juce::String& url, Callback callback)
    {
        const auto requestId = latestRequestId.fetch_add(1) + 1;

        {
            const juce::ScopedLock lock(stateLock);
            pendingUrl = url;
            pendingCallback = std::move(callback);
            pendingRequestId = requestId;
            hasPendingRequest = true;
        }

        wakeEvent.signal();
    }

    void cancelPending()
    {
        latestRequestId.fetch_add(1);

        {
            const juce::ScopedLock lock(stateLock);
            hasPendingRequest = false;
            pendingUrl.clear();
            pendingCallback = {};
            pendingRequestId = 0;
        }

        wakeEvent.signal();
    }

    void stop()
    {
        cancelPending();
        signalThreadShouldExit();
        wakeEvent.signal();
        stopThread(4000);
    }

    void run() override
    {
        while (!threadShouldExit())
        {
            wakeEvent.wait(-1);

            if (threadShouldExit())
                break;

            juce::String url;
            Callback callback;
            int requestId = 0;

            {
                const juce::ScopedLock lock(stateLock);
                if (!hasPendingRequest)
                    continue;

                url = pendingUrl;
                callback = pendingCallback;
                requestId = pendingRequestId;
                hasPendingRequest = false;
            }

            if (threadShouldExit() || url.isEmpty())
                continue;

            Result result;
            juce::URL healthUrl(url);
            int statusCode = 0;

            std::unique_ptr<juce::InputStream> stream(
                ServiceRequests::open(healthUrl,
                    juce::URL::InputStreamOptions(juce::URL::ParameterHandling::inAddress)
                        .withConnectionTimeoutMs(3000)
                        .withStatusCode(&statusCode)
                        .withExtraHeaders("Accept: application/json")
                )
            );

            if (threadShouldExit())
                continue;

            if (stream != nullptr)
            {
                const auto responseText = stream->readEntireStreamAsString();
                result.success = backendHealthResponseLooksOnline(statusCode, responseText);

                if (!result.success)
                {
                    DBG("Backend health check failed (HTTP " + juce::String(statusCode) + "): "
                        + responseText.trim().substring(0, 120));
                }
            }

            if (threadShouldExit() || requestId != latestRequestId.load())
                continue;

            if (callback)
            {
                juce::MessageManager::callAsync([callback = std::move(callback), result]() mutable
                {
                    callback(result);
                });
            }
        }
    }

private:
    juce::CriticalSection stateLock;
    juce::WaitableEvent wakeEvent;
    juce::String pendingUrl;
    Callback pendingCallback;
    std::atomic<int> latestRequestId{ 0 };
    int pendingRequestId = 0;
    bool hasPendingRequest = false;
};

//==============================================================================
Gary4juceAudioProcessor::Gary4juceAudioProcessor()
#ifndef JucePlugin_PreferredChannelConfigurations
    : AudioProcessor(BusesProperties()
#if ! JucePlugin_IsMidiEffect
#if ! JucePlugin_IsSynth
        .withInput("Input", juce::AudioChannelSet::stereo(), true)
#endif
        .withOutput("Output", juce::AudioChannelSet::stereo(), true)
#endif
    )
#endif
{
    DBG("=== PROCESSOR CREATED ===");
    backendHealthCallbackToken = std::make_shared<std::atomic<bool>>(true);
    backendHealthChecker = std::make_unique<BackendHealthChecker>();
}

Gary4juceAudioProcessor::~Gary4juceAudioProcessor()
{
    DBG("=== PROCESSOR DESTROYED ===");
    DBG("=== STOPPING PROCESSOR BACKGROUND OPERATIONS ===");

    if (backendHealthCallbackToken)
    {
        backendHealthCallbackToken->store(false);
        backendHealthCallbackToken.reset();
    }

    if (backendHealthChecker != nullptr)
    {
        backendHealthChecker->cancelPending();
        backendHealthChecker->stop();
        backendHealthChecker.reset();
    }
}

void Gary4juceAudioProcessor::stopHealthChecks()
{
    DBG("Stopping health checks - cancelling pending requests");

    if (backendHealthChecker != nullptr)
        backendHealthChecker->cancelPending();
}

void Gary4juceAudioProcessor::checkBackendHealth()
{
    if (backendHealthChecker == nullptr || backendHealthCallbackToken == nullptr)
    {
        DBG("Health check aborted - checker unavailable");
        return;
    }

    const auto healthUrl = backendBaseUrl + "/health";
    auto weakCallbackToken = std::weak_ptr<std::atomic<bool>>(backendHealthCallbackToken);

    DBG("Checking backend health at: " + backendBaseUrl);

    backendHealthChecker->startCheck(healthUrl, [this, weakCallbackToken](BackendHealthChecker::Result result)
    {
        auto callbackToken = weakCallbackToken.lock();
        if (callbackToken == nullptr || !callbackToken->load())
            return;

        setBackendConnectionStatus(result.success);
    });
}

void Gary4juceAudioProcessor::setBackendConnectionStatus(bool connected)
{
    const auto previous = backendConnected.exchange(connected);

    if (previous != connected)
    {
        DBG("Backend connection status changed: " + juce::String(connected ? "Connected" : "Disconnected"));
        sendChangeMessage();
    }
}

Gary4juceAudioProcessor::LocalServiceHealthSnapshot
Gary4juceAudioProcessor::getLocalServiceHealthSnapshot() const
{
    const juce::SpinLock::ScopedLockType lock(localHealthSnapshotLock);
    return localHealthSnapshot;
}

void Gary4juceAudioProcessor::setLocalServiceHealthSnapshot(
    const LocalServiceHealthSnapshot& snapshot)
{
    const juce::SpinLock::ScopedLockType lock(localHealthSnapshotLock);
    localHealthSnapshot = snapshot;
}

void Gary4juceAudioProcessor::clearLocalServiceHealthSnapshot()
{
    const juce::SpinLock::ScopedLockType lock(localHealthSnapshotLock);
    localHealthSnapshot = {};
}

//==============================================================================
// Backend URL management methods

juce::String Gary4juceAudioProcessor::getServiceUrl(ServiceType service, const juce::String& endpoint) const
{
    juce::String host, token;
    {
        const juce::SpinLock::ScopedLockType lock(localHostLock);
        host = localHost;
        token = localToken;
    }
    return buildServiceUrl(isUsingLocalhost, host, token, service, endpoint);
}

juce::String Gary4juceAudioProcessor::buildServiceUrl(bool usingLocalhost, const juce::String& host,
    const juce::String& token, ServiceType service, const juce::String& endpoint)
{
    if (usingLocalhost)
    {
        // A token only means something for another computer: this one keeps its own ports.
        if (host.isNotEmpty() && token.isNotEmpty())
            return "http://" + host + ":" + juce::String(ServiceRequests::kListenerPort) + "/"
                + getListenerRoute(service) + endpoint;

        return "http://" + (host.isEmpty() ? juce::String("localhost") : host) + ":"
            + juce::String(getLocalServicePort(service)) + endpoint;
    }

    // Remote backend
    switch (service)
    {
        case ServiceType::Carey:
            return "https://g4l.thecollabagepatch.com/carey" + endpoint;
        case ServiceType::Foundation:
            return "https://g4l.thecollabagepatch.com/foundation" + endpoint;
        case ServiceType::SA3:
            return "https://g4l.thecollabagepatch.com/sa3" + endpoint;
        case ServiceType::Yuey:
            return "https://g4l.thecollabagepatch.com/yuey" + endpoint;
        case ServiceType::Darius:
            return "https://g4l.thecollabagepatch.com/darius" + endpoint;
        case ServiceType::AceMusic:
            return "https://g4l.thecollabagepatch.com/acemusic" + endpoint;
        default:
            return "https://g4l.thecollabagepatch.com" + endpoint;
    }
}

int Gary4juceAudioProcessor::getLocalServicePort(ServiceType service)
{
    switch (service)
    {
        case ServiceType::Gary:       return 8000;
        case ServiceType::Terry:      return 8002;
        case ServiceType::Jerry:      return 8005;
        case ServiceType::Carey:      return 8003;
        case ServiceType::Foundation: return 8015;
        case ServiceType::SA3:        return 8006;
        case ServiceType::Yuey:       return 8007;
        case ServiceType::Darius:     return 8008;
        case ServiceType::AceMusic:   return 8009;
        default:                      return 8000;
    }
}

bool Gary4juceAudioProcessor::normaliseLocalHost(const juce::String& input, juce::String& normalised)
{
    auto host = input.trim();
    if (host.startsWithIgnoreCase("http://"))
        host = host.substring(7);
    else if (host.startsWithIgnoreCase("https://"))
        host = host.substring(8);
    while (host.endsWithChar('/'))
        host = host.dropLastCharacters(1);
    host = host.toLowerCase();

    // The listener's own address, as Gary prints it or a browser shows it: keep the host.
    // Only for a name, an IPv4 address or a bracketed IPv6 address, where the port can't
    // be part of the address itself.
    const auto listenerPort = ":" + juce::String(ServiceRequests::kListenerPort);
    if (host.endsWith(listenerPort))
    {
        const auto withoutPort = host.dropLastCharacters(listenerPort.length());
        if (!withoutPort.containsChar(':') || withoutPort.endsWithChar(']'))
            host = withoutPort;
    }

    if (host.isEmpty() || host == "localhost" || host == "127.0.0.1"
        || host == "::1" || host == "[::1]")
    {
        normalised.clear();
        return true;
    }

    if (!host.containsOnly("abcdefghijklmnopqrstuvwxyz0123456789.-:[]"))
        return false;

    const bool bracketed = host.startsWithChar('[') && host.endsWithChar(']');
    const auto inner = bracketed ? host.substring(1, host.length() - 1) : host;
    if (inner.isEmpty() || inner.containsAnyOf("[]"))
        return false;

    const int colons = inner.retainCharacters(":").length();
    if (colons == 1 || (bracketed && colons == 0))
        return false; // host:port, or brackets around a name - the ports are fixed

    normalised = colons > 1 ? "[" + inner + "]" : inner;
    return true;
}

juce::String Gary4juceAudioProcessor::getLocalHost() const
{
    const juce::SpinLock::ScopedLockType lock(localHostLock);
    return localHost;
}

void Gary4juceAudioProcessor::setLocalHost(const juce::String& host)
{
    juce::String normalised;
    if (!normaliseLocalHost(host, normalised))
        normalised.clear();

    {
        const juce::SpinLock::ScopedLockType lock(localHostLock);
        if (localHost == normalised)
            return;
        localHost = normalised;
    }

    localTargetChanged();
}

void Gary4juceAudioProcessor::localTargetChanged()
{
    {
        const juce::SpinLock::ScopedLockType lock(localHostLock);
        ServiceRequests::setListener(localHost, localToken);
    }

    // Health from the previous machine, or through the previous token, says nothing about this one.
    clearLocalServiceHealthSnapshot();

    if (isUsingLocalhost)
    {
        backendBaseUrl = getServiceUrl(ServiceType::Gary, "");
        setBackendConnectionStatus(false);
        checkBackendHealth();
    }
}

bool Gary4juceAudioProcessor::normaliseLocalToken(const juce::String& input, juce::String& normalised)
{
    // gary4local's listener ignores case, spaces and dashes, and so does this.
    const auto compact = input.removeCharacters(" \t\r\n-").toLowerCase();
    if (compact.isEmpty())
    {
        normalised.clear();
        return true;
    }

    // "gary" and 20 Crockford base32 symbols: 100 random bits, no i, l, o or u.
    constexpr int kSymbols = 20;
    if (!compact.startsWith("gary") || compact.length() != 4 + kSymbols)
        return false;
    const auto symbols = compact.substring(4);
    if (!symbols.containsOnly("0123456789abcdefghjkmnpqrstvwxyz"))
        return false;

    normalised = "gary";
    for (int i = 0; i < kSymbols; i += 5)
        normalised << "-" << symbols.substring(i, i + 5);
    return true;
}

juce::String Gary4juceAudioProcessor::getLocalToken() const
{
    const juce::SpinLock::ScopedLockType lock(localHostLock);
    return localToken;
}

void Gary4juceAudioProcessor::setLocalToken(const juce::String& token)
{
    juce::String normalised;
    if (!normaliseLocalToken(token, normalised))
        normalised.clear();

    bool hostIsElsewhere = false;
    {
        const juce::SpinLock::ScopedLockType lock(localHostLock);
        if (localToken == normalised)
            return;
        localToken = normalised;
        hostIsElsewhere = localHost.isNotEmpty();
    }

    // For this computer the token changes nothing that is sent.
    if (hostIsElsewhere)
        localTargetChanged();
}

bool Gary4juceAudioProcessor::isUsingListener() const
{
    const juce::SpinLock::ScopedLockType lock(localHostLock);
    return isUsingLocalhost && localHost.isNotEmpty() && localToken.isNotEmpty();
}

juce::String Gary4juceAudioProcessor::getListenerRoute(ServiceType service)
{
    switch (service)
    {
        case ServiceType::Gary:       return "gary";
        case ServiceType::Terry:      return "terry";
        case ServiceType::Jerry:      return "jerry";
        case ServiceType::Carey:      return "carey";
        case ServiceType::Foundation: return "foundation";
        case ServiceType::SA3:        return "sa3";
        case ServiceType::Yuey:       return "yuey";
        case ServiceType::AceMusic:   return "acemusic";
        case ServiceType::Darius:     return "darius";
        default:                      return "gary";
    }
}

void Gary4juceAudioProcessor::setUsingLocalhost(bool useLocalhost)
{
    if (isUsingLocalhost != useLocalhost)
    {
        isUsingLocalhost = useLocalhost;

        // Update base URL for health checks (use Gary service as default)
        backendBaseUrl = getServiceUrl(ServiceType::Gary, "");

        DBG("Backend switched to: " + getCurrentBackendType());
        DBG("New base URL: " + backendBaseUrl);

        // FIRST: Reset connection state and notify editor immediately
        setBackendConnectionStatus(false);

        // THEN: Check health with new URL (this will update to true if backend is running)
        checkBackendHealth();
    }
}

//==============================================================================
// Session ID management methods

void Gary4juceAudioProcessor::setCurrentSessionId(const juce::String& sessionId)
{
    currentSessionId = sessionId;
    sessionTimestamp = juce::Time::getCurrentTime().toMilliseconds();  // ADD THIS
    DBG("Session ID stored in processor: " + sessionId);
    DBG("Session timestamp set to: " + juce::String(sessionTimestamp));
}

juce::String Gary4juceAudioProcessor::getCurrentSessionId() const
{
    // Check if session is still valid before returning it
    if (!isSessionValid())
    {
        DBG("getCurrentSessionId() called but session is stale - returning empty");
        return "";  // Return empty string for stale sessions
    }

    DBG("getCurrentSessionId() called, returning: '" + currentSessionId + "' (age: " +
        juce::String((juce::Time::getCurrentTime().toMilliseconds() - sessionTimestamp) / 1000) + "s)");
    return currentSessionId;
}

void Gary4juceAudioProcessor::clearCurrentSessionId()
{
    currentSessionId = "";
    sessionTimestamp = 0;  // ADD THIS
    DBG("Session ID and timestamp cleared from processor");
}

bool Gary4juceAudioProcessor::isSessionValid() const
{
    if (currentSessionId.isEmpty())
        return false;

    if (sessionTimestamp == 0)
        return false;  // No timestamp set

    auto currentTime = juce::Time::getCurrentTime().toMilliseconds();
    auto sessionAge = currentTime - sessionTimestamp;

    bool isValid = sessionAge < SESSION_TIMEOUT_MS;

    if (!isValid)
    {
        DBG("Session is stale - Age: " + juce::String(sessionAge / 1000) + "s, Timeout: " +
            juce::String(SESSION_TIMEOUT_MS / 1000) + "s");
    }

    return isValid;
}

void Gary4juceAudioProcessor::setEditorState(const juce::String& json)
{
    const juce::ScopedLock lock(editorStateLock);
    editorState = json;
}

juce::String Gary4juceAudioProcessor::getEditorState() const
{
    const juce::ScopedLock lock(editorStateLock);
    return editorState;
}

//==============================================================================
// Recording buffer methods

void Gary4juceAudioProcessor::startRecording()
{
    DBG("Starting recording...");
    juce::ScopedLock lock(bufferLock);

    recordingStartPending.store(false);
    recordingStopPending.store(false);
    bufferWritePosition = 0;
    recordedSamples = 0;
    deferredRecordingSamples = 0;
    deferredRecordingOverflowed = false;
    atomicRecordedSamples = 0;
    recordingUnsaved = true;
    recording = true;
    atomicRecording = true;
}

void Gary4juceAudioProcessor::stopRecording()
{
    juce::ScopedLock lock(bufferLock);

    DBG("Stopping recording. Recorded " + juce::String(recordedSamples) + " samples");
    recordingStartPending.store(false);
    recordingStopPending.store(false);
    recording = false;
    atomicRecording = false;
    atomicRecordedSamples = recordedSamples;
}

void Gary4juceAudioProcessor::requestRecordingStartFromAudioThread() noexcept
{
    recordingStopPending.store(false, std::memory_order_release);
    recordingStartPending.store(true, std::memory_order_release);
}

void Gary4juceAudioProcessor::requestRecordingStopFromAudioThread() noexcept
{
    recordingStartPending.store(false, std::memory_order_release);
    recordingStopPending.store(true, std::memory_order_release);
}

void Gary4juceAudioProcessor::applyPendingRecordingStateFromAudioThread(int totalNumInputChannels,
                                                                        bool& stoppedThisBlock)
{
    if (recordingStopPending.exchange(false, std::memory_order_acq_rel))
    {
        flushDeferredRecordingBlocks(totalNumInputChannels);
        DBG("Stopping recording. Recorded " + juce::String(recordedSamples) + " samples");
        recording = false;
        stoppedThisBlock = true;
        atomicRecording.store(false, std::memory_order_release);
        atomicRecordedSamples.store(recordedSamples, std::memory_order_release);
    }

    if (recordingStartPending.exchange(false, std::memory_order_acq_rel))
    {
        DBG("Starting recording...");
        bufferWritePosition = 0;
        recordedSamples = 0;
        atomicRecordedSamples.store(0, std::memory_order_release);
        recordingUnsaved.store(true, std::memory_order_release);
        recording = true;
        atomicRecording.store(true, std::memory_order_release);
    }
}

void Gary4juceAudioProcessor::copyInputBlockToRecordingBuffer(const juce::AudioBuffer<float>& sourceBuffer,
                                                              int totalNumInputChannels,
                                                              int numSamples)
{
    if (!recording || recordedSamples >= maxRecordingSamples || numSamples <= 0)
        return;

    const int samplesToRecord = juce::jmin(numSamples, maxRecordingSamples - recordedSamples);
    if (samplesToRecord <= 0)
        return;

    for (int channel = 0; channel < juce::jmin(totalNumInputChannels, recordingBuffer.getNumChannels()); ++channel)
        recordingBuffer.copyFrom(channel, bufferWritePosition, sourceBuffer, channel, 0, samplesToRecord);

    bufferWritePosition += samplesToRecord;
    recordedSamples += samplesToRecord;
    atomicRecordedSamples.store(recordedSamples, std::memory_order_release);

    if (recordedSamples >= maxRecordingSamples)
    {
        DBG("Recording buffer full - stopped recording");
        recording = false;
        atomicRecording.store(false, std::memory_order_release);
    }
}

void Gary4juceAudioProcessor::appendDeferredRecordingBlock(const juce::AudioBuffer<float>& sourceBuffer,
                                                           int totalNumInputChannels,
                                                           int numSamples)
{
    if (numSamples <= 0 || maxDeferredRecordingSamples <= 0)
        return;

    const int availableSamples = maxDeferredRecordingSamples - deferredRecordingSamples;
    const int samplesToDefer = juce::jmin(numSamples, availableSamples);

    if (samplesToDefer <= 0)
    {
        if (!deferredRecordingOverflowed)
        {
            DBG("Deferred recording buffer full - dropping input while waiting for recording lock");
            deferredRecordingOverflowed = true;
        }
        return;
    }

    deferredRecordingBuffer.clear(deferredRecordingSamples, samplesToDefer);

    for (int channel = 0; channel < juce::jmin(totalNumInputChannels, deferredRecordingBuffer.getNumChannels()); ++channel)
        deferredRecordingBuffer.copyFrom(channel, deferredRecordingSamples, sourceBuffer, channel, 0, samplesToDefer);

    deferredRecordingSamples += samplesToDefer;

    if (samplesToDefer < numSamples && !deferredRecordingOverflowed)
    {
        DBG("Deferred recording buffer overflowed - dropping " + juce::String(numSamples - samplesToDefer) + " samples");
        deferredRecordingOverflowed = true;
    }
}

void Gary4juceAudioProcessor::flushDeferredRecordingBlocks(int totalNumInputChannels)
{
    if (deferredRecordingSamples <= 0)
        return;

    if (!recording || recordedSamples >= maxRecordingSamples)
    {
        deferredRecordingSamples = 0;
        deferredRecordingOverflowed = false;
        return;
    }

    const int samplesToFlush = juce::jmin(deferredRecordingSamples, maxRecordingSamples - recordedSamples);
    if (samplesToFlush > 0)
    {
        const int channelsToFlush = juce::jmin(totalNumInputChannels,
            juce::jmin(recordingBuffer.getNumChannels(), deferredRecordingBuffer.getNumChannels()));
        for (int channel = 0; channel < channelsToFlush; ++channel)
            recordingBuffer.copyFrom(channel, bufferWritePosition, deferredRecordingBuffer, channel, 0, samplesToFlush);

        bufferWritePosition += samplesToFlush;
        recordedSamples += samplesToFlush;
        atomicRecordedSamples.store(recordedSamples, std::memory_order_release);
    }

    deferredRecordingSamples = 0;
    deferredRecordingOverflowed = false;

    if (recordedSamples >= maxRecordingSamples)
    {
        DBG("Recording buffer full - stopped recording");
        recording = false;
        atomicRecording.store(false, std::memory_order_release);
    }
}

void Gary4juceAudioProcessor::stopRecordingNonBlocking() noexcept
{
    requestRecordingStopFromAudioThread();
    atomicRecording.store(false, std::memory_order_release);

    if (bufferLock.tryEnter())
    {
        recordingStartPending.store(false, std::memory_order_release);
        recordingStopPending.store(false, std::memory_order_release);
        recording = false;
        atomicRecordedSamples.store(recordedSamples, std::memory_order_release);
        bufferLock.exit();
    }
}

void Gary4juceAudioProcessor::clearRecordingBuffer()
{
    juce::ScopedLock lock(bufferLock);

    recordingStartPending = false;
    recordingStopPending = false;
    recordingBuffer.clear();
    bufferWritePosition = 0;
    recordedSamples = 0;
    deferredRecordingSamples = 0;
    deferredRecordingOverflowed = false;
    atomicRecordedSamples = 0;
    recording = false;
    atomicRecording = false;
    
    // CRITICAL: Clear saved samples too
    savedSamples = 0;
    recordingUnsaved = false;
    
    DBG("Recording buffer cleared and saved samples reset");
}

bool Gary4juceAudioProcessor::saveRecordingToFile(const juce::File& file)
{
    DBG("saveRecordingToFile called with: " + file.getFullPathName());

    // Take a thread-safe snapshot of the recording buffer
    juce::AudioBuffer<float> tempBuffer;
    int snapshotSamples = 0;
    int snapshotChannels = 0;
    double snapshotSampleRate = 0.0;

    {
        juce::ScopedLock lock(bufferLock);

        snapshotSamples = recordedSamples;
        snapshotChannels = recordingBuffer.getNumChannels();
        snapshotSampleRate = currentSampleRate;

        if (snapshotSamples <= 0)
        {
            DBG("No recorded samples to save");
            return false;
        }

        DBG("Creating temp buffer with " + juce::String(snapshotSamples) + " samples, " +
            juce::String(snapshotChannels) + " channels");

        // Create temp buffer and copy data while holding the lock
        try
        {
            tempBuffer.setSize(snapshotChannels, snapshotSamples);
        }
        catch (const std::bad_alloc&)
        {
            return false;
        }

        for (int channel = 0; channel < snapshotChannels; ++channel)
        {
            tempBuffer.copyFrom(channel, 0, recordingBuffer, channel, 0, snapshotSamples);
        }
    }
    // Lock is released here, safe to do file I/O

    if (snapshotChannels <= 0 || snapshotSampleRate <= 0.0)
    {
        DBG("Invalid recording format while saving");
        return false;
    }

    const auto parentResult = file.getParentDirectory().createDirectory();
    if (!parentResult.wasOk())
    {
        DBG("Failed to create recording directory: " + parentResult.getErrorMessage());
        return false;
    }

    const auto temporaryFile = file.getParentDirectory().getNonexistentChildFile(
        file.getFileNameWithoutExtension() + ".writing", file.getFileExtension(), true);
    DBG("Creating file output stream...");

    std::unique_ptr<juce::FileOutputStream> fileStream(temporaryFile.createOutputStream());

    if (fileStream == nullptr || !fileStream->openedOk())
    {
        DBG("Failed to create file output stream for: " + file.getFullPathName());
        temporaryFile.deleteFile();
        return false;
    }

    // ADDITIONAL FIX: Use 16-bit instead of 24-bit for smaller files
    juce::WavAudioFormat wavFormat;
    std::unique_ptr<juce::AudioFormatWriter> writer;

    DBG("Creating WAV writer...");
    writer.reset(wavFormat.createWriterFor(fileStream.release(), // Transfer ownership
        snapshotSampleRate,
        snapshotChannels,
        16, // 16-bit depth for carey quality (model generates at 48k, needs clean input)
        {},
        0));

    if (writer == nullptr)
    {
        DBG("Failed to create audio writer for file: " + file.getFullPathName());
        temporaryFile.deleteFile();
        return false;
    }

    DBG("Writing audio buffer to file...");
    const bool writeSuccess = writer->writeFromAudioSampleBuffer(
        tempBuffer, 0, tempBuffer.getNumSamples());
    writer.reset();
    if (!writeSuccess || !temporaryFile.existsAsFile() || temporaryFile.getSize() <= 44)
    {
        DBG("Write operation failed for: " + file.getFullPathName());
        temporaryFile.deleteFile();
        return false;
    }

    juce::File previousFile;
    if (file.existsAsFile())
    {
        previousFile = file.getParentDirectory().getNonexistentChildFile(
            file.getFileNameWithoutExtension() + ".previous", file.getFileExtension(), true);
        if (!file.moveFileTo(previousFile))
        {
            DBG("Could not preserve existing recording before replacement");
            temporaryFile.deleteFile();
            return false;
        }
    }

    if (!temporaryFile.moveFileTo(file))
    {
        DBG("Could not install newly written recording");
        if (previousFile.existsAsFile() && !previousFile.moveFileTo(file))
        {
            DBG("Could not restore previous recording: " + previousFile.getFullPathName());
        }
        temporaryFile.deleteFile();
        return false;
    }

    if (previousFile.existsAsFile() && !previousFile.deleteFile())
    {
        DBG("Could not remove previous recording backup: " + previousFile.getFullPathName());
    }

    savedSamples = snapshotSamples;
    recordingUnsaved = false;
    DBG("Successfully saved and stored " + juce::String(snapshotSamples) + " samples in processor");

    DBG("Final file size: " + juce::String(file.getSize()) + " bytes");
    DBG("Successfully saved " + juce::String(snapshotSamples) + " samples to " + file.getFullPathName());
    return true;
}

bool Gary4juceAudioProcessor::loadAudioIntoRecordingBuffer(const juce::AudioBuffer<float>& sourceBuffer)
{
    const int samplesToCopy = sourceBuffer.getNumSamples();
    if (samplesToCopy <= 0 || sourceBuffer.getNumChannels() <= 0
        || samplesToCopy > kMaximumImportedAudioSeconds * currentSampleRate)
        return false;

    // Allocate and copy on the caller's thread before taking the audio-thread lock.
    // Ordinary instances retain the five-minute allocation; long imports grow it on demand.
    juce::AudioBuffer<float> imported;
    try
    {
        imported.setSize(juce::jmax(getTotalNumInputChannels(), getTotalNumOutputChannels()),
                         juce::jmax(maxRecordingSamples, samplesToCopy));
        imported.clear();
        for (int ch = 0; ch < juce::jmin(sourceBuffer.getNumChannels(), imported.getNumChannels()); ++ch)
            imported.copyFrom(ch, 0, sourceBuffer, ch, 0, samplesToCopy);
    }
    catch (const std::bad_alloc&)
    {
        return false;   // preserve the previous buffer on failure
    }

    juce::ScopedLock lock(bufferLock);

    recordingStartPending = false;
    recordingStopPending = false;

    // Clear existing recording state
    recordingBuffer = std::move(imported);
    bufferWritePosition = 0;
    deferredRecordingSamples = 0;
    deferredRecordingOverflowed = false;
    recording = false;
    atomicRecording = false;

    // Update tracking variables
    recordedSamples = samplesToCopy;
    atomicRecordedSamples = samplesToCopy;
    savedSamples = 0;   // the new buffer is saved only after its file is successfully replaced
    recordingUnsaved = true;

    DBG("Loaded " + juce::String(samplesToCopy) + " samples into recording buffer from dropped file");
    return true;
}

// Thread-safe getters
bool Gary4juceAudioProcessor::isRecording() const
{
    return atomicRecording.load();
}

int Gary4juceAudioProcessor::getRecordedSamples() const
{
    return atomicRecordedSamples.load();
}

float Gary4juceAudioProcessor::getRecordingProgress() const
{
    if (maxRecordingSamples <= 0)
        return 0.0f;

    return juce::jmin(1.0f, (float)atomicRecordedSamples.load() / (float)maxRecordingSamples);
}

//==============================================================================
const juce::String Gary4juceAudioProcessor::getName() const
{
    return JucePlugin_Name;
}

bool Gary4juceAudioProcessor::acceptsMidi() const
{
#if JucePlugin_WantsMidiInput
    return true;
#else
    return false;
#endif
}

bool Gary4juceAudioProcessor::producesMidi() const
{
#if JucePlugin_ProducesMidiOutput
    return true;
#else
    return false;
#endif
}

bool Gary4juceAudioProcessor::isMidiEffect() const
{
#if JucePlugin_IsMidiEffect
    return true;
#else
    return false;
#endif
}

double Gary4juceAudioProcessor::getTailLengthSeconds() const
{
#if JUCE_MAC
    // An infinite tail keeps processBlock running, so output playback works on
    // GarageBand's master track without the transport rolling.
    return std::numeric_limits<double>::infinity();
#else
    return 0.0;
#endif
}

int Gary4juceAudioProcessor::getNumPrograms()
{
    return 1;   // NB: some hosts don't cope very well if you tell them there are 0 programs,
    // so this should be at least 1, even if you're not really implementing programs.
}

int Gary4juceAudioProcessor::getCurrentProgram()
{
    return 0;
}

void Gary4juceAudioProcessor::setCurrentProgram(int index)
{
}

const juce::String Gary4juceAudioProcessor::getProgramName(int index)
{
    return {};
}

void Gary4juceAudioProcessor::changeProgramName(int index, const juce::String& newName)
{
}

//==============================================================================
void Gary4juceAudioProcessor::prepareToPlay(double sampleRate, int samplesPerBlock)
{
    currentSampleRate = sampleRate;

    // Calculate buffer size for recorded audio plus a short spill buffer used
    // when the main recording buffer is momentarily locked by the UI thread.
    int newMaxRecordingSamples = (int)(recordingLengthSeconds * sampleRate);
    int newMaxDeferredRecordingSamples = juce::jmax(samplesPerBlock,
        (int)(deferredRecordingLengthSeconds * sampleRate));

    // Only reset recording state if sample rate changed or buffer needs resize
    bool needsBufferResize = (maxRecordingSamples != newMaxRecordingSamples) ||
        (maxDeferredRecordingSamples != newMaxDeferredRecordingSamples) ||
        (recordingBuffer.getNumChannels() != juce::jmax(getTotalNumInputChannels(), getTotalNumOutputChannels()));

    maxRecordingSamples = newMaxRecordingSamples;
    maxDeferredRecordingSamples = newMaxDeferredRecordingSamples;

    // Set up recording buffer - use same channel configuration as the plugin
    int numChannels = juce::jmax(getTotalNumInputChannels(), getTotalNumOutputChannels());

    if (needsBufferResize)
    {
        // THREAD SAFETY: Use lock when modifying buffer and state
        juce::ScopedLock lock(bufferLock);

        recordingStartPending = false;
        recordingStopPending = false;

        // Only clear the buffer if we actually need to resize it
        recordingBuffer.setSize(numChannels, maxRecordingSamples);
        recordingBuffer.clear();
        deferredRecordingBuffer.setSize(numChannels, maxDeferredRecordingSamples);
        deferredRecordingBuffer.clear();

        // Reset recording state only when buffer changes - UPDATE ATOMICS TOO
        bufferWritePosition = 0;
        recordedSamples = 0;
        deferredRecordingSamples = 0;
        deferredRecordingOverflowed = false;
        atomicRecordedSamples = 0;  // ADD THIS
        recording = false;
        atomicRecording = false;    // ADD THIS

        DBG("Recording buffer resized: " + juce::String(numChannels) + " channels, " +
            juce::String(maxRecordingSamples) + " samples (" +
            juce::String(recordingLengthSeconds) + " seconds at " +
            juce::String(sampleRate) + " Hz)");
    }
    else
    {
        // THREAD SAFETY: Use lock when modifying recording state
        juce::ScopedLock lock(bufferLock);

        recordingStartPending = false;
        recordingStopPending = false;

        // Just ensure we're not recording when transport stops, but preserve data
        recording = false;
        deferredRecordingSamples = 0;
        deferredRecordingOverflowed = false;
        atomicRecording = false;    // ADD THIS

        DBG("PrepareToPlay called - preserving " + juce::String(recordedSamples) + " recorded samples");
    }

    wasPlaying = false;
}

void Gary4juceAudioProcessor::releaseResources()
{
    // When playback stops, you can use this as an opportunity to free up any
    // spare memory, etc.
    stopRecordingNonBlocking();
    wasPlaying = false;
}

#ifndef JucePlugin_PreferredChannelConfigurations
bool Gary4juceAudioProcessor::isBusesLayoutSupported(const BusesLayout& layouts) const
{
#if JucePlugin_IsMidiEffect
    juce::ignoreUnused(layouts);
    return true;
#else
    // This is the place where you check if the layout is supported.
    // In this template code we only support mono or stereo.
    // Some plugin hosts, such as certain GarageBand versions, will only
    // load plugins that support stereo bus layouts.
    if (layouts.getMainOutputChannelSet() != juce::AudioChannelSet::mono()
        && layouts.getMainOutputChannelSet() != juce::AudioChannelSet::stereo())
        return false;

    // This checks if the input layout matches the output layout
#if ! JucePlugin_IsSynth
    if (layouts.getMainOutputChannelSet() != layouts.getMainInputChannelSet())
        return false;
#endif

    return true;
#endif
}
#endif

void Gary4juceAudioProcessor::processBlock(juce::AudioBuffer<float>& buffer, juce::MidiBuffer& midiMessages)
{
    juce::ScopedNoDenormals noDenormals;
    auto totalNumInputChannels = getTotalNumInputChannels();
    auto totalNumOutputChannels = getTotalNumOutputChannels();

    // Get transport information
    juce::AudioPlayHead* playHead = getPlayHead();
    bool isCurrentlyPlaying = false;
    double beatBpm = 0.0;
    int beatsPerBar = 0;

    if (playHead != nullptr)
    {
        juce::Optional<juce::AudioPlayHead::PositionInfo> positionInfo = playHead->getPosition();
        if (positionInfo.hasValue())
        {
            isCurrentlyPlaying = positionInfo->getIsPlaying();

            // NEW: Get BPM from DAW
            if (auto bpm = positionInfo->getBpm())
            {
                currentBPM = *bpm;  // Store in atomic variable
                if (const auto meter = positionInfo->getTimeSignature(); meter && meter->denominator > 0)
                {
                    beatsPerBar = meter->numerator;
                    beatBpm = *bpm * meter->denominator / 4.0;
                }
            }
        }
    }
    dariusBeatsPerBar = beatsPerBar;
    dariusBeatBpm = beatBpm;

    // Detect when transport starts (transition from not playing to playing)
    if (isCurrentlyPlaying && !wasPlaying)
    {
        deferredRecordingSamples = 0;
        deferredRecordingOverflowed = false;
        requestRecordingStartFromAudioThread();
    }
    else if (!isCurrentlyPlaying && wasPlaying)
    {
        requestRecordingStopFromAudioThread();
    }

    wasPlaying = isCurrentlyPlaying;

    const bool hasPendingRecordingState =
        recordingStartPending.load(std::memory_order_acquire) ||
        recordingStopPending.load(std::memory_order_acquire);

    const bool shouldHandleRecording =
        hasPendingRecordingState ||
        atomicRecording.load(std::memory_order_acquire) ||
        deferredRecordingSamples > 0;

    if (shouldHandleRecording)
    {
        if (bufferLock.tryEnter())
        {
            bool stoppedThisBlock = false;
            applyPendingRecordingStateFromAudioThread(totalNumInputChannels, stoppedThisBlock);

            if (recording && !stoppedThisBlock && recordedSamples < maxRecordingSamples)
            {
                flushDeferredRecordingBlocks(totalNumInputChannels);

                if (isCurrentlyPlaying && recording)
                    copyInputBlockToRecordingBuffer(buffer, totalNumInputChannels, buffer.getNumSamples());
            }
            else if (!recording)
            {
                deferredRecordingSamples = 0;
                deferredRecordingOverflowed = false;
            }

            bufferLock.exit();
        }
        else if (isCurrentlyPlaying
                 && !recordingStopPending.load(std::memory_order_acquire)
                 && (recordingStartPending.load(std::memory_order_acquire)
                     || atomicRecording.load(std::memory_order_acquire)))
        {
            appendDeferredRecordingBlock(buffer, totalNumInputChannels, buffer.getNumSamples());
        }
    }

    // Clear unused output channels
    for (auto i = totalNumInputChannels; i < totalNumOutputChannels; ++i)
        buffer.clear(i, 0, buffer.getNumSamples());

    const auto playbackData = std::atomic_load(&outputPlaybackData);
    if (isPlayingOutputAudio.load(std::memory_order_acquire) && playbackData != nullptr)
    {
        const auto& playbackBuffer = playbackData->buffer;
        const int totalPlaybackSamples = playbackBuffer.getNumSamples();
        const int readPosition = outputPlaybackReadPosition.load(std::memory_order_acquire);

        if (totalPlaybackSamples > 0 && readPosition >= 0 && readPosition < totalPlaybackSamples)
        {
            const int numSamplesToMix = juce::jmin(buffer.getNumSamples(), totalPlaybackSamples - readPosition);

            if (numSamplesToMix > 0)
            {
                // FIXED: Handle mono → stereo conversion
                if (playbackBuffer.getNumChannels() == 1)
                {
                    // Mono source - duplicate to all output channels
                    for (int channel = 0; channel < totalNumOutputChannels; ++channel)
                    {
                        buffer.addFrom(
                            channel, 0,
                            playbackBuffer,
                            0,  // Always read from channel 0 (mono)
                            readPosition,
                            numSamplesToMix
                        );
                    }
                }
                else
                {
                    // Stereo/multi-channel source - normal channel mapping
                    for (int channel = 0; channel < juce::jmin(totalNumOutputChannels, playbackBuffer.getNumChannels()); ++channel)
                    {
                        buffer.addFrom(
                            channel, 0,
                            playbackBuffer,
                            channel, readPosition,
                            numSamplesToMix
                        );
                    }
                }

                const int newReadPosition = readPosition + numSamplesToMix;
                outputPlaybackRenderPulse.fetch_add(1, std::memory_order_release);

                if (newReadPosition >= totalPlaybackSamples)
                {
                    isPlayingOutputAudio.store(false, std::memory_order_release);
                    isPausedOutputAudio.store(false, std::memory_order_release);
                    outputPlaybackReadPosition.store(0, std::memory_order_release);
                    outputPlaybackPosition.store(0.0, std::memory_order_release);
                }
                else
                {
                    outputPlaybackReadPosition.store(newReadPosition, std::memory_order_release);
                    outputPlaybackPosition.store((double)newReadPosition / playbackData->sampleRate, std::memory_order_release);
                }
            }
        }
        else if (readPosition >= totalPlaybackSamples)
        {
            isPlayingOutputAudio.store(false, std::memory_order_release);
            isPausedOutputAudio.store(false, std::memory_order_release);
            outputPlaybackReadPosition.store(0, std::memory_order_release);
            outputPlaybackPosition.store(0.0, std::memory_order_release);
        }
    }

    // Pass input audio through unchanged
    for (int channel = 0; channel < totalNumInputChannels; ++channel)
    {
        // Input pass-through (existing behavior)
    }
}
//==============================================================================
bool Gary4juceAudioProcessor::hasEditor() const
{
    return true; // (change this to false if you choose to not supply an editor)
}

juce::AudioProcessorEditor* Gary4juceAudioProcessor::createEditor()
{
    return new Gary4juceAudioProcessorEditor(*this);
}

//==============================================================================
void Gary4juceAudioProcessor::getStateInformation(juce::MemoryBlock& destData)
{
    juce::XmlElement xmlState("GARY_STATE");
    xmlState.setAttribute("stateVersion", 2);
    xmlState.setAttribute("savedSamples", savedSamples.load());
    xmlState.setAttribute("transformRecording", transformRecording.load());
    xmlState.setAttribute("currentSessionId", currentSessionId);
    xmlState.setAttribute("sessionTimestamp", juce::String(sessionTimestamp));  // ADD THIS
    xmlState.setAttribute("isUsingLocalhost", isUsingLocalhost);
    xmlState.setAttribute("undoTransformAvailable", undoTransformAvailable.load());
    xmlState.setAttribute("retryAvailable", retryAvailable.load());
    xmlState.setAttribute("careyLyrics", careyLyrics);
    xmlState.setAttribute("careyLanguage", careyLanguage);
    xmlState.setAttribute("foundationState", foundationState);
    xmlState.setAttribute("editorState", getEditorState());

    // DEBUG: Log what we're saving with age calculation
    DBG("=== SAVING STATE ===");
    DBG("savedSamples: " + juce::String(savedSamples.load()));
    DBG("currentSessionId: '" + currentSessionId + "'");
    DBG("sessionTimestamp: " + juce::String(sessionTimestamp));
    if (sessionTimestamp > 0)
    {
        auto age = juce::Time::getCurrentTime().toMilliseconds() - sessionTimestamp;
        DBG("Session age: " + juce::String(age / 1000) + " seconds");
    }
    DBG("undoTransformAvailable: " + juce::String(undoTransformAvailable.load() ? "true" : "false"));
    DBG("retryAvailable: " + juce::String(retryAvailable.load() ? "true" : "false"));
    DBG("careyLyrics: '" + careyLyrics.substring(0, 40) + "'");

    copyXmlToBinary(xmlState, destData);
}

void Gary4juceAudioProcessor::setStateInformation(const void* data, int sizeInBytes)
{
    std::unique_ptr<juce::XmlElement> xml(getXmlFromBinary(data, sizeInBytes));
    if (xml != nullptr && xml->hasTagName("GARY_STATE"))
    {
        const bool wasUsingLocalhost = isUsingLocalhost;

        savedSamples = xml->getIntAttribute("savedSamples");
        transformRecording = xml->getBoolAttribute("transformRecording");
        currentSessionId = xml->getStringAttribute("currentSessionId");
        sessionTimestamp = xml->getStringAttribute("sessionTimestamp").getLargeIntValue();  // ADD THIS
        isUsingLocalhost = xml->getBoolAttribute("isUsingLocalhost");
        undoTransformAvailable = xml->getBoolAttribute("undoTransformAvailable");
        retryAvailable = xml->getBoolAttribute("retryAvailable");
        // Shared lyrics - try new key first, fall back to old legoLyrics key for backward compat
        careyLyrics = xml->getStringAttribute("careyLyrics");
        if (careyLyrics.isEmpty())
            careyLyrics = xml->getStringAttribute("careyLegoLyrics");
        careyLanguage = xml->getStringAttribute("careyLanguage", "en");
        foundationState = xml->getStringAttribute("foundationState");
        setEditorState(xml->getStringAttribute("editorState"));
        backendBaseUrl = getServiceUrl(ServiceType::Gary, "");

        // DEBUG: Log what we're loading
        DBG("=== LOADING STATE ===");
        DBG("savedSamples: " + juce::String(savedSamples.load()));
        DBG("currentSessionId: '" + currentSessionId + "'");
        DBG("sessionTimestamp: " + juce::String(sessionTimestamp));
        DBG("undoTransformAvailable: " + juce::String(undoTransformAvailable.load() ? "true" : "false"));
        DBG("retryAvailable: " + juce::String(retryAvailable.load() ? "true" : "false"));
        DBG("careyLyrics: '" + careyLyrics.substring(0, 40) + "'");

        // CRITICAL: Check if loaded session is stale and clean up if needed
        if (!currentSessionId.isEmpty() && sessionTimestamp > 0)
        {
            auto currentTime = juce::Time::getCurrentTime().toMilliseconds();
            auto sessionAge = currentTime - sessionTimestamp;

            DBG("Session age on load: " + juce::String(sessionAge / 1000) + " seconds");

            if (sessionAge >= SESSION_TIMEOUT_MS)
            {
                DBG("=== CLEANING UP STALE SESSION ===");
                DBG("Session is " + juce::String(sessionAge / 60000) + " minutes old, clearing...");

                // Clear stale session and all associated state
                currentSessionId = "";
                sessionTimestamp = 0;
                undoTransformAvailable.store(false);
                retryAvailable.store(false);

                DBG("Stale session cleaned up - all operation flags cleared");
            }
            else
            {
                DBG("Session is valid - " + juce::String((SESSION_TIMEOUT_MS - sessionAge) / 60000) +
                    " minutes remaining until timeout");
            }
        }
        else if (!currentSessionId.isEmpty() && sessionTimestamp == 0)
        {
            // Handle legacy state (no timestamp) - assume it's stale
            DBG("=== LEGACY SESSION WITHOUT TIMESTAMP - ASSUMING STALE ===");
            currentSessionId = "";
            undoTransformAvailable.store(false);
            retryAvailable.store(false);
            DBG("Legacy session cleared");
        }

        // Connection health is live process state, not preset state. Preserve a
        // known-good result when the preset keeps the same backend so loading it
        // does not flash "disconnected". A backend switch must be revalidated.
        if (wasUsingLocalhost != isUsingLocalhost)
            setBackendConnectionStatus(false);

        // Hosts may restore a preset while the editor is already open. Publish a
        // distinct revision so the existing editor can apply the newly loaded
        // state instead of overwriting it on its next persistence timer tick.
        hostStateRevision.fetch_add(1, std::memory_order_release);
        sendChangeMessage();
    }
}

//==============================================================================
// Output Audio Playback Methods (Host Audio Implementation)

bool Gary4juceAudioProcessor::loadRecordingAudioForPlayback()
{
    auto newPlaybackData = std::make_shared<OutputPlaybackData>();

    {
        // Playback must use a stable snapshot: the audio thread may start a new
        // recording while the editor is auditioning the current buffer.
        juce::ScopedLock lock(bufferLock);

        const int snapshotSamples = recordedSamples;
        const int snapshotChannels = recordingBuffer.getNumChannels();

        if (snapshotSamples <= 0 || snapshotChannels <= 0)
            return false;

        newPlaybackData->buffer.setSize(snapshotChannels, snapshotSamples);
        for (int channel = 0; channel < snapshotChannels; ++channel)
            newPlaybackData->buffer.copyFrom(channel, 0, recordingBuffer,
                                             channel, 0, snapshotSamples);

        newPlaybackData->sampleRate = currentSampleRate;
        newPlaybackData->durationSeconds = (double)snapshotSamples / currentSampleRate;
    }

    std::shared_ptr<const OutputPlaybackData> immutablePlaybackData = newPlaybackData;
    std::atomic_store(&outputPlaybackData, immutablePlaybackData);
    outputAudioSampleRate.store(newPlaybackData->sampleRate);
    outputAudioDuration.store(newPlaybackData->durationSeconds);

    isPlayingOutputAudio.store(false);
    isPausedOutputAudio.store(false);
    outputPlaybackReadPosition.store(0);
    outputPlaybackPosition.store(0.0);

    DBG("Loaded recording buffer snapshot for playback: "
        + juce::String(newPlaybackData->durationSeconds, 2) + "s");
    return true;
}

void Gary4juceAudioProcessor::loadOutputAudioForPlayback(const juce::File& audioFile)
{
    juce::AudioFormatManager formatManager;
    formatManager.registerBasicFormats();

    std::unique_ptr<juce::AudioFormatReader> reader(formatManager.createReaderFor(audioFile));

    if (reader != nullptr)
    {
        auto newPlaybackData = std::make_shared<OutputPlaybackData>();
        const double hostSampleRate = currentSampleRate;
        const double fileSampleRate = reader->sampleRate;
        const int fileNumChannels = (int)reader->numChannels;
        const int fileNumSamples = (int)reader->lengthInSamples;

        DBG("Loading audio file: " + juce::String(fileNumSamples) + " samples at " +
            juce::String(fileSampleRate) + " Hz, " + juce::String(fileNumChannels) + " channels");

        // Check if we need sample rate conversion
        const bool needsResampling = (fileSampleRate != hostSampleRate);

        if (needsResampling)
        {
            DBG("Sample rate mismatch: file=" + juce::String(fileSampleRate) +
                " Hz, host=" + juce::String(hostSampleRate) + " Hz - resampling...");

            // Calculate how many samples we'll need after resampling
            const double sizeRatio = hostSampleRate / fileSampleRate;
            const int resampledNumSamples = (int)(fileNumSamples * sizeRatio);

            // Calculate speed ratio for interpolator (how fast to read input samples)
            // For upsampling (44.1→48kHz): speedRatio < 1.0 (read slower)
            // For downsampling (48→44.1kHz): speedRatio > 1.0 (read faster)
            const double speedRatio = fileSampleRate / hostSampleRate;

            DBG("Size ratio: " + juce::String(sizeRatio) + ", Speed ratio: " + juce::String(speedRatio));

            // Load original audio into temporary buffer
            juce::AudioBuffer<float> tempBuffer(fileNumChannels, fileNumSamples);
            reader->read(&tempBuffer, 0, fileNumSamples, 0, true, true);

            // Create output buffer at host sample rate
            newPlaybackData->buffer.setSize(fileNumChannels, resampledNumSamples);

            // Resample each channel using JUCE's Lagrange interpolator
            for (int channel = 0; channel < fileNumChannels; ++channel)
            {
                juce::LagrangeInterpolator interpolator;
                interpolator.reset();

                // Read pointer from temp buffer, write pointer to output buffer
                const float* readPtr = tempBuffer.getReadPointer(channel);
                float* writePtr = newPlaybackData->buffer.getWritePointer(channel);

                // Perform resampling
                interpolator.process(
                    speedRatio,             // Speed ratio for reading input (inverse of size ratio)
                    readPtr,                // Source data
                    writePtr,               // Destination data
                    resampledNumSamples,    // Number of output samples
                    fileNumSamples,         // Number of input samples available
                    0                       // Wrap (0 = no wrap)
                );
            }

            // Store final properties (at host sample rate)
            newPlaybackData->sampleRate = hostSampleRate;
            newPlaybackData->durationSeconds = (double)resampledNumSamples / hostSampleRate;

            DBG("Resampling complete: " + juce::String(resampledNumSamples) + " samples at " +
                juce::String(hostSampleRate) + " Hz");
        }
        else
        {
            // No resampling needed - direct load
            DBG("Sample rates match - loading directly");

            newPlaybackData->buffer.setSize(fileNumChannels, fileNumSamples);
            reader->read(&newPlaybackData->buffer, 0, fileNumSamples, 0, true, true);

            // Store file properties
            newPlaybackData->sampleRate = fileSampleRate;
            newPlaybackData->durationSeconds = (double)fileNumSamples / fileSampleRate;
        }

        std::shared_ptr<const OutputPlaybackData> immutablePlaybackData = newPlaybackData;
        std::atomic_store(&outputPlaybackData, immutablePlaybackData);
        outputAudioSampleRate.store(newPlaybackData->sampleRate);
        outputAudioDuration.store(newPlaybackData->durationSeconds);

        // Reset playback state
        isPlayingOutputAudio.store(false);
        isPausedOutputAudio.store(false);
        outputPlaybackReadPosition.store(0);
        outputPlaybackPosition.store(0.0);
        outputPlaybackRenderPulse.store(0);

        DBG("Loaded output audio for playback successfully");
    }
    else
    {
        DBG("Failed to load audio file for playback: " + audioFile.getFullPathName());
    }
}

void Gary4juceAudioProcessor::startOutputPlayback(double fromPosition)
{
    const auto playbackData = std::atomic_load(&outputPlaybackData);

    if (playbackData != nullptr && playbackData->buffer.getNumSamples() > 0)
    {
        // Calculate sample position from time
        int samplePosition = (int)(fromPosition * playbackData->sampleRate);
        samplePosition = juce::jlimit(0, playbackData->buffer.getNumSamples() - 1, samplePosition);

        outputPlaybackReadPosition.store(samplePosition);
        outputPlaybackPosition.store((double)samplePosition / playbackData->sampleRate);
        isPausedOutputAudio.store(false);
        isPlayingOutputAudio.store(true);

        DBG("Started output playback from " + juce::String(fromPosition, 2) + "s");
    }
}

void Gary4juceAudioProcessor::pauseOutputPlayback()
{
    if (isPlayingOutputAudio.load())
    {
        isPlayingOutputAudio.store(false);
        isPausedOutputAudio.store(true);

        DBG("Paused output playback at " + juce::String(outputPlaybackPosition.load(), 2) + "s");
    }
}

void Gary4juceAudioProcessor::stopOutputPlayback()
{
    isPlayingOutputAudio.store(false);
    isPausedOutputAudio.store(false);
    outputPlaybackReadPosition.store(0);
    outputPlaybackPosition.store(0.0);

    DBG("Stopped output playback");
}

void Gary4juceAudioProcessor::seekOutputPlayback(double positionInSeconds)
{
    const auto playbackData = std::atomic_load(&outputPlaybackData);

    if (playbackData != nullptr && playbackData->buffer.getNumSamples() > 0)
    {
        // Clamp position to valid range
        positionInSeconds = juce::jlimit(0.0, outputAudioDuration.load(), positionInSeconds);

        // Calculate sample position
        int samplePosition = (int)(positionInSeconds * playbackData->sampleRate);
        samplePosition = juce::jlimit(0, playbackData->buffer.getNumSamples() - 1, samplePosition);

        outputPlaybackReadPosition.store(samplePosition);
        outputPlaybackPosition.store((double)samplePosition / playbackData->sampleRate);

        DBG("Seeked to " + juce::String(positionInSeconds, 2) + "s");
    }
}

//==============================================================================
// This creates new instances of the plugin..
juce::AudioProcessor* JUCE_CALLTYPE createPluginFilter()
{
    return new Gary4juceAudioProcessor();
}
