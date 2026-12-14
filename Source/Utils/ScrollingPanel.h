// SPDX-FileCopyrightText: 2025-2026 Kevin Griffing
// SPDX-License-Identifier: AGPL-3.0-only

#pragma once

#include <JuceHeader.h>

// Every model tab keeps its title at the top and its main action buttons in a
// fixed footer at the bottom. The controls between them scroll when the panel
// is short, so the action buttons never fall off the bottom of the editor.
namespace ScrollingPanel
{
    // Height of a footer that holds one row of action buttons.
    constexpr int kFooterHeight = 48;
    // Height of the action buttons inside it.
    constexpr int kFooterButtonHeight = 36;

    // Sizes a viewport's content to fit what `layout` lays out. `layout` places
    // the controls for the given content width and returns the height they need.
    // The scrollbar only takes width when the controls don't fit. Returns the
    // content height.
    template <typename Layout>
    int fitContent(juce::Viewport& viewport, juce::Component& content, Layout&& layout, int minimumWidth = 0)
    {
        int width = juce::jmax(minimumWidth, viewport.getWidth());
        int height = layout(width);
        if (height > viewport.getHeight())
        {
            width = juce::jmax(minimumWidth, width - viewport.getScrollBarThickness());
            height = layout(width);
        }

        content.setSize(width, height);
        if (height <= viewport.getHeight())
            viewport.setViewPosition(0, 0);
        return height;
    }
}
