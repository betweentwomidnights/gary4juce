// SPDX-License-Identifier: AGPL-3.0-only
#pragma once

#include "../../Utils/ServiceRequests.h"
#include "../../Yuey/YueyMidiScore.h"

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
        int truncatedSeconds = 0; // >0 when only the first this-many seconds were accompanied
    };

    // Why a request to the local darius failed, or empty.
    inline juce::String problemWith(int status, juce::InputStream* reply, const char* work)
    {
        if (status == 503) return "darius is busy";
        if (status == 0) return "darius could not connect";
        if (status == 400 && reply != nullptr) return "darius: " + reply->readEntireStreamAsString().trim();
        if (status != 200) return "darius " + juce::String(work) + " failed (HTTP " + juce::String(status) + ")";
        return {};
    }

    // POSTs `body` and reads the WAV that comes back when the render is done.
    inline Result postForWav(const juce::URL& endpoint, const juce::MemoryBlock& body, const juce::String& headers)
    {
        Result result;
        constexpr auto maxOutputBytes = 600 * 48000 * 4 + 44;

        juce::StringPairArray responseHeaders;
        const auto options = juce::URL::InputStreamOptions(juce::URL::ParameterHandling::inAddress)
            .withHttpRequestCmd("POST")
            .withConnectionTimeoutMs(180000)
            .withNumRedirectsToFollow(0)
            .withExtraHeaders(headers)
            .withStatusCode(&result.status)
            .withResponseHeaders(&responseHeaders);
        auto stream = ServiceRequests::open(endpoint.withPOSTData(body), options);
        result.error = problemWith(result.status, stream.get(), "render");
        if (result.error.isNotEmpty())
            return result;
        if (stream == nullptr || !responseHeaders["Content-Type"].startsWithIgnoreCase("audio/wav"))
            result.error = "darius returned an invalid WAV response";
        else
        {
            stream->readIntoMemoryBlock(result.wav, maxOutputBytes + 1);
            const auto expected = responseHeaders["Content-Length"].getLargeIntValue();
            if (result.wav.getSize() > maxOutputBytes || result.wav.getSize() <= 44
                || (expected > 0 && result.wav.getSize() != static_cast<size_t>(expected)))
                result.error = "darius returned an incomplete or oversized WAV";
            result.primedFrames = responseHeaders["X-MRT-Primed-Frames"].getIntValue();
            result.truncatedSeconds = responseHeaders["X-MRT-Truncated-Seconds"].getIntValue();
        }
        return result;
    }

    inline Result render(const juce::URL& endpoint, const juce::File& source, const juce::var& request)
    {
        Result result;
        constexpr auto maxInputBytes = 256 * 1024 * 1024;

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
            result.error = "darius style prompts are too long";
            return result;
        }

        return postForWav(endpoint, input, "Content-Type: audio/wav\r\n" + header);
    }

    // ---- MRT2 --------------------------------------------------------------------------
    // POST /generate plays MRT2 from notes in beats and styles.

    // darius counts whole beats to a bar. Quarter notes are what a pulse should follow, so they
    // are the beat wherever a bar holds a whole number of them, 6/8 included.
    struct Meter
    {
        double bpm = 0.0;
        int beatsPerBar = 4;
        double beatsPerQuarter = 1.0;
        bool known() const { return bpm > 0.0; }
    };

    // From a host's tempo in quarter notes, its tempo in the meter's own beats, and the meter's numerator.
    inline Meter meterFor(double quarterBpm, double beatBpm, int numerator)
    {
        if (quarterBpm <= 0.0 || beatBpm <= 0.0 || numerator < 1 || numerator > 32)
            return {};
        const double beatsPerQuarter = beatBpm / quarterBpm;
        const double quarters = numerator / beatsPerQuarter;
        const int whole = juce::roundToInt(quarters);
        if (whole >= 1 && std::abs(quarters - whole) < 1.0e-6)
            return { quarterBpm, whole, 1.0 };
        return { beatBpm, numerator, beatsPerQuarter };
    }

    // How many bars a clip fills, as long as it was exported and at least one.
    inline int barsFor(const yueymidi::Clip& clip, const Meter& meter)
    {
        const double beats = static_cast<double>(clip.endTick) / clip.ppq * meter.beatsPerQuarter;
        return juce::jmax(1, static_cast<int>(std::ceil(beats / meter.beatsPerBar - 1.0e-6)));
    }

    inline void addNotes(juce::Array<juce::var>& notes, const yueymidi::Clip& clip, const Meter& meter)
    {
        const double beats = meter.beatsPerQuarter / clip.ppq;
        for (const auto& note : clip.notes)
        {
            auto entry = std::make_unique<juce::DynamicObject>();
            entry->setProperty("beat", static_cast<double>(note.onset) * beats);
            entry->setProperty("beats", static_cast<double>(note.duration) * beats);
            entry->setProperty("pitch", note.pitch);
            notes.add(juce::var(entry.release()));
        }
    }

    inline Result generate(const juce::URL& endpoint, const juce::var& request)
    {
        const auto body = juce::JSON::toString(request, true);
        return postForWav(endpoint, juce::MemoryBlock(body.toRawUTF8(), body.getNumBytesAsUTF8()),
                          "Content-Type: application/json");
    }

    // ---- the remote backend ----------------------------------------------------------
    // The hosted darius takes the same settings, but a render waits its turn on a
    // shared GPU and can outlast a proxy's request limit, so it is a job: submit,
    // poll, then download the result.

    inline juce::var getJson(const juce::URL& url, int timeoutMs, int& status)
    {
        status = 0;
        const auto options = juce::URL::InputStreamOptions(juce::URL::ParameterHandling::inAddress)
            .withConnectionTimeoutMs(timeoutMs)
            .withStatusCode(&status);
        const auto stream = ServiceRequests::open(url, options);
        return stream != nullptr ? juce::JSON::parse(stream->readEntireStreamAsString()) : juce::var();
    }

    // At most maxSeconds of the source at 16 bits, as WAV or as FLAC (WAV without FLAC support),
    // so an upload stays a few tens of megabytes whatever the source's format.
    inline bool encodeUpload(const juce::File& source, int maxSeconds, juce::MemoryBlock& out, bool& trimmed, bool asWav = false)
    {
        juce::AudioFormatManager formats;
        formats.registerBasicFormats();
        std::unique_ptr<juce::AudioFormatReader> reader(formats.createReaderFor(source));
        if (reader == nullptr || reader->lengthInSamples <= 0 || reader->sampleRate <= 0.0
            || reader->numChannels == 0 || reader->numChannels > 2)
            return false;
        const auto limit = static_cast<juce::int64>(maxSeconds * reader->sampleRate);
        const auto frames = juce::jmin(reader->lengthInSamples, limit);
        trimmed = frames < reader->lengthInSamples;

        auto stream = std::make_unique<juce::MemoryOutputStream>(out, false);
        juce::WavAudioFormat wav;
        juce::AudioFormat* format = &wav;
       #if JUCE_USE_FLAC
        juce::FlacAudioFormat flac;
        if (!asWav) format = &flac;
       #else
        juce::ignoreUnused(asWav);
       #endif
        std::unique_ptr<juce::AudioFormatWriter> writer(format->createWriterFor(
            stream.get(), reader->sampleRate, reader->numChannels, 16, {}, 0));
        if (writer == nullptr)
            return false;
        stream.release(); // the writer owns it now, and flushes it into `out` when it goes
        const bool written = writer->writeFromAudioReader(*reader, 0, frames);
        writer.reset();
        return written && out.getSize() > 0;
    }

    // ---- MRT2 from audio ----------------------------------------------------------------
    // POST /transcribe writes out the melody and chords of a recording, in beats of `bpm`. It needs
    // the audio tools that gary4local adds to darius.

    struct Heard
    {
        juce::var notes; // "melody", "chords", "seconds", and "trimmedTo" if the source was longer
        juce::String error;
        int status = 0;
    };

    inline Heard transcribe(const juce::URL& endpoint, const juce::File& source, double bpm, int maxSeconds)
    {
        Heard heard;
        juce::MemoryBlock wav;
        bool trimmed = false;
        if (!encodeUpload(source, maxSeconds, wav, trimmed, true))
        {
            heard.error = "could not read the source audio";
            return heard;
        }
        auto request = std::make_unique<juce::DynamicObject>();
        request->setProperty("bpm", bpm);
        request->setProperty("audio_data", juce::Base64::toBase64(wav.getData(), wav.getSize()));
        wav.reset();
        const auto body = juce::JSON::toString(juce::var(request.release()), true);
        const auto options = juce::URL::InputStreamOptions(juce::URL::ParameterHandling::inAddress)
            .withHttpRequestCmd("POST")
            .withConnectionTimeoutMs(180000)
            .withNumRedirectsToFollow(0)
            .withExtraHeaders("Content-Type: application/json")
            .withStatusCode(&heard.status);
        const auto stream = ServiceRequests::open(endpoint.withPOSTData(body), options);
        heard.error = problemWith(heard.status, stream.get(), "transcription");
        if (heard.error.isNotEmpty())
            return heard;
        heard.notes = stream != nullptr ? juce::JSON::parse(stream->readEntireStreamAsString()) : juce::var();
        if (!heard.notes["melody"].isArray() || !heard.notes["chords"].isArray() || static_cast<double>(heard.notes["seconds"]) <= 0.0)
            heard.error = "darius returned an invalid transcription";
        else if (trimmed)
            heard.notes.getDynamicObject()->setProperty("trimmedTo", maxSeconds);
        return heard;
    }

    // `request` with the parts of `notes` it asks for, as long as the audio they came from.
    // Without any it is void, since MRT2 would make something up.
    inline juce::var addHeard(const juce::var& request, const juce::var& notes)
    {
        const auto parts = request["parts"].toString();
        juce::Array<juce::var> wanted;
        for (const auto* part : { "melody", "chords" })
            if (parts == "both" || parts == part)
                if (const auto* list = notes[part].getArray())
                    wanted.addArray(*list);
        if (wanted.isEmpty())
            return {};
        auto complete = std::make_unique<juce::DynamicObject>();
        if (const auto* asked = request.getDynamicObject())
            for (const auto& property : asked->getProperties())
                complete->setProperty(property.name, property.value);
        complete->setProperty("notes", wanted);
        complete->setProperty("seconds", notes["seconds"]);
        return juce::var(complete.release());
    }

    // `report(percent, status)`: percent is -1 while queued; status is a line for the
    // status bar, empty while rendering. `abandoned()` is polled; when it turns true the
    // job is cancelled on the backend.
    inline Result renderRemote(const juce::String& base, const juce::File& source, const juce::var& request,
                               const std::function<void(int, const juce::String&)>& report,
                               const std::function<bool()>& abandoned)
    {
        Result result;
        int status = 0;

        const auto health = getJson(juce::URL(base + "/health"), 15000, status);
        if (status != 200)
        {
            result.status = status;
            result.error = status == 0 ? "could not reach the remote darius" : "the remote darius is offline";
            return result;
        }
        const int maxSeconds = juce::jlimit(1, 600, static_cast<int>(health.getProperty("max_seconds", 120)));

        juce::MemoryBlock upload;
        bool trimmed = false;
        if (!encodeUpload(source, maxSeconds, upload, trimmed))
        {
            result.error = "could not read the source audio";
            return result;
        }

        auto payload = std::make_unique<juce::DynamicObject>();
        if (auto* settings = request.getDynamicObject())
            for (const auto& property : settings->getProperties())
                payload->setProperty(property.name, property.value);
        payload->setProperty("audio_data", juce::Base64::toBase64(upload.getData(), upload.getSize()));
        payload->setProperty("audio_format", "flac");
        payload->setProperty("result_delivery", "url");
        const auto body = juce::JSON::toString(juce::var(payload.release()), true);
        upload.reset();

        report(-1, "uploading to darius...");
        juce::String sessionId;
        {
            const auto options = juce::URL::InputStreamOptions(juce::URL::ParameterHandling::inAddress)
                .withHttpRequestCmd("POST")
                .withConnectionTimeoutMs(180000)
                .withExtraHeaders("Content-Type: application/json")
                .withStatusCode(&status);
            const auto stream = ServiceRequests::open(juce::URL(base + "/render").withPOSTData(body), options);
            const auto reply = stream != nullptr ? juce::JSON::parse(stream->readEntireStreamAsString()) : juce::var();
            result.status = status;
            sessionId = reply.getProperty("session_id", {}).toString();
            if (status != 200 || sessionId.isEmpty())
            {
                const auto error = reply.getProperty("error", {}).toString();
                result.error = error.isNotEmpty() ? "darius: " + error
                             : status == 0 ? "could not reach the remote darius"
                             : "darius refused the render (HTTP " + juce::String(status) + ")";
                return result;
            }
        }

        const auto cancel = [&]
        {
            const auto options = juce::URL::InputStreamOptions(juce::URL::ParameterHandling::inAddress)
                .withHttpRequestCmd("POST").withConnectionTimeoutMs(5000);
            ServiceRequests::open(juce::URL(base + "/cancel/" + sessionId).withPOSTData(juce::MemoryBlock()), options);
        };

        // A render can wait in the queue behind others and take minutes itself.
        const auto deadline = juce::Time::getMillisecondCounterHiRes() + 60.0 * 60.0 * 1000.0;
        int failures = 0;
        for (;;)
        {
            for (int i = 0; i < 20; ++i)
            {
                if (abandoned()) { cancel(); result.error = "cancelled"; return result; }
                juce::Thread::sleep(50);
            }
            if (juce::Time::getMillisecondCounterHiRes() > deadline)
            {
                cancel();
                result.error = "the remote darius took too long";
                return result;
            }

            const auto poll = getJson(juce::URL(base + "/poll_status/" + sessionId), 15000, status);
            if (status == 404)
            {
                result.error = "the remote darius lost this render - try again";
                return result;
            }
            if (status != 200)
            {
                // A dropped poll is not a failed render: the job keeps running.
                if (++failures > 60) { result.error = "lost the connection to the remote darius"; return result; }
                continue;
            }
            failures = 0;

            const auto state = poll.getProperty("status", {}).toString();
            if (state == "failed" || state == "cancelled")
            {
                const auto error = poll.getProperty("error", {}).toString();
                result.error = error.isNotEmpty() ? "darius: " + error : "the remote darius could not render this";
                return result;
            }
            if (state == "queued")
            {
                const auto queue = poll.getProperty("queue_status", {});
                const int position = queue.getProperty("position", 0);
                const int wait = queue.getProperty("estimated_seconds", 0);
                report(-1, position > 0
                    ? "busy rn - queued - position # " + juce::String(position) + " - wait ~"
                        + (wait < 60 ? juce::String(wait) + "s" : juce::String(wait / 60) + "m")
                    : juce::String("queued - starting soon..."));
                continue;
            }
            if (state == "processing")
            {
                const auto phase = poll.getProperty("phase", {}).toString();
                report(static_cast<int>(poll.getProperty("progress", 0)),
                       phase == "loading" ? juce::String("loading darius...") : juce::String());
                continue;
            }
            if (state != "completed")
                continue;

            const auto done = poll.getProperty("result", {});
            result.primedFrames = done.getProperty("primed_frames", 0);
            result.truncatedSeconds = trimmed ? maxSeconds : static_cast<int>(done.getProperty("truncated_seconds", 0));
            break;
        }

        // The result stays on the backend for a while, so a dropped download is retried.
        constexpr auto maxOutputBytes = 600 * 48000 * 4 + 44;
        for (int attempt = 0; attempt < 3 && result.wav.isEmpty(); ++attempt)
        {
            const auto options = juce::URL::InputStreamOptions(juce::URL::ParameterHandling::inAddress)
                .withConnectionTimeoutMs(60000)
                .withStatusCode(&status);
            juce::StringPairArray headers;
            const auto stream = ServiceRequests::open(juce::URL(base + "/result/" + sessionId),
                                                      options.withResponseHeaders(&headers));
            if (stream == nullptr || status != 200)
                continue;
            juce::MemoryBlock data;
            stream->readIntoMemoryBlock(data, maxOutputBytes + 1);
            const auto expected = headers["Content-Length"].getLargeIntValue();
            if (data.getSize() > 4 && data.getSize() <= maxOutputBytes
                && (expected <= 0 || data.getSize() == static_cast<size_t>(expected)))
                result.wav = std::move(data);
        }
        result.status = status;
        if (result.wav.isEmpty())
            result.error = "could not download the darius result";
        return result;
    }
}
