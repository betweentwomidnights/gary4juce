// SPDX-FileCopyrightText: 2025-2026 Kevin Griffing
// SPDX-License-Identifier: AGPL-3.0-only

#pragma once

#include <JuceHeader.h>

#include <iostream>

// Draws a component offscreen into a PNG. False if the picture came out blank.
inline bool saveSnapshot(juce::Component& ui, const juce::File& file, int width, int height)
{
    ui.setSize(width, height);
    juce::Image image(juce::Image::ARGB, width, height, true);
    {
        // The drawing reaches the image when this goes out of scope, not before.
        juce::Graphics g(image);
        g.fillAll(juce::Colours::black);
        ui.paintEntireComponent(g, false);
    }
    file.deleteFile();
    juce::FileOutputStream out(file);
    juce::PNGImageFormat().writeImageToStream(image, out);

    const juce::Image::BitmapData pixels(image, juce::Image::BitmapData::readOnly);
    for (int y = 0; y < height; ++y)
        for (int x = 0; x < width; ++x)
            if (pixels.getPixelColour(x, y).getBrightness() > 0.5f)
                for (int row = 0; row < height; ++row)
                    for (int column = 0; column < width; ++column)
                        if (pixels.getPixelColour(column, row).getBrightness() < 0.2f)
                            return true;
    std::cout << "FAIL: " << file.getFileName() << " is blank\n";
    return false;
}
