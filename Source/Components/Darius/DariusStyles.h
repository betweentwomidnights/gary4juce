// SPDX-FileCopyrightText: 2025-2026 Kevin Griffing
// SPDX-License-Identifier: AGPL-3.0-only

#pragma once

#include <JuceHeader.h>

#include "../Base/CustomButton.h"
#include "../Base/CustomSlider.h"
#include "../Base/CustomTextEditor.h"
#include "../Jerry/SA3Lanes.h"

#include <functional>
#include <memory>
#include <vector>

// The "styles" part of the MRT3 and MRT2 tabs: up to four prompts with weights, each with a
// dice, under a label and the button that adds one.
class DariusStyles : public juce::Component
{
public:
    DariusStyles();

    void resized() override;
    // The label and every row. It changes with the number of rows; onRowsChanged says when.
    int getPreferredHeight() const;

    // What a render is sent: the rows with text and some weight, as [{text, weight}]. A drawn
    // weight is its curve over `beats`, as [[beat, weight], ...].
    juce::Array<juce::var> getStyles(double beats = 0.0) const;

    // Every row, for the editor's saved state.
    juce::var getState() const;
    void setState(const juce::var& rows);

    // Automation: one lane for each row, in the same order. A lane that is still a flat line is its
    // row's slider in another form, so the two move together. Off until this is called.
    void enableAutomation();
    sa3lanes::State& getLanes() { return lanes; }
    const sa3lanes::State& getLanes() const { return lanes; }
    void setAutomationOpen(bool open);
    bool isAutomated() const; // a render would be sent a curve
    float weightOf(const gary::SA3Lane& lane) const;
    void lanesEdited(); // after drawing in them
    std::function<void()> onAutomationToggled;
    std::function<void()> onLanesReplaced; // a row came or went, or all of them did

    // The parts the dice may suggest instruments for: bass 1, drums 2, other 4. All without it.
    std::function<int()> partsToSuggest;
    std::function<void()> onChange;
    std::function<void()> onRowsChanged;

private:
    struct Row
    {
        std::unique_ptr<CustomTextEditor> text;
        std::unique_ptr<CustomSlider> weight;
        std::unique_ptr<SA3LoraAutomationBadge> badge; // in the slider's place while its lane is drawn
        std::unique_ptr<CustomButton> dice;
        std::unique_ptr<CustomButton> remove;
        int diceCategory = 0; // instrument, mood, genre in turn
    };

    bool drawn(size_t row) const;
    void updateLanes();
    void addRow(const juce::String& text, double weight, std::vector<gary::SA3LanePoint> curve = {});
    void removeRow(int index);
    void roll(CustomTextEditor* editor);
    void updateButtons();
    void changed();

    juce::Label label;
    CustomButton automationButton;
    CustomButton addButton;
    bool automation = false;
    sa3lanes::State lanes;
    std::vector<Row> rows;

    static constexpr int maxStyles = 4;
};
