// SPDX-FileCopyrightText: 2025-2026 Kevin Griffing
// SPDX-License-Identifier: AGPL-3.0-only

#include "DariusStyles.h"
#include "../Jerry/SA3LaneEditor.h"
#include "../../Utils/Theme.h"

#include <algorithm>

namespace
{
    constexpr int kRowHeight = 24;
    constexpr int kHeaderGap = 4;
    constexpr int kRowGap = 6;

    // What the dice offers, the same list as MRTIPlug2Demo's. Instruments are
    // only offered for a part being played, so MRT3 on drums rolls drum styles.
    struct Suggestion { int category; int roles; const char* text; };
    constexpr Suggestion suggestions[] {
        {0, 1, "Bass guitar"}, {0, 1, "Upright bass"}, {0, 1, "Synth bass"},
        {0, 1, "Round electric bass with syncopated plucks"}, {0, 1, "Deep dub sub-bass"},
        {0, 1, "Warm upright jazz bass"}, {0, 1, "Rubbery analog synth bass"},
        {0, 2, "Congas"}, {0, 2, "Tambourine"}, {0, 2, "Brush kit"},
        {0, 2, "Roomy acoustic kit with ghost snares"}, {0, 2, "Brushed snare and soft ride cymbal"},
        {0, 2, "Punchy drum machine with tight hats"}, {0, 2, "Hand percussion and shakers"},
        {0, 4, "Saxophone"}, {0, 4, "Breathy tenor saxophone"}, {0, 4, "Alto saxophone solo"},
        {0, 4, "Trumpet"}, {0, 4, "Muted trumpet solo"}, {0, 4, "Trombone"},
        {0, 4, "Flute"}, {0, 4, "Clarinet"}, {0, 4, "Oboe"},
        {0, 4, "Violin"}, {0, 4, "Pizzicato cello"}, {0, 4, "Harp"},
        {0, 4, "Felt piano"}, {0, 4, "Hammond organ"}, {0, 4, "Vibraphone"},
        {0, 4, "Fingerpicked nylon-string guitar"}, {0, 4, "Slide guitar"}, {0, 4, "Analog synth lead"},
        {0, 4, "Warm Rhodes chords"}, {0, 4, "Airy flute counter-melody"},
        {0, 4, "Soft analog pads"}, {0, 4, "Muted brass stabs"},
        {1, 7, "Dreamy and spacious with a soft touch"}, {1, 7, "Dark, driving, and syncopated"},
        {1, 7, "Laid-back, dusty, and intimate"}, {1, 7, "Bright, playful, and bouncy"},
        {1, 7, "Loose and warm with a live-room feel"}, {1, 7, "Tense and sparse with lots of space"},
        {2, 7, "Liquid drum and bass"}, {2, 7, "Broken-beat neo-soul"}, {2, 7, "UK garage two-step"},
        {2, 7, "Dub reggae"}, {2, 7, "Disco funk"}, {2, 7, "Ambient jazz"}, {2, 7, "Downtempo trip-hop"}
    };

    void drawDice(juce::Graphics& g, juce::Rectangle<float> bounds, bool hovered, bool pressed)
    {
        const auto background = pressed ? Theme::Colors::Darius
                              : hovered ? Theme::Colors::Darius.brighter(0.3f)
                                        : Theme::Colors::Darius.withAlpha(0.8f);
        g.setColour(background);
        g.fillRoundedRectangle(bounds, 2.0f);
        g.setColour(pressed ? Theme::Colors::Background : juce::Colours::white);
        const float radius = bounds.getWidth() * 0.12f;
        const float offset = bounds.getWidth() * 0.25f;
        const auto centre = bounds.getCentre();
        for (const auto [dx, dy] : { std::pair { 0.f, 0.f }, { -1.f, -1.f }, { 1.f, -1.f }, { -1.f, 1.f }, { 1.f, 1.f } })
            g.fillEllipse(centre.x + dx * offset - radius, centre.y + dy * offset - radius, radius * 2, radius * 2);
    }
}

DariusStyles::DariusStyles()
{
    label.setText("styles", juce::dontSendNotification);
    label.setFont(juce::FontOptions(12.0f));
    label.setColour(juce::Label::textColourId, Theme::Colors::TextSecondary);
    label.setJustificationType(juce::Justification::centredLeft);
    addAndMakeVisible(label);

    addButton.setButtonText("+");
    addButton.setButtonStyle(CustomButton::ButtonStyle::Darius);
    addButton.setTooltip("add a style. weights are relative, and empty styles are skipped");
    addButton.onClick = [this]
    {
        addRow({}, 1.0);
        if (onRowsChanged) onRowsChanged();
        changed();
    };
    addAndMakeVisible(addButton);

    automationButton.setButtonText("automation");
    automationButton.setButtonStyle(CustomButton::ButtonStyle::Standard);
    automationButton.setTooltip("draw each style's weight over time, in a panel beside the plugin");
    automationButton.onClick = [this]
    {
        setAutomationOpen(!lanes.open);
        if (onAutomationToggled) onAutomationToggled();
        changed();
    };
    addChildComponent(automationButton);
    addRow({}, 1.0);
}

void DariusStyles::enableAutomation()
{
    automation = true;
    automationButton.setVisible(true);
    resized();
}

void DariusStyles::setAutomationOpen(bool open)
{
    lanes.open = automation && open;
    automationButton.setButtonStyle(lanes.open ? CustomButton::ButtonStyle::Darius : CustomButton::ButtonStyle::Standard);
    automationButton.repaint();
    updateLanes();
}

bool DariusStyles::drawn(size_t row) const
{
    float amount = 0.f;
    return lanes.open && !sa3lanes::flatAmount(lanes.lanes[row], amount);
}

bool DariusStyles::isAutomated() const
{
    for (size_t i = 0; i < rows.size(); ++i)
        if (drawn(i) && rows[i].text->getText().trim().isNotEmpty())
            return true;
    return false;
}

float DariusStyles::weightOf(const gary::SA3Lane& lane) const
{
    for (size_t i = 0; i < rows.size(); ++i)
        if (&lanes.lanes[i] == &lane)
            return static_cast<float>(rows[i].weight->getValue());
    return 1.f;
}

void DariusStyles::lanesEdited()
{
    for (size_t i = 0; i < rows.size(); ++i)
    {
        float amount = 0.f;
        if (sa3lanes::flatAmount(lanes.lanes[i], amount))
            rows[i].weight->setValue(amount, juce::dontSendNotification);
    }
    updateLanes();
    changed();
}

// Names the lanes after their styles, puts the flat ones at their sliders, and shows the curves
// of the rest in the rows.
void DariusStyles::updateLanes()
{
    for (size_t i = 0; i < rows.size(); ++i)
    {
        auto& row = rows[i];
        auto& lane = lanes.lanes[i];
        const auto text = row.text->getText().trim();
        lane.name = (text.isNotEmpty() ? text : "style " + juce::String(i + 1)).toStdString();
        float amount = 0.f;
        if (lane.points.empty())
            lane.points = { { 0.f, 0.f }, { 1.f, 0.f } };
        if (sa3lanes::flatAmount(lane, amount))
            for (auto& point : lane.points)
                point.amount = static_cast<float>(row.weight->getValue());

        const bool curve = drawn(i);
        row.weight->setVisible(!curve);
        row.badge->setVisible(curve);
        if (curve)
        {
            std::vector<juce::Point<float>> points;
            for (const auto& point : lane.points)
                points.emplace_back(point.position, point.amount);
            row.badge->setCurve(std::move(points), SA3LaneEditor::laneColour(static_cast<int>(i)));
        }
    }
}

int DariusStyles::getPreferredHeight() const
{
    return kRowHeight + kHeaderGap + static_cast<int>(rows.size()) * (kRowHeight + kRowGap);
}

void DariusStyles::resized()
{
    auto area = getLocalBounds();
    auto line = area.removeFromTop(kRowHeight);
    label.setBounds(line.removeFromLeft(70));
    addButton.setBounds(line.removeFromRight(22));
    line.removeFromRight(6);
    automationButton.setBounds(line.removeFromRight(juce::jmin(92, line.getWidth())));
    area.removeFromTop(kHeaderGap);

    for (auto& row : rows)
    {
        line = area.removeFromTop(kRowHeight);
        row.remove->setBounds(line.removeFromRight(22));
        line.removeFromRight(4);
        row.dice->setBounds(line.removeFromRight(20).withSizeKeepingCentre(18, 18));
        line.removeFromRight(4);
        row.text->setBounds(line.removeFromLeft(juce::roundToInt(line.getWidth() * 0.6f)));
        row.weight->setBounds(line.reduced(4, 6));
        row.badge->setBounds(line.reduced(4, 0));
        area.removeFromTop(kRowGap);
    }
}

void DariusStyles::addRow(const juce::String& text, double weight, std::vector<gary::SA3LanePoint> curve)
{
    if (static_cast<int>(rows.size()) >= maxStyles)
        return;

    Row row;
    row.text = std::make_unique<CustomTextEditor>();
    row.text->setMultiLine(false);
    row.text->setReturnKeyStartsNewLine(false);
    row.text->setTextToShowWhenEmpty("style, instrument, mood or genre", juce::Colour(0xff666666));
    row.text->setText(text, juce::dontSendNotification);
    row.text->onTextChange = [this] { changed(); };

    row.weight = std::make_unique<CustomSlider>();
    row.weight->setRange(0.0, 1.0, 0.01);
    row.weight->setValue(juce::jlimit(0.0, 1.0, weight), juce::dontSendNotification);
    row.weight->setThemeColors(Theme::Colors::ButtonInactive, Theme::Colors::Darius,
                               Theme::Colors::TextPrimary, Theme::Colors::TextSecondary);
    row.weight->setTooltip("relative weight. zero mutes this style");
    row.weight->onValueChange = [this] { changed(); };

    row.badge = std::make_unique<SA3LoraAutomationBadge>();
    row.badge->setTooltip("drawn in the automation lanes - reset its lane to use the slider again");
    addChildComponent(*row.badge);

    auto* editor = row.text.get();
    row.dice = std::make_unique<CustomButton>();
    row.dice->setButtonStyle(CustomButton::ButtonStyle::Darius);
    row.dice->setTooltip("roll a style");
    auto* dice = row.dice.get();
    row.dice->onClick = [this, editor] { roll(editor); };
    row.dice->onPaint = [dice](juce::Graphics& g, juce::Rectangle<int> bounds)
    {
        drawDice(g, bounds.toFloat().reduced(1), dice->isMouseOver(), dice->isDown());
    };

    row.remove = std::make_unique<CustomButton>();
    row.remove->setButtonText("-");
    row.remove->setButtonStyle(CustomButton::ButtonStyle::Darius);
    row.remove->setTooltip("remove this style");
    auto* remove = row.remove.get();
    row.remove->onClick = [this, remove]
    {
        for (size_t i = 0; i < rows.size(); ++i)
            if (rows[i].remove.get() == remove)
            {
                // Removing the clicked button's row from inside its own click is
                // unsafe, so let the click finish first.
                const juce::Component::SafePointer<DariusStyles> safe(this);
                const int index = static_cast<int>(i);
                juce::MessageManager::callAsync([safe, index]
                {
                    if (safe != nullptr) safe->removeRow(index);
                });
                return;
            }
    };

    for (auto* component : { static_cast<juce::Component*>(row.text.get()), static_cast<juce::Component*>(row.weight.get()),
                             static_cast<juce::Component*>(row.dice.get()), static_cast<juce::Component*>(row.remove.get()) })
        addAndMakeVisible(component);
    rows.push_back(std::move(row));
    gary::SA3Lane lane;
    lane.points = std::move(curve);
    lanes.lanes.push_back(std::move(lane));
    updateLanes();
    updateButtons();
    if (onLanesReplaced) onLanesReplaced();
}

void DariusStyles::removeRow(int index)
{
    if (!juce::isPositiveAndBelow(index, static_cast<int>(rows.size())) || rows.size() <= 1)
        return;
    rows.erase(rows.begin() + index);
    lanes.lanes.erase(lanes.lanes.begin() + index);
    updateLanes();
    updateButtons();
    if (onLanesReplaced) onLanesReplaced();
    if (onRowsChanged) onRowsChanged();
    changed();
}

void DariusStyles::updateButtons()
{
    addButton.setEnabled(static_cast<int>(rows.size()) < maxStyles);
    for (auto& row : rows)
        row.remove->setVisible(rows.size() > 1);
}

void DariusStyles::changed()
{
    updateLanes();
    if (onChange) onChange();
}

void DariusStyles::roll(CustomTextEditor* editor)
{
    auto row = std::find_if(rows.begin(), rows.end(),
                            [editor](const Row& candidate) { return candidate.text.get() == editor; });
    if (row == rows.end())
        return;

    const int parts = partsToSuggest ? partsToSuggest() : 7;
    const int category = row->diceCategory;
    row->diceCategory = (category + 1) % 3;

    // Prefer a style no row is using; failing that, anything but this row's own.
    const auto inUse = [this](const char* text)
    {
        return std::any_of(rows.begin(), rows.end(),
                           [text](const Row& other) { return other.text->getText() == text; });
    };
    std::vector<const char*> choices;
    for (const auto& suggestion : suggestions)
        if (suggestion.category == category && (suggestion.roles & parts) && !inUse(suggestion.text))
            choices.push_back(suggestion.text);
    if (choices.empty())
        for (const auto& suggestion : suggestions)
            if (suggestion.category == category && (suggestion.roles & parts) && editor->getText() != suggestion.text)
                choices.push_back(suggestion.text);
    if (choices.empty())
        return;

    editor->setText(choices[(size_t) juce::Random::getSystemRandom().nextInt((int) choices.size())],
                    juce::sendNotification);
}

juce::Array<juce::var> DariusStyles::getStyles(double beats) const
{
    juce::Array<juce::var> styles;
    for (size_t i = 0; i < rows.size(); ++i)
    {
        const auto& row = rows[i];
        const auto& points = lanes.lanes[i].points;
        const auto text = row.text->getText().trim();
        const bool curve = drawn(i) && beats > 0.0;
        const bool heard = curve ? std::any_of(points.begin(), points.end(), [](const auto& point) { return point.amount > 0.f; })
                                 : row.weight->getValue() > 0.0;
        if (text.isEmpty() || !heard)
            continue;
        auto style = std::make_unique<juce::DynamicObject>();
        style->setProperty("text", text);
        if (curve)
        {
            juce::Array<juce::var> weights;
            for (const auto& point : points)
                weights.add(juce::Array<juce::var> { point.position * beats, static_cast<double>(point.amount) });
            style->setProperty("weight", weights);
        }
        else
            style->setProperty("weight", row.weight->getValue());
        styles.add(juce::var(style.release()));
    }
    return styles;
}

juce::var DariusStyles::getState() const
{
    juce::Array<juce::var> styles;
    for (size_t i = 0; i < rows.size(); ++i)
    {
        const auto& row = rows[i];
        auto style = std::make_unique<juce::DynamicObject>();
        style->setProperty("text", row.text->getText());
        style->setProperty("weight", row.weight->getValue());
        float amount = 0.f;
        if (!sa3lanes::flatAmount(lanes.lanes[i], amount))
        {
            juce::Array<juce::var> curve;
            for (const auto& point : lanes.lanes[i].points)
                curve.add(juce::Array<juce::var> { static_cast<double>(point.position), static_cast<double>(point.amount) });
            style->setProperty("curve", curve);
        }
        styles.add(juce::var(style.release()));
    }
    return styles;
}

void DariusStyles::setState(const juce::var& state)
{
    const auto* styles = state.getArray();
    if (styles == nullptr || styles->isEmpty())
        return;
    rows.clear();
    lanes.lanes.clear();
    for (const auto& style : *styles)
    {
        std::vector<gary::SA3LanePoint> curve;
        if (const auto* points = style.getProperty("curve", {}).getArray())
            for (const auto& point : *points)
                if (point.size() == 2 && curve.size() < gary::kSA3MaxLanePoints)
                    curve.push_back({ juce::jlimit(0.f, 1.f, static_cast<float>(point[0])), juce::jlimit(0.f, 1.f, static_cast<float>(point[1])) });
        gary::SortLanePoints(curve);
        addRow(style.getProperty("text", {}).toString(), static_cast<double>(style.getProperty("weight", 1.0)), std::move(curve));
    }
    resized(); // the same number of rows leaves the height alone, and these are new ones
    if (onRowsChanged) onRowsChanged();
}
