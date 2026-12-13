// SPDX-License-Identifier: AGPL-3.0-only
#pragma once

#include "../../Utils/ServiceRequests.h"

namespace DariusRender
{
    inline juce::var settings(const juce::String& role, const juce::Array<juce::var>& styles, int bars,
                              double beatBpm, int beatsPerBar)
    {
        auto request = std::make_unique<juce::DynamicObject>();
        request->setProperty("model", "base");
        request->setProperty("role", role);
        request->setProperty("styles", styles);
        if (bars > 0 && beatBpm > 0.0 && beatsPerBar > 0)
        {
            auto priming = std::make_unique<juce::DynamicObject>();
            priming->setProperty("bars", bars);
            priming->setProperty("bpm", beatBpm);
            priming->setProperty("beatsPerBar", beatsPerBar);
            request->setProperty("priming", juce::var(priming.release()));
        }
        return juce::var(request.release());
    }

    struct Result
    {
        juce::MemoryBlock wav;
        juce::String error;
        int status = 0;
        int primedFrames = 0;
    };

    inline Result render(const juce::URL& endpoint, const juce::File& source, const juce::var& request)
    {
        Result result;
        constexpr auto maxInputBytes = 256 * 1024 * 1024;
        constexpr auto maxOutputBytes = 600 * 48000 * 4 + 44;

        juce::MemoryBlock input;
        const auto size = source.getSize();
        if (size <= 0 || size > maxInputBytes || !source.loadFileAsData(input)
            || input.getSize() != static_cast<size_t>(size))
        {
            result.error = "could not read the source WAV";
            return result;
        }

        const auto header = "X-MRT-Settings: " + juce::URL::addEscapeChars(juce::JSON::toString(request, true), false);
        if (header.getNumBytesAsUTF8() >= 8192)
        {
            result.error = "Darius style prompts are too long";
            return result;
        }

        juce::StringPairArray responseHeaders;
        const auto options = juce::URL::InputStreamOptions(juce::URL::ParameterHandling::inAddress)
            .withHttpRequestCmd("POST")
            .withConnectionTimeoutMs(180000)
            .withNumRedirectsToFollow(0)
            .withExtraHeaders("Content-Type: audio/wav\r\n" + header)
            .withStatusCode(&result.status)
            .withResponseHeaders(&responseHeaders);
        auto stream = ServiceRequests::open(endpoint.withPOSTData(input), options);
        if (result.status == 503)
            result.error = "Darius is busy";
        else if (result.status == 0)
            result.error = "Darius could not connect";
        else if (result.status != 200)
            result.error = "Darius render failed (HTTP " + juce::String(result.status) + ")";
        else if (stream == nullptr || !responseHeaders["Content-Type"].startsWithIgnoreCase("audio/wav"))
            result.error = "Darius returned an invalid WAV response";
        else
        {
            stream->readIntoMemoryBlock(result.wav, maxOutputBytes + 1);
            const auto expected = responseHeaders["Content-Length"].getLargeIntValue();
            if (result.wav.getSize() > maxOutputBytes || result.wav.getSize() <= 44
                || (expected > 0 && result.wav.getSize() != static_cast<size_t>(expected)))
                result.error = "Darius returned an incomplete or oversized WAV";
            result.primedFrames = responseHeaders["X-MRT-Primed-Frames"].getIntValue();
        }
        return result;
    }
}
