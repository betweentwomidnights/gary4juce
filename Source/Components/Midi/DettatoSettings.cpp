// SPDX-FileCopyrightText: 2025-2026 Kevin Griffing
// SPDX-License-Identifier: AGPL-3.0-only

#include "DettatoSettings.h"
#include "../../Utils/Theme.h"

namespace
{
    constexpr int kMargin = 16;
    using Kind = dettato::DettatoService::JobKind;
}

DettatoSettings::DettatoSettings(std::shared_ptr<dettato::DettatoService> s, juce::PropertiesFile& prefs)
    : service(std::move(s)), preferences(prefs)
{
    const auto add = [this](juce::Label& label, const juce::String& text, juce::FontOptions font, juce::Colour colour)
    {
        label.setText(text, juce::dontSendNotification);
        label.setFont(font);
        label.setColour(juce::Label::textColourId, colour);
        label.setJustificationType(juce::Justification::topLeft);
        addAndMakeVisible(label);
    };
    add(title, "midi transcription", Theme::Fonts::HeaderLarge, Theme::Colors::TextPrimary);
    add(subtitle, "dettato writes down the notes of a recording, an output or a stem, with a part for each "
                  "instrument and the drums. it runs on this computer. nothing is uploaded, and it works with "
                  "the remote backend too.", Theme::Fonts::Body, Theme::Colors::TextSecondary);
    add(installStatus, {}, Theme::Fonts::Body, Theme::Colors::TextPrimary);
    installStatus.setJustificationType(juce::Justification::centredLeft);
    add(licence, "the model's licence is Apache 2.0. some of the music it was trained on was shared for "
                 "non-commercial use.", Theme::Fonts::Small, Theme::Colors::TextSecondary);
#if JUCE_MAC
    add(gpuHint, "Metal on Apple Silicon. Intel Macs always run on the CPU: slower, but it works.",
        Theme::Fonts::Small, Theme::Colors::TextSecondary);
#else
    add(gpuHint, "needs a graphics card of its own (NVIDIA, AMD or Intel). without one it runs on the CPU, "
                 "which is slower.", Theme::Fonts::Small, Theme::Colors::TextSecondary);
#endif
    add(jobStatus, {}, Theme::Fonts::Body, Theme::Colors::TextSecondary);
    add(storage, "stored in " + service->getDirectory().getFullPathName() + "  (moves with gary's audio storage)",
        Theme::Fonts::Small, Theme::Colors::TextSecondary);
    storage.setTooltip(service->getDirectory().getFullPathName());

    installButton.onClick = [this]
    {
        if (service->isInstalled())
        {
            service->remove();
            lastMessage = service->hasPendingRemoval()
                ? "dettato is in use; it finishes uninstalling when gary4juce next loads" : "dettato removed";
            lastMessageIsError = false;
        }
        else
            service->startInstall();
        refresh();
    };
    addAndMakeVisible(installButton);

    gpuToggle.setColour(juce::ToggleButton::textColourId, Theme::Colors::TextPrimary);
    gpuToggle.setColour(juce::ToggleButton::tickColourId, Theme::Colors::PrimaryRed);
    gpuToggle.setToggleState(preferences.getBoolValue(kUseGpuPreference, true), juce::dontSendNotification);
    gpuToggle.onClick = [this]
    {
        preferences.setValue(kUseGpuPreference, gpuToggle.getToggleState());
        preferences.saveIfNeeded();
    };
    addAndMakeVisible(gpuToggle);

    testButton.setButtonStyle(CustomButton::ButtonStyle::Gary);
    testButton.setTooltip("has dettato write down four test notes");
    testButton.onClick = [this] { service->startTest(gpuToggle.getToggleState()); refresh(); };
    addAndMakeVisible(testButton);
    cancelButton.onClick = [this] { service->cancelJob(); };
    addAndMakeVisible(cancelButton);

    progressBar.setColour(juce::ProgressBar::foregroundColourId, Theme::Colors::PrimaryRed);
    progressBar.setColour(juce::ProgressBar::backgroundColourId, juce::Colour(0xff2a2a2a));
    progressBar.setTextToDisplay({});
    addAndMakeVisible(progressBar);

    setSize(560, 330);
    refresh();
    startTimerHz(10);
}

DettatoSettings::~DettatoSettings() { stopTimer(); }

void DettatoSettings::timerCallback()
{
    const auto job = service->getJob();
    if (job.running)
    {
        // The first run on a GPU compiles its shaders before it reports anything.
        progressValue = job.progress > 0.0 ? job.progress : -1.0;
        refresh();
    }
    else if (renderedRunning)
    {
        lastMessage = job.succeeded ? job.status : job.error;
        lastMessageIsError = !job.succeeded;
        refresh();
    }
}

void DettatoSettings::refresh()
{
    const auto job = service->getJob();
    const bool running = renderedRunning = job.running;
    const bool installed = service->isInstalled();
    const auto& tag = dettato::pinnedRuntime().tag;
    const auto older = installed ? juce::String() : service->installedOlderRuntimeTag();
    const auto size = native_runtime::formatBytes(service->downloadBytes());

    installStatus.setText(!service->isAvailableForPlatform() ? juce::String("not available on this platform yet")
                          : installed ? "dettato " + tag + " installed"
                          : running && job.kind == Kind::Install ? "installing dettato " + tag
                          : older.isNotEmpty() ? "dettato " + older + " installed. update to " + tag + ", about " + size
                                               : "not installed. runtime and model, about " + size,
                          juce::dontSendNotification);
    installButton.setButtonText(installed ? "remove" : older.isNotEmpty() ? "update" : "install");
    installButton.setButtonStyle(installed ? CustomButton::ButtonStyle::Standard : CustomButton::ButtonStyle::Gary);
    installButton.setEnabled(service->isAvailableForPlatform() && !running);
    gpuToggle.setEnabled(!running);
    testButton.setEnabled(installed && !running);
    testButton.setButtonText(running && job.kind == Kind::Test ? "testing" : "test");
    cancelButton.setVisible(running);
    progressBar.setVisible(running);
    jobStatus.setText(running ? (job.kind == Kind::Test && job.progress <= 0.0
                                     ? juce::String("getting ready. the first run on a GPU takes about 20 seconds")
                                     : job.status)
                              : lastMessage, juce::dontSendNotification);
    jobStatus.setColour(juce::Label::textColourId, running ? Theme::Colors::TextSecondary
                        : lastMessageIsError ? Theme::Colors::PrimaryRed : Theme::Colors::TextPrimary);
}

void DettatoSettings::paint(juce::Graphics& g) { g.fillAll(juce::Colour(0xff1e1e1e)); }

void DettatoSettings::resized()
{
    auto area = getLocalBounds().reduced(kMargin);
    title.setBounds(area.removeFromTop(28));
    subtitle.setBounds(area.removeFromTop(50));
    area.removeFromTop(6);
    auto line = area.removeFromTop(34);
    installButton.setBounds(line.removeFromRight(110).reduced(0, 3));
    installStatus.setBounds(line);
    licence.setBounds(area.removeFromTop(20));
    area.removeFromTop(10);
    gpuToggle.setBounds(area.removeFromTop(28).removeFromLeft(260));
    gpuHint.setBounds(area.removeFromTop(20));
    area.removeFromTop(10);
    line = area.removeFromTop(32);
    testButton.setBounds(line.removeFromRight(110));
    line.removeFromRight(8);
    cancelButton.setBounds(line.removeFromRight(90));
    line.removeFromRight(8);
    progressBar.setBounds(line.reduced(0, 9));
    jobStatus.setBounds(area.removeFromTop(36));
    storage.setBounds(area.removeFromBottom(18));
}
