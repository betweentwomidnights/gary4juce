// SPDX-FileCopyrightText: 2025-2026 Kevin Griffing
// SPDX-License-Identifier: AGPL-3.0-only

/*
  ==============================================================================
    Backend and connection-related PluginEditor method definitions.
  ==============================================================================
*/
#include "PluginProcessor.h"
#include "PluginEditor.h"

// ========== BACKEND TOGGLE METHODS ==========
Gary4juceAudioProcessor::ServiceType Gary4juceAudioProcessorEditor::toProcessorService(ServiceType service)
{
    switch (service)
    {
        case ServiceType::Gary:       return Gary4juceAudioProcessor::ServiceType::Gary;
        case ServiceType::Jerry:      return Gary4juceAudioProcessor::ServiceType::Jerry;
        case ServiceType::Terry:      return Gary4juceAudioProcessor::ServiceType::Terry;
        case ServiceType::Carey:      return Gary4juceAudioProcessor::ServiceType::Carey;
        case ServiceType::Foundation: return Gary4juceAudioProcessor::ServiceType::Foundation;
        case ServiceType::SA3:        return Gary4juceAudioProcessor::ServiceType::SA3;
        case ServiceType::Yuey:       return Gary4juceAudioProcessor::ServiceType::Yuey;
        case ServiceType::Darius:     return Gary4juceAudioProcessor::ServiceType::Darius;
        case ServiceType::AceMusic:   return Gary4juceAudioProcessor::ServiceType::AceMusic;
        default:                      return Gary4juceAudioProcessor::ServiceType::Gary;
    }
}

juce::String Gary4juceAudioProcessorEditor::getServiceUrl(ServiceType service, const juce::String& endpoint) const
{
    return audioProcessor.getServiceUrl(toProcessorService(service), endpoint);
}

void Gary4juceAudioProcessorEditor::toggleBackend()
{
    isUsingLocalhost = !isUsingLocalhost;

    // Tell processor to switch backends
    audioProcessor.setUsingLocalhost(isUsingLocalhost);

    // ALSO update processor's connection state
    audioProcessor.setBackendConnectionStatus(false);

    // Update button text and styling
    updateBackendToggleButton();

    // Update connection status display
    updateConnectionStatus(false);

    if (sa3UI)
        updateSA3EnablementSnapshot();

    // Local and remote SA3 can expose different LoRA registries.
    availableSA3Loras.clear();
    sa3LoraFetchBackendUrl.clear();
    sa3LoraLastFetchMs = 0;
    syncSA3LoraUi();

    // Yuey's trained styles are per backend too. The choice is kept, for when
    // the backend that has it is back.
    yueyStyles.clear();
    yueyStylesSource.clear();
    yueyStylesLastFetchMs = 0;
    syncYueyStyleUi();

    // Update carey tab availability (now available on both backends)
    updateCareyTabAvailability();

    // Update Jerry sub-tab states after backend mode changes.
    updateJerrySubTabStates();

    if (currentTab == ModelTab::Jerry)
    {
        const bool showSA3 = (jerrySubTab == JerrySubTab::SA3);
        const bool showSAOS = (jerrySubTab == JerrySubTab::SAOS);
        if (sa3UI) sa3UI->setVisibleForTab(showSA3);
        if (showSA3) refreshSA3AvailableLoras(true);
        if (jerryUI) jerryUI->setVisibleForTab(showSAOS);
        if (foundationUI) foundationUI->setVisibleForTab(jerrySubTab == JerrySubTab::Foundation);
        if (helpIcon)
        {
            sa3HelpButton.setVisible(showSA3);
            jerryHelpButton.setVisible(showSAOS);
            foundationHelpButton.setVisible(jerrySubTab == JerrySubTab::Foundation);
        }
    }

    // Reset local health snapshot and trigger fresh poll if switching to localhost
    resetLocalServiceHealthSnapshot();
    if (isUsingLocalhost)
        triggerLocalServiceHealthPoll(true);

    DBG("Switched to " + audioProcessor.getCurrentBackendType() + " backend");

    // Re-fetch Gary models for the new backend
    // (Will be fetched when connection is re-established)
}

void Gary4juceAudioProcessorEditor::updateBackendToggleButton()
{
    updateDariusMrt3Status();
    updateDariusMrt2Status();
    if (isUsingLocalhost)
    {
        backendToggleButton.setButtonText("local");
        backendToggleButton.setButtonStyle(CustomButton::ButtonStyle::Gary); // Red style for local
        if (audioProcessor.isUsingListener())
            backendToggleButton.setTooltip("using gary4local on " + getLocalHostLabel()
                + " through its listener (port " + juce::String(ServiceRequests::kListenerPort)
                + ", pairing token set) - click to switch to remote. change the host in gary settings");
        else
            backendToggleButton.setTooltip("using gary4local on " + getLocalHostLabel()
                + " (gary:8000 terry:8002 jerry:8005 sa3:8006 yuey:8007 carey:8003 foundation:8015)"
                  " - click to switch to remote. change the host in gary settings");
    }
    else
    {
        backendToggleButton.setButtonText("remote");
        backendToggleButton.setButtonStyle(CustomButton::ButtonStyle::Standard); // Standard style for remote
        backendToggleButton.setTooltip("using remote backend (g4l.thecollabagepatch.com) - click to switch to localhost");
    }
}

// ========== GARY4LOCAL HOST ==========
// Which machine runs gary4local is a property of the studio, not of one DAW project, so it
// lives in the shared preferences file rather than plugin state. So does the pairing token for
// gary4local's listener, which keeps it out of project files that get shared.

namespace
{
    constexpr auto kLocalHostPreferenceKey = "gary4localHost";
    constexpr auto kLocalTokenPreferenceKey = "gary4localToken";
}

juce::String Gary4juceAudioProcessorEditor::getLocalHostLabel() const
{
    const auto host = audioProcessor.getLocalHost();
    return host.isEmpty() ? juce::String("localhost") : host;
}

juce::String Gary4juceAudioProcessorEditor::getLocalServiceLabel(ServiceType service) const
{
    if (audioProcessor.isUsingListener())
        return getLocalHostLabel() + ":" + juce::String(ServiceRequests::kListenerPort) + "/"
            + Gary4juceAudioProcessor::getListenerRoute(toProcessorService(service));
    return getLocalHostLabel() + ":"
        + juce::String(Gary4juceAudioProcessor::getLocalServicePort(toProcessorService(service)));
}

void Gary4juceAudioProcessorEditor::restoreLocalHostPreference()
{
    auto& preferences = getUpdatePreferences();
    audioProcessor.setLocalToken(preferences.getValue(kLocalTokenPreferenceKey));
    audioProcessor.setLocalHost(preferences.getValue(kLocalHostPreferenceKey));
}

void Gary4juceAudioProcessorEditor::applyLocalHost(const juce::String& host, const juce::String& token)
{
    juce::String normalisedHost, normalisedToken;
    if (!Gary4juceAudioProcessor::normaliseLocalHost(host, normalisedHost)
        || !Gary4juceAudioProcessor::normaliseLocalToken(token, normalisedToken))
        return;

    auto& preferences = getUpdatePreferences();
    preferences.setValue(kLocalHostPreferenceKey, normalisedHost);
    preferences.setValue(kLocalTokenPreferenceKey, normalisedToken);
    preferences.saveIfNeeded();

    // What requests go to, and whether they carry a token. A token for this computer changes neither.
    auto target = [this]
    {
        return audioProcessor.getLocalHost() + " "
            + (audioProcessor.isUsingListener() ? audioProcessor.getLocalToken() : juce::String());
    };
    const auto before = target();
    audioProcessor.setLocalToken(normalisedToken);
    audioProcessor.setLocalHost(normalisedHost);
    if (target() == before)
        return;

    pairingRejectionReportedFor.clear();
    updateBackendToggleButton();

    if (!isUsingLocalhost)
        return;

    // Same revalidation as a backend switch: the new machine may run different
    // services, models and LoRAs.
    updateConnectionStatus(false);
    availableSA3Loras.clear();
    sa3LoraFetchBackendUrl.clear();
    sa3LoraLastFetchMs = 0;
    syncSA3LoraUi();
    updateCareyTabAvailability();
    resetLocalServiceHealthSnapshot();
    triggerLocalServiceHealthPoll(true);
}

void Gary4juceAudioProcessorEditor::reportPairingTokenRejected()
{
    const auto key = audioProcessor.getLocalHost() + " " + audioProcessor.getLocalToken();
    if (pairingRejectionReportedFor == key)
        return;
    pairingRejectionReportedFor = key;

    showGaryNotice("gary4local pairing token",
        "gary4local on " + getLocalHostLabel() + " refused the pairing token.\n\n"
        "On that machine, type listen in Gary to check that the listener is on. "
        "listen rotate prints a new token; enter it in "
        "gary settings > gary4local host.");
}

void Gary4juceAudioProcessorEditor::showGaryNotice(const juce::String& title, const juce::String& message)
{
    auto* alert = new juce::AlertWindow(title, message, juce::MessageBoxIconType::WarningIcon, this);
    alert->addButton("ok", 1, juce::KeyPress(juce::KeyPress::returnKey),
                     juce::KeyPress(juce::KeyPress::escapeKey));
    trackEditorModalWindow(alert);
    alert->enterModalState(true, juce::ModalCallbackFunction::create(
        [alert](int) { std::unique_ptr<juce::AlertWindow> cleanup(alert); }));
}

void Gary4juceAudioProcessorEditor::showLocalHostSettings()
{
    auto* alert = new juce::AlertWindow("gary settings > gary4local host",
        "Which computer runs gary4local? Leave empty for this computer.\n\n"
        "To use another machine, enter its name or IP address, for example 192.168.1.50.\n\n"
        "If that machine runs Gary's listener (listen on), also enter the pairing token it "
        "printed, and every service is reached through the listener's one port, 8020. "
        "Without a token, the service ports stay the same (8000-8015) and must be reachable "
        "from here, through an SSH tunnel or Tailscale.",
        juce::MessageBoxIconType::NoIcon, this);
    alert->addTextEditor("host", audioProcessor.getLocalHost(), "host");
    alert->addTextEditor("token", audioProcessor.getLocalToken(), "pairing token (optional)");
    alert->addButton("save", 1, juce::KeyPress(juce::KeyPress::returnKey));
    alert->addButton("this computer", 2);
    alert->addButton("cancel", 0, juce::KeyPress(juce::KeyPress::escapeKey));
    trackEditorModalWindow(alert);

    const std::weak_ptr<std::atomic<bool>> asyncAlive = editorAsyncAlive;
    auto* editor = this;
    alert->enterModalState(true, juce::ModalCallbackFunction::create(
        [asyncAlive, editor, alert](int result)
        {
            const auto entered = alert->getTextEditorContents("host");
            const auto enteredToken = alert->getTextEditorContents("token");
            std::unique_ptr<juce::AlertWindow> cleanup(alert);
            const auto alive = asyncAlive.lock();
            if (alive == nullptr || !alive->load(std::memory_order_acquire) || result == 0)
                return;

            auto warn = [editor](const juce::String& message)
            {
                editor->showGaryNotice("gary4local host", message);
            };

            juce::String token;
            if (!Gary4juceAudioProcessor::normaliseLocalToken(enteredToken, token))
            {
                warn("\"" + enteredToken.trim() + "\" is not a gary4local pairing token.\n\n"
                     "Copy it as Gary printed it, for example gary-7k2mq-x9c4r-hw3ve-pt8an. "
                     "Case and dashes are ignored.");
                return;
            }

            if (result == 2)
            {
                editor->applyLocalHost({}, token);
                return;
            }

            juce::String normalised;
            if (!Gary4juceAudioProcessor::normaliseLocalHost(entered, normalised))
            {
                warn("\"" + entered.trim() + "\" is not a host name or IP address.\n\n"
                     "Enter only the host, without a port or path - "
                     "for example 192.168.1.50 or studio-box.local.");
                return;
            }

            editor->applyLocalHost(normalised, token);
        }));
}

// ========== LOCAL SERVICE HEALTH POLLING ==========

static bool localhostHealthResponseLooksOnline(const juce::String& responseText, bool darius)
{
    if (darius)
    {
        const auto parsed = juce::JSON::parse(responseText);
        return parsed.isObject() && parsed.getProperty("service", {}).toString() == "darius"
            && static_cast<bool>(parsed.getProperty("offline", false));
    }
    if (responseText.trim().isEmpty())
        return false;

    auto parsed = juce::JSON::parse(responseText);
    if (auto* obj = parsed.getDynamicObject())
    {
        auto status = obj->getProperty("status").toString().trim().toLowerCase();
        if (status.isNotEmpty())
        {
            if (status == "unhealthy" || status == "failed" || status == "down" || status == "error")
                return false;
            return true;
        }
    }

    // If health payload is non-empty but non-standard, treat as online.
    return true;
}

#if JUCE_WINDOWS
static bool rawHealthResponseLooksOnline(
    const juce::String& responseText, bool allowUnframedBody, bool darius)
{
    const auto headerEnd = responseText.indexOf("\r\n\r\n");
    if (headerEnd < 0)
        return false;

    const auto statusLine = responseText.upToFirstOccurrenceOf("\r\n", false, false);
    juce::StringArray statusParts;
    statusParts.addTokens(statusLine, " ", "");
    if (statusParts.size() < 2)
        return false;

    const int statusCode = statusParts[1].getIntValue();
    if (statusCode < 200 || statusCode >= 300)
        return false;

    const auto responseHeaders = responseText.substring(0, headerEnd);
    auto responseBody = responseText.substring(headerEnd + 4);
    if (responseHeaders.containsIgnoreCase("Transfer-Encoding: chunked"))
    {
        const auto chunkSizeEnd = responseBody.indexOf("\r\n");
        if (chunkSizeEnd < 0)
            return false;

        const int chunkSize = responseBody.substring(0, chunkSizeEnd).getHexValue32();
        if (responseBody.substring(chunkSizeEnd + 2).getNumBytesAsUTF8() < chunkSize)
            return false;

        responseBody = responseBody.substring(chunkSizeEnd + 2, chunkSizeEnd + 2 + chunkSize);
    }
    else
    {
        int contentLength = -1;
        juce::StringArray headerLines;
        headerLines.addLines(responseHeaders);
        for (const auto& headerLine : headerLines)
        {
            if (headerLine.startsWithIgnoreCase("Content-Length:"))
            {
                contentLength = headerLine.fromFirstOccurrenceOf(":", false, false)
                    .trim().getIntValue();
                break;
            }
        }

        if (contentLength >= 0
            && responseBody.getNumBytesAsUTF8() < contentLength)
            return false;
        if (contentLength < 0 && !allowUnframedBody)
            return false;
    }

    return localhostHealthResponseLooksOnline(responseBody, darius);
}
#endif

// ServiceStopped: gary4local's listener accepted the token and said the service isn't
// running (502). Offline for that service, but proof the listener and pairing work.
enum class LocalHealth { Offline, Online, TokenRejected, ServiceStopped };

#if JUCE_WINDOWS
// The status code once the status line has arrived, else 0.
static int rawResponseStatusCode(const juce::String& responseText)
{
    if (!responseText.contains("\r\n"))
        return 0;
    juce::StringArray statusParts;
    statusParts.addTokens(responseText.upToFirstOccurrenceOf("\r\n", false, false), " ", "");
    return statusParts.size() >= 2 ? statusParts[1].getIntValue() : 0;
}
#endif

// host is the processor's normalised local host: empty for this computer, a name,
// an IPv4 address, or a bracketed IPv6 address. path is /health, or /<service>/health
// through gary4local's listener, which answers 401 to a missing or wrong pairing token.
static LocalHealth probeLocalhostHealth(const juce::String& host, int port, const juce::String& path, bool darius)
{
    const auto startedAtMs = juce::Time::getMillisecondCounterHiRes();
    juce::ignoreUnused(startedAtMs);

    // Loopback answers in milliseconds; another machine over wifi needs more room.
    const bool onThisComputer = host.isEmpty();
    const auto urlHost = onThisComputer ? juce::String("127.0.0.1") : host;
    const auto url = "http://" + urlHost + ":" + juce::String(port) + path;

    try
    {
       #if JUCE_WINDOWS
        const int connectTimeoutMs = onThisComputer ? 400 : 1500;
        const int responseTimeoutMs = onThisComputer ? 1000 : 2500;
        const auto socketHost = urlHost.removeCharacters("[]");
        juce::StreamingSocket socket;
        if (!socket.connect(socketHost, port, connectTimeoutMs))
        {
            DBG("[local health] port " + juce::String(port) + " offline after "
                + juce::String(juce::Time::getMillisecondCounterHiRes() - startedAtMs, 1) + " ms");
            return LocalHealth::Offline;
        }

        const juce::String request =
            "GET " + path + " HTTP/1.1\r\n"
            "Host: " + urlHost + ":" + juce::String(port) + "\r\n"
            + ServiceRequests::headersFor(url, "Accept: application/json") + "\r\n"
            "Connection: close\r\n\r\n";
        const auto requestUtf8 = request.toRawUTF8();
        const int requestBytes = static_cast<int>(request.getNumBytesAsUTF8());

        if (socket.waitUntilReady(false, connectTimeoutMs) != 1
            || socket.write(requestUtf8, requestBytes) != requestBytes)
            return LocalHealth::Offline;

        juce::MemoryOutputStream response;
        const auto readDeadlineMs = juce::Time::getMillisecondCounterHiRes() + responseTimeoutMs;
        char buffer[4096];

        while (juce::Time::getMillisecondCounterHiRes() < readDeadlineMs
            && response.getDataSize() < 1024 * 1024)
        {
            const auto remainingMs = juce::jmax(
                1, static_cast<int>(readDeadlineMs - juce::Time::getMillisecondCounterHiRes()));
            const int ready = socket.waitUntilReady(true, remainingMs);
            if (ready <= 0)
                break;

            const int bytesRead = socket.read(buffer, static_cast<int>(sizeof(buffer)), false);
            if (bytesRead <= 0)
                break;

            response.write(buffer, static_cast<size_t>(bytesRead));

            const int statusCode = rawResponseStatusCode(response.toString());
            if (statusCode == 401)
                return LocalHealth::TokenRejected;
            if (statusCode == 502)
                return LocalHealth::ServiceStopped;

            if (rawHealthResponseLooksOnline(response.toString(), false, darius))
            {
                DBG("[local health] port " + juce::String(port) + " online after "
                    + juce::String(juce::Time::getMillisecondCounterHiRes() - startedAtMs, 1) + " ms");
                return LocalHealth::Online;
            }
        }

        const bool online = rawHealthResponseLooksOnline(response.toString(), true, darius);
        DBG("[local health] port " + juce::String(port) + " "
            + (online ? "online" : "offline") + " after "
            + juce::String(juce::Time::getMillisecondCounterHiRes() - startedAtMs, 1) + " ms");
        return online ? LocalHealth::Online : LocalHealth::Offline;
       #else
        juce::URL healthUrl(url);
        int statusCode = 0;
        auto options = juce::URL::InputStreamOptions(juce::URL::ParameterHandling::inAddress)
            .withConnectionTimeoutMs(onThisComputer ? 1500 : 3000)
            .withStatusCode(&statusCode)
            .withExtraHeaders("Accept: application/json");
        auto stream = ServiceRequests::open(healthUrl, options);
        if (statusCode == 401)
            return LocalHealth::TokenRejected;
        if (statusCode == 502)
            return LocalHealth::ServiceStopped;
        if (stream == nullptr || statusCode >= 400)
            return LocalHealth::Offline;

        return localhostHealthResponseLooksOnline(stream->readEntireStreamAsString(), darius)
            ? LocalHealth::Online : LocalHealth::Offline;
       #endif
    }
    catch (...)
    {
        return LocalHealth::Offline;
    }
}

bool Gary4juceAudioProcessorEditor::isLocalServiceOnline(ServiceType service) const
{
    switch (service)
    {
    case ServiceType::Gary:       return localGaryOnline;
    case ServiceType::Terry:      return localTerryOnline;
    case ServiceType::Jerry:      return localJerryOnline;
    case ServiceType::Carey:      return localCareyOnline;
    case ServiceType::Foundation: return localFoundationOnline;
    case ServiceType::SA3:        return localSA3Online;
    case ServiceType::Yuey:       return localYueyOnline;
    case ServiceType::Darius:     return localDariusOnline;
    case ServiceType::AceMusic:   return localAceMusicOnline;
    }
    return false;
}

Gary4juceAudioProcessorEditor::ServiceType Gary4juceAudioProcessorEditor::getActiveLocalService() const
{
    switch (currentTab)
    {
    case ModelTab::Jerry:
        if (jerrySubTab == JerrySubTab::Foundation)
            return ServiceType::Foundation;
        if (jerrySubTab == JerrySubTab::SA3)
            return ServiceType::SA3;
        return ServiceType::Jerry;
    case ModelTab::Terry:  return ServiceType::Terry;
    case ModelTab::Carey:  return careyShowsAceMusic ? ServiceType::AceMusic : ServiceType::Carey;
    case ModelTab::Yuey:   return ServiceType::Yuey;
    case ModelTab::Darius:
        // MRT1 runs on a backend of the user's, not in gary4local.
        return dariusSubTab == DariusSubTab::MRT1 ? ServiceType::Gary : ServiceType::Darius;
    case ModelTab::Gary:
    default:
        return ServiceType::Gary;
    }
}

bool Gary4juceAudioProcessorEditor::isActiveLocalServiceOnline() const
{
    if (currentTab == ModelTab::Darius && dariusSubTab == DariusSubTab::MRT1)
        return localOnlineCount > 0;
    return isLocalServiceOnline(getActiveLocalService());
}

juce::String Gary4juceAudioProcessorEditor::getLocalConnectionLineOne() const
{
    const auto host = audioProcessor.getLocalHost();
    const auto where = " (" + (host.isEmpty() ? juce::String("local") : host) + ")";
    if (localOnlineCount <= 0)
        return (localListenerAnswered ? "paired" : "disconnected") + where;
    if (isActiveLocalServiceOnline())
        return "connected" + where;
    return "partial" + where;
}

bool Gary4juceAudioProcessorEditor::isServiceReachable(ServiceType service) const
{
    if (audioProcessor.getIsUsingLocalhost())
        return isLocalServiceOnline(service);
    return isConnected;
}

void Gary4juceAudioProcessorEditor::resetLocalServiceHealthSnapshot()
{
    localGaryOnline = false;
    localTerryOnline = false;
    localJerryOnline = false;
    localCareyOnline = false;
    localFoundationOnline = false;
    localSA3Online = false;
    localYueyOnline = false;
    localAceMusicOnline = false;
    localDariusOnline = false;
    localOnlineCount = 0;
    localListenerAnswered = false;
    localHealthLastPollMs = 0;
    localHealthPollCounter = 0;
    localHealthPollNonce.fetch_add(1);
    localHealthPollInFlight.store(false);
    audioProcessor.clearLocalServiceHealthSnapshot();
    updateDariusMrt3Status();
    updateDariusMrt2Status();
}

void Gary4juceAudioProcessorEditor::restoreLocalServiceHealthSnapshot()
{
    const auto snapshot = audioProcessor.getLocalServiceHealthSnapshot();
    if (!snapshot.valid)
        return;

    localGaryOnline = snapshot.garyOnline;
    localTerryOnline = snapshot.terryOnline;
    localJerryOnline = snapshot.jerryOnline;
    localCareyOnline = snapshot.careyOnline;
    localFoundationOnline = snapshot.foundationOnline;
    localSA3Online = snapshot.sa3Online;
    localYueyOnline = snapshot.yueyOnline;
    localAceMusicOnline = snapshot.aceMusicOnline;
    localDariusOnline = snapshot.dariusOnline;
    localOnlineCount = snapshot.getOnlineCount();
    localHealthLastPollMs = snapshot.updatedAtMs;
}

void Gary4juceAudioProcessorEditor::applyLocalServiceHealthResult(
    ServiceType service, bool online, bool pollComplete)
{
    const bool statusChanged = isLocalServiceOnline(service) != online;

    switch (service)
    {
    case ServiceType::Gary:       localGaryOnline = online; break;
    case ServiceType::Terry:      localTerryOnline = online; break;
    case ServiceType::Jerry:      localJerryOnline = online; break;
    case ServiceType::Carey:      localCareyOnline = online; break;
    case ServiceType::Foundation: localFoundationOnline = online; break;
    case ServiceType::SA3:        localSA3Online = online; break;
    case ServiceType::Yuey:       localYueyOnline = online; break;
    case ServiceType::Darius:     localDariusOnline = online; break;
    case ServiceType::AceMusic:   localAceMusicOnline = online; break;
    }

    localOnlineCount = (localGaryOnline ? 1 : 0) + (localTerryOnline ? 1 : 0)
        + (localJerryOnline ? 1 : 0) + (localCareyOnline ? 1 : 0)
        + (localFoundationOnline ? 1 : 0) + (localSA3Online ? 1 : 0)
        + (localYueyOnline ? 1 : 0) + (localDariusOnline ? 1 : 0) + (localAceMusicOnline ? 1 : 0);

    Gary4juceAudioProcessor::LocalServiceHealthSnapshot snapshot;
    snapshot.valid = true;
    snapshot.garyOnline = localGaryOnline;
    snapshot.terryOnline = localTerryOnline;
    snapshot.jerryOnline = localJerryOnline;
    snapshot.careyOnline = localCareyOnline;
    snapshot.foundationOnline = localFoundationOnline;
    snapshot.sa3Online = localSA3Online;
    snapshot.yueyOnline = localYueyOnline;
    snapshot.aceMusicOnline = localAceMusicOnline;
    snapshot.dariusOnline = localDariusOnline;
    snapshot.updatedAtMs = juce::Time::getCurrentTime().toMilliseconds();
    audioProcessor.setLocalServiceHealthSnapshot(snapshot);

    updateAllGenerationButtonStates();
    updateJerrySubTabStates();

    // gary4local's C++ gary lists the models on disk, which changes while it
    // runs (the Python's list never did), so keep the dropdown current: when
    // gary comes online, and on every poll while its tab is open.
    if (service == ServiceType::Gary && online
        && (statusChanged || currentTab == ModelTab::Gary))
        fetchGaryAvailableModels();

    if (service == ServiceType::Jerry && online && currentTab == ModelTab::Jerry)
        fetchJerryAvailableModels();

    if (service == ServiceType::Carey && currentTab == ModelTab::Carey && !careyShowsAceMusic
        && (statusChanged || online))
    {
        refreshCareyAvailableLoras(statusChanged);
        updateCareyEnablementSnapshot();
    }

    // Whatever answers on SA3's port now may not be what said whether it runs automation lanes.
    if (service == ServiceType::SA3 && statusChanged)
    {
        forgetSA3LaneSupport();
        if (online && sa3LanePanelShown())
            checkSA3LaneSupport(getServiceUrl(ServiceType::SA3, "/health"));
    }

    if (service == ServiceType::SA3
        && currentTab == ModelTab::Jerry
        && jerrySubTab == JerrySubTab::SA3)
    {
        if (online)
            refreshSA3AvailableLoras(statusChanged);
        else
        {
            availableSA3Loras.clear();
            syncSA3LoraUi();
        }
        updateSA3EnablementSnapshot();
    }

    if (service == ServiceType::Yuey)
        updateYueyEnablementSnapshot();
    if (service == ServiceType::Darius)
    {
        if (!online)
            dariusMrt2Models = DariusMrt2Models::Unknown; // another darius may answer next time
        updateDariusMrt3Status();
        updateDariusMrt2Status();
        updateDariusSubTabStates();
        if (online && currentTab == ModelTab::Darius && dariusSubTab == DariusSubTab::MRT2)
            checkDariusMrt2Models();
    }

    if (pollComplete)
    {
        localHealthPollInFlight.store(false);
        checkConnectionButton.setEnabled(true);
    }

    if (statusChanged)
        repaint();
}

void Gary4juceAudioProcessorEditor::triggerLocalServiceHealthPoll(bool force)
{
    if (!audioProcessor.getIsUsingLocalhost())
        return;

    const auto nowMs = juce::Time::getCurrentTime().toMilliseconds();
    if (!force && nowMs - localHealthLastPollMs < 2000)
        return;
    if (localHealthPollInFlight.exchange(true))
        return;
    localHealthLastPollMs = nowMs;
    const int pollNonce = localHealthPollNonce.fetch_add(1) + 1;

    const std::weak_ptr<std::atomic<bool>> asyncAlive = editorAsyncAlive;
    auto* editor = this;
    const auto completedProbes = std::make_shared<std::atomic<int>>(0);
    const auto listenerAnswered = std::make_shared<std::atomic<bool>>(false);

    const auto host = audioProcessor.getLocalHost();
    // Through gary4local's listener every service answers on one port, under its own prefix.
    const bool viaListener = audioProcessor.isUsingListener();
    static constexpr int probeCount = static_cast<int>(std::size(localServices));

    auto launchProbe = [asyncAlive, editor, pollNonce, completedProbes, listenerAnswered, host, viaListener](
        ServiceType service, int port)
    {
        const auto path = viaListener
            ? "/" + Gary4juceAudioProcessor::getListenerRoute(toProcessorService(service)) + "/health"
            : juce::String("/health");
        if (viaListener)
            port = ServiceRequests::kListenerPort;

        juce::Thread::launch([asyncAlive, editor, pollNonce, completedProbes, listenerAnswered,
                              viaListener, service, port, host, path]()
        {
            const auto health = probeLocalhostHealth(host, port, path, service == ServiceType::Darius);

            juce::MessageManager::callAsync([asyncAlive, editor, pollNonce, completedProbes, listenerAnswered,
                                             viaListener, service, health]()
            {
                const auto alive = asyncAlive.lock();
                if (alive == nullptr || !alive->load(std::memory_order_acquire))
                    return;
                if (pollNonce != editor->localHealthPollNonce.load()
                    || !editor->audioProcessor.getIsUsingLocalhost())
                    return;

                const bool pollComplete = completedProbes->fetch_add(1) + 1 == probeCount;
                if (viaListener && (health == LocalHealth::Online || health == LocalHealth::ServiceStopped))
                    listenerAnswered->store(true);
                if (pollComplete && editor->localListenerAnswered != listenerAnswered->load())
                {
                    editor->localListenerAnswered = listenerAnswered->load();
                    editor->repaint();
                }
                if (health == LocalHealth::TokenRejected)
                    editor->reportPairingTokenRejected();
                editor->applyLocalServiceHealthResult(service, health == LocalHealth::Online, pollComplete);
            });
        });
    };

    const auto activeService = getActiveLocalService();
    launchProbe(activeService, Gary4juceAudioProcessor::getLocalServicePort(toProcessorService(activeService)));

    for (const auto service : localServices)
        if (service != activeService)
            launchProbe(service, Gary4juceAudioProcessor::getLocalServicePort(toProcessorService(service)));
}

//==============================================================================
// Backend Disconnection and Stall Handling Methods
//==============================================================================

void Gary4juceAudioProcessorEditor::markBackendDisconnectedFromRequestFailure(const juce::String& context)
{
    DBG("Marking backend disconnected after request failure: " + context);

    audioProcessor.setBackendConnectionStatus(false);

    // If processor was already false but editor state is stale, force UI sync.
    if (isConnected)
        updateConnectionStatus(false);
}

bool Gary4juceAudioProcessorEditor::checkForGenerationStall()
{
    if (!isGenerating) return false;

    auto currentTime = juce::Time::getCurrentTime().toMilliseconds();

    // If this is our first progress update, initialize the timer
    if (lastProgressUpdateTime == 0)
    {
        lastProgressUpdateTime = currentTime;
        lastKnownServerProgress = 0;
        return false;
    }

    // Check if we've been stuck without progress for too long
    auto timeSinceLastUpdate = currentTime - lastProgressUpdateTime;

    // Smart timeout: longer for startup (0% progress), shorter once generation begins
    int timeoutSeconds;
    juce::String timeoutReason;

    if (lastKnownServerProgress == 0)
    {
        // Still at 0% - model might still be loading
        timeoutSeconds = STARTUP_TIMEOUT_SECONDS;
        timeoutReason = "startup/model loading";
    }
    else
    {
        // Generation has started - should be making regular progress
        timeoutSeconds = GENERATION_TIMEOUT_SECONDS;
        timeoutReason = "generation progress";
    }

    bool isStalled = (timeSinceLastUpdate > (timeoutSeconds * 1000));

    if (isStalled && !hasDetectedStall)
    {
        DBG("Generation stall detected (" + timeoutReason + ") - no progress for " +
            juce::String(timeSinceLastUpdate / 1000) + " seconds (timeout: " +
            juce::String(timeoutSeconds) + "s)");
        hasDetectedStall = true;
        return true;
    }

    return false;
}

void Gary4juceAudioProcessorEditor::handleGenerationStall()
{
    DBG("Handling generation stall - checking backend health");
    
    // Stop polling immediately
    stopPolling();
    const auto stalledToken = currentGenerationAsyncToken();
    
    // Show immediate feedback
    showStatusMessage("checking backend connection...", 3000);
    
    // Check if backend is actually down
    audioProcessor.checkBackendHealth();
    
    // Give health check time to complete, then handle result
    juce::Component::SafePointer<Gary4juceAudioProcessorEditor> safeThis(this);
    juce::Timer::callAfterDelay(6000, [safeThis, stalledToken]() {
        if (safeThis == nullptr || !safeThis->isGenerationAsyncWorkCurrent(stalledToken))
            return;

        if (!safeThis->audioProcessor.isBackendConnected())
        {
            // Backend is confirmed down
            safeThis->handleBackendDisconnection();
        }
        else
        {
            // Backend is up but generation failed for other reasons
            safeThis->handleGenerationFailure("generation timed out - try again or check backend logs");
        }
    });
}

void Gary4juceAudioProcessorEditor::handleBackendDisconnection()
{
    DBG("=== BACKEND DISCONNECTION CONFIRMED - CLEANING UP STATE ===");
    
    // Update connection status
    updateConnectionStatus(false);

    resetGenerationStateAfterTerminalResult();

    // Show user-friendly error with communication options
    showBackendDisconnectionDialog();
}

void Gary4juceAudioProcessorEditor::handleGenerationFailure(const juce::String& reason)
{
    DBG("Generation failed: " + reason);

    resetGenerationStateAfterTerminalResult();

    // What acemusic-server says when it was started without the tools that
    // remix, score continuation and audio continuation use.
    if (reason.contains("native transcriber and model are required")
        || reason.contains("raw audio requires semantic model"))
    {
        const bool local = audioProcessor.getIsUsingLocalhost();
        showStatusMessage("ACE Music needs its audio tools to use a recording", 6000);
        showGaryNotice("ACE Music audio tools",
                       local ? "Remixing or continuing a recording needs ACE Music's audio tools.\n\n"
                               "In gary4local, open ACE Music and choose \"add audio tools\", then restart ACE Music. "
                               "Generating from a prompt or midi works without them."
                             : "This ACE Music server isn't set up to use recordings. "
                               "Generating from a prompt or midi still works.");
        return;
    }

    // Show error message
    showStatusMessage(reason, 5000);
    if (shouldShowGenerationFailureDialog(reason))
        showGenerationFailureDialog(reason);
}

void Gary4juceAudioProcessorEditor::resetGenerationStateAfterTerminalResult()
{
    isGenerating = false;
    isPolling = false;
    isCurrentlyQueued = false;
    withinWarmup = false;
    continueInProgress = false;

    generationProgress = 0;
    careyWaveformProgress = 0;
    careyWaveformQueued = false;
    lastProgressUpdateTime = 0;
    lastKnownServerProgress = 0;
    hasDetectedStall = false;
    lastKnownProgress = 0;
    targetProgress = 0;
    smoothProgressAnimation = false;
    pollingStartTimeMs = 0;

    setActiveOp(ActiveOp::None);
    invalidateGenerationAsyncWork();
    updateAllGenerationButtonStates();
    repaint();
}

void Gary4juceAudioProcessorEditor::resetStallDetection()
{
    auto currentTime = juce::Time::getCurrentTime().toMilliseconds();

    DBG("=== AGGRESSIVE STALL RESET ===");
    DBG("Old lastProgressUpdateTime: " + juce::String(lastProgressUpdateTime));

    lastProgressUpdateTime = currentTime; // Set to NOW instead of 0
    lastKnownServerProgress = 0;
    hasDetectedStall = false;
    lastKnownProgress = 0;
    targetProgress = 0;
    smoothProgressAnimation = false;

    DBG("New lastProgressUpdateTime: " + juce::String(lastProgressUpdateTime));
    DBG("Stall detection AND animation state aggressively reset");
}

void Gary4juceAudioProcessorEditor::performSmartHealthCheck()
{
    auto currentTime = juce::Time::getCurrentTime().toMilliseconds();
    
    // Don't spam health checks
    if (currentTime - lastHealthCheckTime < MIN_HEALTH_CHECK_INTERVAL_MS)
    {
        DBG("Skipping health check - too soon since last check");
        return;
    }
    
    lastHealthCheckTime = currentTime;
    audioProcessor.checkBackendHealth();
    DBG("Performing smart health check");
}

bool Gary4juceAudioProcessorEditor::shouldShowGenerationFailureDialog(const juce::String& reason) const
{
    if (audioProcessor.getIsUsingLocalhost())
        return false;

    const juce::String normalized = reason.trim().toLowerCase();
    if (normalized.isEmpty())
        return false;

    const auto containsAny = [&normalized](std::initializer_list<const char*> needles) {
        for (const auto* needle : needles)
        {
            if (normalized.contains(needle))
                return true;
        }
        return false;
    };

    if (containsAny({
            "cannot connect",
            "failed to connect",
            "backend not responding",
            "docker compose",
            "localhost",
            "network error",
            "polling failed",
            "failed to fetch checkpoints",
            "failed to fetch model config",
            "check connection first",
        }))
    {
        return false;
    }

    if (containsAny({
            "missing mybuffer.wav",
            "save your recording first",
            "failed to read mybuffer.wav",
            "failed to decode mybuffer.wav",
            "failed to load mybuffer.wav",
            "failed to base64 encode",
            "failed to create ",
            "failed to write ",
            "conditioning audio",
            "audio_duration must be",
            "cover_noise_strength must be",
            "audio_cover_strength must be",
        }))
    {
        return false;
    }

    if (containsAny({
            "traceback",
            "cublas",
            "cuda",
            "runtimeerror",
            "exception",
            "error:",
            "generation failed",
            "request failed",
            "submit failed",
            "status response",
            "timed out",
            "unknown task_id",
            "http ",
            "server error",
        }))
    {
        return true;
    }

    return normalized.length() > 80;
}

void Gary4juceAudioProcessorEditor::showSupportDialog(const juce::String& title,
                                                      const juce::String& message,
                                                      const juce::String& detailText,
                                                      bool showCheckConnectionHint)
{
    DBG("=== SHOWING SUPPORT DIALOG: " + title + " ===");

    class SupportButtonPanel : public juce::Component
    {
    public:
        SupportButtonPanel(Gary4juceAudioProcessorEditor* editor,
                           const juce::String& detailsToCopy,
                           const bool shouldShowConnectionHint)
            : parentEditor(editor),
              detailText(detailsToCopy),
              showConnectionHint(shouldShowConnectionHint)
        {
            if (detailText.isNotEmpty())
            {
                detailEditor = std::make_unique<juce::TextEditor>();
                detailEditor->setMultiLine(true);
                detailEditor->setReadOnly(true);
                detailEditor->setScrollbarsShown(true);
                detailEditor->setCaretVisible(false);
                detailEditor->setPopupMenuEnabled(true);
                detailEditor->setText(detailText, juce::dontSendNotification);
                addAndMakeVisible(detailEditor.get());

                copyButton = std::make_unique<CustomButton>();
                copyButton->setButtonText("copy error");
                copyButton->setButtonStyle(CustomButton::ButtonStyle::Standard);
                copyButton->setTooltip("copy the error details to your clipboard");
                copyButton->onClick = [this]() {
                    juce::SystemClipboard::copyTextToClipboard(detailText);
                    copyButton->setButtonText("copied");
                    if (parentEditor != nullptr)
                        parentEditor->showStatusMessage("error copied to clipboard", 2000);
                };
                addAndMakeVisible(copyButton.get());
            }

            // Create Discord button with icon
            discordButton = std::make_unique<CustomButton>();
            discordButton->setButtonStyle(CustomButton::ButtonStyle::Standard);
            if (editor->discordIcon)
                discordButton->setIcon(editor->discordIcon->createCopy());
            discordButton->setTooltip("Join Discord server");
            discordButton->onClick = [this]() {
                juce::URL("https://discord.gg/VECkyXEnAd").launchInDefaultBrowser();
                // Note: Don't close modal here - let user choose to close or try Twitter too
                };
            addAndMakeVisible(discordButton.get());

            // Create X button with icon
            xButton = std::make_unique<CustomButton>();
            xButton->setButtonStyle(CustomButton::ButtonStyle::Standard);
            if (editor->xIcon)
                xButton->setIcon(editor->xIcon->createCopy());
            xButton->setTooltip("Follow on X/Twitter");
            xButton->onClick = [this]() {
                juce::URL("https://twitter.com/@thepatch_kev").launchInDefaultBrowser();
                // Note: Don't close modal here - let user choose to close or try Discord too
                };
            addAndMakeVisible(xButton.get());

            if (showConnectionHint)
            {
                visualRefLabel = std::make_unique<juce::Label>();
                visualRefLabel->setText("in a few minutes, click this button in the main window:", juce::dontSendNotification);
                visualRefLabel->setJustificationType(juce::Justification::centred);
                visualRefLabel->setColour(juce::Label::textColourId, juce::Colours::white);
                addAndMakeVisible(visualRefLabel.get());

                if (editor->checkConnectionIcon)
                {
                    visualRefButton = std::make_unique<CustomButton>();
                    visualRefButton->setButtonStyle(CustomButton::ButtonStyle::Standard);
                    visualRefButton->setIcon(editor->checkConnectionIcon->createCopy());
                    visualRefButton->setEnabled(false);
                    visualRefButton->setTooltip("this is the check connection button in the main UI");
                    addAndMakeVisible(visualRefButton.get());
                }
            }

            int height = 70;
            if (detailEditor) height += 140;
            if (showConnectionHint) height += 70;
            setSize(340, height);
        }

        void resized() override
        {
            auto area = getLocalBounds().reduced(8);

            if (detailEditor)
            {
                detailEditor->setBounds(area.removeFromTop(140));
                area.removeFromTop(8);
            }

            if (showConnectionHint && visualRefLabel)
            {
                auto visualRefArea = area.removeFromTop(62);
                visualRefLabel->setBounds(visualRefArea.removeFromTop(28));
                if (visualRefButton)
                    visualRefButton->setBounds(visualRefArea.reduced(10).withSizeKeepingCentre(30, 30));
                area.removeFromTop(6);
            }

            auto buttonArea = area.removeFromTop(32);
            const int buttonCount = copyButton ? 3 : 2;
            const int gap = 8;
            const int buttonWidth = (buttonArea.getWidth() - (gap * (buttonCount - 1))) / buttonCount;

            if (copyButton)
            {
                copyButton->setBounds(buttonArea.removeFromLeft(buttonWidth));
                buttonArea.removeFromLeft(gap);
            }
            discordButton->setBounds(buttonArea.removeFromLeft(buttonWidth));
            buttonArea.removeFromLeft(gap);
            xButton->setBounds(buttonArea.removeFromLeft(buttonWidth));
        }

    private:
        Gary4juceAudioProcessorEditor* parentEditor;
        juce::String detailText;
        bool showConnectionHint = false;
        std::unique_ptr<CustomButton> copyButton;
        std::unique_ptr<CustomButton> discordButton;
        std::unique_ptr<CustomButton> xButton;
        std::unique_ptr<CustomButton> visualRefButton;
        std::unique_ptr<juce::Label> visualRefLabel;
        std::unique_ptr<juce::TextEditor> detailEditor;
    };

    auto* alertWindow = new juce::AlertWindow(title,
        message,
        juce::MessageBoxIconType::WarningIcon,
        this);

    auto* customButtons = new SupportButtonPanel(this, detailText, showCheckConnectionHint);
    alertWindow->addCustomComponent(customButtons);
    alertWindow->addButton("close", 999);
    trackEditorModalWindow(alertWindow);
    alertWindow->enterModalState(true,
        juce::ModalCallbackFunction::create([alertWindow](int result) {
            DBG("Modal closed with result: " + juce::String(result));
            delete alertWindow;
        }));
}

void Gary4juceAudioProcessorEditor::showBackendDisconnectionDialog()
{
    const bool usingLocalhost = audioProcessor.getIsUsingLocalhost();

    if (usingLocalhost)
    {
        showSupportDialog("gary4local backend down",
            "it looks like the gary4local backend\n"
            "you were using went down.\n"
            "check that gary4local is still running.\n"
            "if it shows an error log, please @ kev\n"
            "in discord or on twitter so he can fix it!",
            {},
            false);
        return;
    }

    showSupportDialog("remote backend down",
        "we self-host the remote backend from a dgx spark\n"
        "so that it can remain free to use for now.\n"
        "this comes with some reliability tradeoffs...\n"
        "please @ kev in discord or on twitter\n"
        "and he'll reboot it for you.",
        {},
        true);
}

void Gary4juceAudioProcessorEditor::showGenerationFailureDialog(const juce::String& reason)
{
    showSupportDialog("generation failed",
        "copy the details below and send them to kev\n"
        "on discord or twitter.\n"
        "if it looks generic, please still send it anyway.",
        reason,
        false);
}
