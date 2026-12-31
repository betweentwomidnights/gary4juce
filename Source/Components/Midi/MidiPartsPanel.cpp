// SPDX-FileCopyrightText: 2025-2026 Kevin Griffing
// SPDX-License-Identifier: AGPL-3.0-only

#include "MidiPartsPanel.h"
#include "../../Utils/CustomLookAndFeel.h"
#include "../../Utils/Theme.h"

#include <numeric>

namespace
{
    constexpr int kMargin = 10;
    constexpr int kHeaderHeight = 24;
    constexpr int kRowHeight = 44;
    constexpr int kRowGap = 4;
    constexpr int kHintHeight = 28;
    constexpr int kTempoHeight = 24;
    constexpr int kStatusHeight = 48;
    constexpr int kVisibleRows = 6;
    // The GPU driver compiles dettato's shaders the first time, before any progress.
    constexpr double kSlowStartMs = 4000.0;
}

// One part, or all of them: a name, how many notes, and the notes. The whole row is the drag handle.
class MidiPartsPanel::Row : public juce::Component,
                            public juce::SettableTooltipClient
{
public:
    Row(MidiPartsPanel& panel, std::vector<size_t> partIndices, const juce::String& rowName)
        : owner(panel), indices(std::move(partIndices)), name(rowName)
    {
        for (auto i : indices)
            count += (int) owner.parts[i].notes.size();
        setMouseCursor(juce::MouseCursor::DraggingHandCursor);
        setTooltip(indices.size() > 1 ? "drag every part into your daw, one midi file each"
                                      : "drag " + name + " into your daw");
    }

    void paint(juce::Graphics& g) override
    {
        const auto bounds = getLocalBounds();
        g.setColour(juce::Colour(isMouseOver() || dragging ? 0xff2a2a2a : 0xff161616));
        g.fillRect(bounds);
        g.setColour(dragging ? juce::Colours::orange : juce::Colour(0xff404040));
        g.drawRect(bounds, 1);

        auto area = bounds.reduced(8, 4);
        auto label = area.removeFromLeft(112);
        area.removeFromLeft(6);
        g.setColour(Theme::Colors::TextPrimary);
        g.setFont(Theme::Fonts::Body.withStyle("Bold"));
        g.drawFittedText(name, label.removeFromTop(label.getHeight() / 2), juce::Justification::centredLeft, 1, 0.75f);
        g.setColour(Theme::Colors::TextSecondary);
        g.setFont(Theme::Fonts::Small);
        g.drawText(juce::String(count) + (count == 1 ? " note" : " notes"), label, juce::Justification::centredLeft);
        drawNotes(g, area.toFloat());
    }

    void mouseEnter(const juce::MouseEvent&) override { repaint(); }
    void mouseExit(const juce::MouseEvent&) override { repaint(); }
    void mouseDown(const juce::MouseEvent&) override { started = false; }

    void mouseDrag(const juce::MouseEvent& e) override
    {
        if (started || e.getDistanceFromDragStart() < 6)
            return;
        started = dragging = true;
        repaint();
        std::vector<midi_parts::Part> chosen;
        for (auto i : indices)
            chosen.push_back(owner.parts[i]);
        juce::Component::SafePointer<Row> safeThis(this);
        owner.host.drag(chosen, owner.seconds, owner.tempo(), this);
        if (safeThis == nullptr)
            return;
        dragging = false;
        repaint();
    }

private:
    void drawNotes(juce::Graphics& g, juce::Rectangle<float> area)
    {
        int low = 127, high = 0;
        for (auto i : indices)
            for (const auto& note : owner.parts[i].notes)
            {
                low = juce::jmin(low, note.pitch);
                high = juce::jmax(high, note.pitch);
            }
        const float lanes = (float) juce::jmax(12, high - low + 1);
        const float lane = area.getHeight() / lanes, thick = juce::jmax(1.5f, lane);
        const float top = area.getY() + (lanes - (float) (high - low + 1)) * 0.5f * lane;
        const double length = juce::jmax(0.1, owner.seconds);
        for (auto i : indices)
        {
            g.setColour(owner.parts[i].isDrum && indices.size() > 1 ? Theme::Colors::PrimaryRed.withAlpha(0.45f)
                                                                    : Theme::Colors::PrimaryRed);
            for (const auto& note : owner.parts[i].notes)
            {
                const float x = area.getX() + area.getWidth() * (float) juce::jlimit(0.0, 1.0, note.onset / length);
                const float end = area.getX() + area.getWidth() * (float) juce::jlimit(0.0, 1.0, note.offset / length);
                g.fillRect(x, top + (float) (high - note.pitch) * lane, juce::jmax(1.5f, end - x - 0.5f), thick);
            }
        }
    }

    MidiPartsPanel& owner;
    std::vector<size_t> indices;
    juce::String name;
    int count = 0;
    bool started = false, dragging = false;
};

MidiPartsPanel::MidiPartsPanel(const juce::String& panelTitle, std::shared_ptr<dettato::DettatoService> s,
                               const juce::String& key, Host h)
    : service(std::move(s)), jobKey(key), host(std::move(h))
{
    setup(panelTitle);
    startedMs = juce::Time::getMillisecondCounterHiRes();
    timerCallback();
    startTimerHz(15);
}

MidiPartsPanel::MidiPartsPanel(const juce::String& panelTitle, std::vector<midi_parts::Part> p, double length,
                               const juce::String& align, Host h)
    : host(std::move(h)), alignment(align)
{
    setup(panelTitle);
    showParts(std::move(p), length);
}

MidiPartsPanel::~MidiPartsPanel()
{
    stopTimer();
    setLookAndFeel(nullptr);
    if (waiting())
        if (const auto job = service->getJob(); job.running && job.key == jobKey)
            service->cancelJob();
}

void MidiPartsPanel::setup(const juce::String& panelTitle)
{
    setOpaque(true);
    setWantsKeyboardFocus(true);
    setLookAndFeel(&CustomLookAndFeel::popupLookAndFeel());

    title.setText(panelTitle, juce::dontSendNotification);
    title.setFont(Theme::Fonts::Header);
    title.setColour(juce::Label::textColourId, Theme::Colors::TextPrimary);
    addAndMakeVisible(title);

    closeButton.setButtonText("x");
    closeButton.setTooltip("close");
    closeButton.onClick = [this]
    {
        // Closing destroys this component. Run the editor's callback after this button unwinds.
        juce::MessageManager::callAsync(host.close);
    };
    addAndMakeVisible(closeButton);

    rowsViewport.setViewedComponent(&rowsContent, false);
    rowsViewport.setScrollBarsShown(true, false);
    rowsViewport.setScrollOnDragMode(juce::Viewport::ScrollOnDragMode::never);   // a drag takes the midi out
    rowsViewport.setScrollBarThickness(10);
    addChildComponent(rowsViewport);

    progressBar.setColour(juce::ProgressBar::foregroundColourId, Theme::Colors::PrimaryRed);
    progressBar.setColour(juce::ProgressBar::backgroundColourId, juce::Colour(0xff2a2a2a));
    progressBar.setTextToDisplay({});
    addChildComponent(progressBar);
    bpmControl.setRange(20.0, 400.0, 0.1);
    bpmControl.setStep(1.0);
    bpmControl.setTooltip("the tempo the midi is written at. drag up/down or use the wheel; double-click to type");
    bpmControl.onValueChange = [this](double) { tempoChanged(); };
    addChildComponent(bpmControl);
    halfButton.setButtonText("1/2");
    halfButton.setTooltip("half the bpm");
    halfButton.onClick = [this] { bpmControl.setValue(bpmControl.getValue() / 2.0); };
    doubleButton.setButtonText("x2");
    doubleButton.setTooltip("double the bpm");
    doubleButton.onClick = [this] { bpmControl.setValue(bpmControl.getValue() * 2.0); };
    addChildComponent(halfButton);
    addChildComponent(doubleButton);

    for (auto* label : { &status, &hint, &tempoSource })
    {
        label->setFont(label == &status ? Theme::Fonts::Body : Theme::Fonts::Small);
        label->setColour(juce::Label::textColourId, Theme::Colors::TextSecondary);
        label->setJustificationType(juce::Justification::centredLeft);
        addChildComponent(*label);
    }
}

void MidiPartsPanel::showParts(std::vector<midi_parts::Part> newParts, double newSeconds)
{
    parts = std::move(newParts);
    seconds = newSeconds;
    for (const auto& part : parts)
        for (const auto& note : part.notes)
            seconds = juce::jmax(seconds, note.offset);
    rows.clear();
    if (parts.size() > 1)
    {
        std::vector<size_t> all(parts.size());
        std::iota(all.begin(), all.end(), (size_t) 0);
        rows.push_back(std::make_unique<Row>(*this, all, "everything"));
    }
    for (size_t i = 0; i < parts.size(); ++i)
        rows.push_back(std::make_unique<Row>(*this, std::vector<size_t> { i }, parts[i].name));
    for (auto& row : rows)
        rowsContent.addAndMakeVisible(*row);
    if (parts.empty() && message.isEmpty())
        message = "no notes heard in this audio";

    const bool ownTempo = choosesTempo() && !parts.empty();
    if (ownTempo)
    {
        const auto suggested = host.suggestTempo(parts);
        bpmControl.setValue(suggested.bpm, false);
        tempoSource.setText(suggested.from, juce::dontSendNotification);
    }
    for (auto* component : { (juce::Component*) &bpmControl, (juce::Component*) &halfButton,
                             (juce::Component*) &doubleButton, (juce::Component*) &tempoSource })
        component->setVisible(ownTempo);

    // One digit after the point, and none of a whole number.
    const auto projectBpm = juce::String(host.projectTempo(), 1).upToLastOccurrenceOf(".0", false, false);
    hint.setText(alignment.isNotEmpty() ? alignment
                     : ownTempo ? juce::String("set your project to this bpm and it lines up with the audio when both start together.")
                     : "timed as played. at " + projectBpm + " bpm it lines up with the audio when both start together.",
                 juce::dontSendNotification);
    status.setText(message, juce::dontSendNotification);
    progressBar.setVisible(false);
    rowsViewport.setVisible(!parts.empty());
    hint.setVisible(!parts.empty());
    status.setVisible(parts.empty());
    resized();
    if (onHeightChanged)
        onHeightChanged();
}

void MidiPartsPanel::tempoChanged()
{
    tempoSource.setText({}, juce::dontSendNotification);
    if (host.tempoChosen)
        host.tempoChosen(bpmControl.getValue());
}

void MidiPartsPanel::timerCallback()
{
    if (!waiting())
        return stopTimer();
    if (const auto result = service->find(jobKey))
    {
        if (result->nearlySilent)
            message = "there is next to nothing to hear in this audio";
        return showParts(result->parts, result->seconds);
    }

    const auto job = service->getJob();
    if (job.key != jobKey || !job.running)
    {
        message = job.key == jobKey && job.error.isNotEmpty() ? job.error : "the transcription did not finish";
        return showParts({}, 0.0);
    }
    const bool heard = job.progress > 0.01;
    progressValue = heard ? job.progress : -1.0;
    progressBar.setVisible(true);
    status.setVisible(true);
    status.setText(heard ? "listening: " + juce::String(juce::roundToInt(job.progress * 100.0)) + "%"
                   : juce::Time::getMillisecondCounterHiRes() - startedMs > kSlowStartMs
                       ? juce::String("getting your GPU ready. only the first time is this slow")
                       : juce::String("loading dettato"),
                   juce::dontSendNotification);
}

int MidiPartsPanel::preferredHeight() const
{
    const int body = rows.empty() ? kStatusHeight
        : juce::jmin((int) rows.size(), kVisibleRows) * (kRowHeight + kRowGap) - kRowGap + 4 + kHintHeight
              + (choosesTempo() ? kTempoHeight + 4 : 0);
    return 2 * kMargin + kHeaderHeight + 6 + body;
}

void MidiPartsPanel::paint(juce::Graphics& g)
{
    g.fillAll(Theme::Colors::Background);
    g.setColour(Theme::Colors::PrimaryRed);
    g.drawRect(getLocalBounds(), 1);
}

void MidiPartsPanel::resized()
{
    auto area = getLocalBounds().reduced(kMargin);
    auto header = area.removeFromTop(kHeaderHeight);
    closeButton.setBounds(header.removeFromRight(26));
    title.setBounds(header);
    area.removeFromTop(6);
    if (rows.empty())
    {
        progressBar.setBounds(area.removeFromTop(16));
        status.setBounds(progressBar.isVisible() ? area.withTrimmedTop(4) : area.withTop(progressBar.getY()));
        return;
    }
    hint.setBounds(area.removeFromBottom(kHintHeight));
    area.removeFromBottom(4);
    if (choosesTempo())
    {
        auto row = area.removeFromBottom(kTempoHeight);
        area.removeFromBottom(4);
        bpmControl.setBounds(row.removeFromLeft(78));
        row.removeFromLeft(4);
        halfButton.setBounds(row.removeFromLeft(36));
        row.removeFromLeft(4);
        doubleButton.setBounds(row.removeFromLeft(36));
        row.removeFromLeft(4);
        tempoSource.setBounds(row);
    }
    rowsViewport.setBounds(area);
    const int height = (int) rows.size() * (kRowHeight + kRowGap) - kRowGap;
    const int width = area.getWidth() - (height > area.getHeight() ? rowsViewport.getScrollBarThickness() + 2 : 0);
    rowsContent.setSize(width, height);
    for (size_t i = 0; i < rows.size(); ++i)
        rows[i]->setBounds(0, (int) i * (kRowHeight + kRowGap), width, kRowHeight);
}

bool MidiPartsPanel::keyPressed(const juce::KeyPress& key)
{
    if (key != juce::KeyPress::escapeKey)
        return false;
    juce::MessageManager::callAsync(host.close);
    return true;
}
