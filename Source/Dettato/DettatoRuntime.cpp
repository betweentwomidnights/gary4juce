// SPDX-FileCopyrightText: 2025-2026 Kevin Griffing
// SPDX-License-Identifier: AGPL-3.0-only

#include "DettatoRuntime.h"
#include "libdettato_v1.h"

#include <algorithm>
#include <cmath>
#include <limits>

namespace dettato
{
    namespace
    {
        constexpr size_t kKeptResults = 16;
        // The drum model hears up to 20 kHz, and refuses a recording that cannot hold that.
        constexpr double kLowestDrumRate = 40000.0;
        constexpr double kResampledRate = 44100.0;

        const dettato_api_v1* loadApi(const juce::File& library, juce::String& error)
        {
            using GetApi = const dettato_api_v1* (DETTATO_CALL*)(uint32_t);
            const auto getApi = reinterpret_cast<GetApi>(native_runtime::loadFunction(library, "dettato_get_api", error));
            if (error.isNotEmpty())
                return nullptr;
            const dettato_api_v1* api = getApi != nullptr ? getApi(DETTATO_ABI_VERSION_1) : nullptr;
            if (api == nullptr || api->size < DETTATO_API_V1_MIN_SIZE)
                error = library.getFileName() + " does not provide the dettato C ABI v1";
            return error.isEmpty() ? api : nullptr;
        }

        // The loudest tenth of a second, as RMS. dettato brings any recording up to one level before it
        // listens, so the traces a separator leaves in the stem of an instrument that is not there
        // would come back as hundreds of notes.
        constexpr double kSilenceDb = -45.0;

        double loudestDb(const std::vector<float>& audio, double sampleRate)
        {
            const size_t window = (size_t) juce::jmax(1.0, sampleRate / 10.0);
            double loudest = 0.0;
            for (size_t start = 0; start < audio.size(); start += window)
            {
                double sum = 0.0;
                const size_t end = juce::jmin(audio.size(), start + window);
                for (size_t i = start; i < end; ++i)
                    sum += (double) audio[i] * audio[i];
                loudest = juce::jmax(loudest, sum / (double) window);
            }
            return 10.0 * std::log10(loudest + 1e-20);
        }

        // gary's own outputs can be 32 kHz. There is nothing above 16 kHz to bring back, but at this
        // rate the drum model runs, and hears the hits.
        std::vector<float> resample(const std::vector<float>& in, double from, double to)
        {
            juce::WindowedSincInterpolator interpolator;
            const double ratio = from / to;
            const int latency = juce::roundToInt(juce::WindowedSincInterpolator::getBaseLatency() / ratio);
            const int wanted = (int) ((double) in.size() / ratio);
            std::vector<float> padded(in);
            padded.resize(in.size() + 512, 0.0f);
            std::vector<float> out((size_t) (wanted + latency));
            interpolator.process(ratio, padded.data(), out.data(), (int) out.size(), (int) padded.size(), 0);
            out.erase(out.begin(), out.begin() + latency);
            return out;
        }
    }

    const native_runtime::RuntimeRelease& pinnedRuntime()
    {
        // Our fork, https://github.com/betweentwomidnights/dettato.cpp, packaged as stems.cpp is.
        // A new release means a new tag, file names, hashes and sizes here together.
        // Hashes and sizes from the published release's SHA256SUMS files. Without a package for a
        // platform the feature stays hidden there.
        static const native_runtime::RuntimeRelease release = []
        {
            native_runtime::RuntimeRelease r;
            r.tag = "v0.1.0";
            r.downloadBaseUrl = "https://github.com/betweentwomidnights/dettato.cpp/releases/download/v0.1.0/";
#if JUCE_WINDOWS
            r.packages = {
                { "dettato-v0.1.0-windows-x64-core.zip",
                  "d1c6f0223f39a5299a309c40cbe2e46683d850d55585b16f53228f5f98d40d58", 4860709 },
                { "dettato-v0.1.0-windows-x64-vulkan.zip",
                  "598b4901454c1401c8978b20144db0f0a46374f2ec0d2e259ea9148f1ff7bbf9", 12421185 },
            };
#elif JUCE_MAC
            // One universal zip, signed and notarized: Metal on Apple Silicon, the CPU on Intel.
            r.packages = {
                { "dettato-v0.1.0-macos-universal.zip",
                  "2deb3cbc0965af7e48cc16aaa1f46980500f0b13a6e35a18497bb8c7559a17e6", 7407731 },
            };
#elif JUCE_LINUX && defined(__aarch64__)
            // Ubuntu 24.04 builds, like stems.cpp's.
            r.packages = {
                { "dettato-v0.1.0-linux-arm64-core.zip",
                  "2b651d2d274e0e7d3552ac2f8c1e27b059d6fc025d09a57287f94e04886d5004", 5747227 },
                { "dettato-v0.1.0-linux-arm64-vulkan.zip",
                  "7810bdae411ec7a70cf432f669daac03d5f9b83ae489ba740b6b96a4b359d8c9", 10012351 },
            };
#elif JUCE_LINUX && defined(__x86_64__)
            r.packages = {
                { "dettato-v0.1.0-linux-x64-core.zip",
                  "955961f3c32b5cf9e91a3a5bdbe9fc3344f2e6450915d65d887821a4416bdcd7", 10221381 },
                { "dettato-v0.1.0-linux-x64-vulkan.zip",
                  "c68ed7d0b5185872031a221c8fa05f6fb53db33836754bce00f3383ed5ef3ca5", 10056344 },
            };
#endif
            return r;
        }();
        return release;
    }

    const native_runtime::PackageFile& modelFile()
    {
        static const native_runtime::PackageFile file {
            "dettato-f16.gguf", "73f08bfcad22c401c1e584229f2b49cb8097a9b539cc81fd29dca573d7585480", 73685536 };
        return file;
    }

    static juce::String modelUrl()
    {
        return "https://huggingface.co/kobimusic/dettato-gguf/resolve/73f622a5173c8c9112d7cf2081a0402d73746fc7/"
            + modelFile().fileName;
    }

    Listen listenForStem(const juce::String& model, const juce::String& stem)
    {
        if (stem == "drums" || model.contains("drumsep"))
            return Listen::Drums;
        if (stem == "bass")
            return Listen::BassLine;
        if (stem == "vocals" || stem == "guitar" || stem == "piano")
            return Listen::OneInstrument;
        if (stem == "other")
            return Listen::Pitched;
        return Listen::Everything;   // an instrumental, or a cleaned-up mix
    }

    struct DettatoService::Engine
    {
        juce::File library;
        const dettato_api_v1* api = nullptr;
    };

    struct DettatoService::CallbackBridge
    {
        static int32_t DETTATO_CALL shouldCancel(void* user)
        {
            return static_cast<DettatoService*>(user)->cancelled() ? 1 : 0;
        }

        static void DETTATO_CALL onProgress(void* user, const dettato_progress_v1* progress)
        {
            if (progress != nullptr && progress->size >= DETTATO_PROGRESS_V1_MIN_SIZE)
                static_cast<DettatoService*>(user)->setProgress((double) progress->fraction, {});
        }
    };

    DettatoService::DettatoService(juce::File garyDataDirectory) : dataDirectory(std::move(garyDataDirectory))
    {
        installation().deletePendingRemovals();
    }

    DettatoService::~DettatoService() = default;

    void DettatoService::setDataDirectory(juce::File garyDataDirectory)
    {
        std::lock_guard<std::mutex> lock(mutex);
        dataDirectory = std::move(garyDataDirectory);
    }

    juce::File DettatoService::getDirectory() const
    {
        std::lock_guard<std::mutex> lock(mutex);
        return dataDirectory.getChildFile("dettato");
    }

    native_runtime::Installation DettatoService::installation() const
    {
        return { getDirectory(), pinnedRuntime(), "dettato" };
    }

    juce::File DettatoService::modelPath() const
    {
        return getDirectory().getChildFile("models").getChildFile(modelFile().fileName);
    }

    bool DettatoService::isAvailableForPlatform() const { return !pinnedRuntime().packages.empty(); }

    bool DettatoService::isModelInstalled() const { return modelPath().getSize() == modelFile().sizeBytes; }

    bool DettatoService::isInstalled() const { return installation().isInstalled() && isModelInstalled(); }

    juce::String DettatoService::installedOlderRuntimeTag() const { return installation().olderTag(); }

    juce::int64 DettatoService::downloadBytes() const
    {
        juce::int64 bytes = isModelInstalled() ? 0 : modelFile().sizeBytes;
        if (!installation().isInstalled())
            for (const auto& package : pinnedRuntime().packages)
                bytes += package.sizeBytes;
        return bytes;
    }

    bool DettatoService::hasPendingRemoval() const { return installation().hasPendingRemoval(); }

    juce::File DettatoService::packageOverrideDirectory() const
    {
        const auto value = juce::SystemStats::getEnvironmentVariable("GARY4JUCE_DETTATO_PACKAGE_DIR", {});
        return value.isNotEmpty() ? juce::File(value) : juce::File();
    }

    void DettatoService::remove()
    {
        installation().remove();
        modelPath().deleteFile();
        modelPath().getSiblingFile(modelFile().fileName + ".part").deleteFile();
    }

    // --- jobs ------------------------------------------------------------------------------------

    bool DettatoService::beginJob(JobKind kind, const juce::String& key, const juce::String& status)
    {
        std::lock_guard<std::mutex> lock(mutex);
        if (job.running)
            return false;
        job = Job();
        job.kind = kind;
        job.key = key;
        job.running = true;
        job.status = status;
        cancelRequested.store(false);
        return true;
    }

    void DettatoService::finishJob(bool succeeded, const juce::String& message)
    {
        std::lock_guard<std::mutex> lock(mutex);
        job.running = false;
        job.succeeded = succeeded;
        (succeeded ? job.status : job.error) = message;
    }

    void DettatoService::setProgress(double progress, const juce::String& status)
    {
        std::lock_guard<std::mutex> lock(mutex);
        job.progress = progress;
        if (status.isNotEmpty())
            job.status = status;
    }

    native_runtime::Progress DettatoService::jobProgress()
    {
        return { [this](double progress, const juce::String& status) { setProgress(progress, status); },
                 [this] { return cancelled(); } };
    }

    DettatoService::Job DettatoService::getJob() const
    {
        std::lock_guard<std::mutex> lock(mutex);
        return job;
    }

    void DettatoService::cancelJob() { cancelRequested.store(true); }

    bool DettatoService::startInstall()
    {
        if (!isAvailableForPlatform() || !beginJob(JobKind::Install, {}, "starting"))
            return false;
        juce::Thread::launch([self = shared_from_this()] { self->runInstall(); });
        return true;
    }

    bool DettatoService::startTest(bool useGpu)
    {
        if (!beginJob(JobKind::Test, {}, "loading"))
            return false;
        juce::Thread::launch([self = shared_from_this(), useGpu] { self->runTest(useGpu); });
        return true;
    }

    bool DettatoService::startTranscription(const juce::File& audio, Listen listen, const juce::String& instrument,
                                            bool useGpu)
    {
        const auto key = keyFor(audio, listen);
        if (!beginJob(JobKind::Transcribe, key, "loading"))
            return false;
        juce::Thread::launch([self = shared_from_this(), audio, listen, instrument, useGpu, key]
        {
            try
            {
                self->runTranscription(audio, listen, instrument, useGpu, key);
            }
            catch (const std::bad_alloc&)
            {
                self->finishJob(false, "not enough memory to transcribe this audio");
            }
            catch (const std::exception& error)
            {
                self->finishJob(false, juce::String(error.what()));
            }
        });
        return true;
    }

    juce::String DettatoService::keyFor(const juce::File& audio, Listen listen)
    {
        return audio.getFullPathName() + "|" + juce::String(audio.getSize()) + "|"
            + juce::String(audio.getLastModificationTime().toMilliseconds()) + "|" + juce::String((int) listen);
    }

    std::shared_ptr<const Transcription> DettatoService::find(const juce::String& key) const
    {
        std::lock_guard<std::mutex> lock(mutex);
        for (const auto& [name, result] : results)
            if (name == key)
                return result;
        return nullptr;
    }

    void DettatoService::runInstall()
    {
        const auto overrideDir = packageOverrideDirectory();
        const auto progress = jobProgress();
        juce::String error;
        const auto total = (double) juce::jmax<juce::int64>(1, downloadBytes());
        double done = 0.0;
        if (!installation().isInstalled())
        {
            done = isModelInstalled() ? 1.0 : (total - (double) modelFile().sizeBytes) / total;
            if (!installation().install(overrideDir, done, progress, error))
                return finishJob(false, error);
        }
        if (!isModelInstalled()
            && !native_runtime::download(modelUrl(), modelFile(), overrideDir.isDirectory()
                                             ? overrideDir.getChildFile(modelFile().fileName) : juce::File(),
                                         modelPath(), "downloading the model", done, 1.0 - done, progress, error))
            return finishJob(false, error);
        finishJob(true, "dettato " + pinnedRuntime().tag + " installed"
            + (overrideDir.isDirectory() ? " from " + overrideDir.getFullPathName() : juce::String()));
    }

    void DettatoService::runTest(bool useGpu)
    {
        // Four plucked notes, C4 E4 G4 C5.
        constexpr double rate = 44100.0;
        constexpr int pitches[] = { 60, 64, 67, 72 };
        std::vector<float> audio((size_t) (5.0 * rate));
        for (int n = 0; n < 4; ++n)
            for (size_t i = 0; i < (size_t) (0.9 * rate); ++i)
            {
                const double t = (double) i / rate;
                const double w = juce::MathConstants<double>::twoPi * juce::MidiMessage::getMidiNoteInHertz(pitches[n]) * t;
                double value = 0.0;
                for (int h = 1; h <= 6; ++h)
                    value += std::sin(h * w) / (h * h) * std::exp(-t * 2.0 * h);
                audio[(size_t) ((0.4 + n) * rate) + i] += (float) (0.4 * value * juce::jmin(1.0, t * 400.0));
            }

        const auto start = juce::Time::getMillisecondCounterHiRes();
        juce::String error;
        const auto result = transcribe(audio, rate, Listen::Pitched, {}, useGpu, error);
        if (result == nullptr)
            return finishJob(false, error);
        int heard = 0;
        for (int pitch : pitches)
            for (const auto& part : result->parts)
                if (std::any_of(part.notes.begin(), part.notes.end(), [pitch](const auto& n) { return n.pitch == pitch; }))
                {
                    ++heard;
                    break;
                }
        if (heard < 4)
            return finishJob(false, "dettato heard " + juce::String(heard) + " of 4 test notes on " + result->device);
        finishJob(true, "works on " + result->device + ", in "
            + juce::String((juce::Time::getMillisecondCounterHiRes() - start) / 1000.0, 1) + " s");
    }

    void DettatoService::runTranscription(const juce::File& audio, Listen listen, const juce::String& instrument,
                                          bool useGpu, const juce::String& key)
    {
        std::vector<float> mono;
        double sampleRate = 0.0;
        juce::String error;
        if (!readMono(audio, mono, sampleRate, error))
            return finishJob(false, error);
        std::shared_ptr<Transcription> result;
        if (loudestDb(mono, sampleRate) < kSilenceDb)
        {
            result = std::make_shared<Transcription>();
            result->seconds = (double) mono.size() / sampleRate;
            result->nearlySilent = true;
        }
        else
            result = transcribe(mono, sampleRate, listen, instrument, useGpu, error);
        if (result == nullptr)
            return finishJob(false, error);
        {
            std::lock_guard<std::mutex> lock(mutex);
            results.remove_if([&key](const auto& entry) { return entry.first == key; });
            results.emplace_front(key, result);
            if (results.size() > kKeptResults)
                results.pop_back();
        }
        finishJob(true, "done");
    }

    bool DettatoService::readMono(const juce::File& audio, std::vector<float>& mono, double& sampleRate,
                                  juce::String& error)
    {
        juce::AudioFormatManager formats;
        formats.registerBasicFormats();
        std::unique_ptr<juce::AudioFormatReader> reader(formats.createReaderFor(audio));
        if (reader == nullptr || reader->lengthInSamples <= 0 || reader->numChannels == 0 || reader->numChannels > 2
            || reader->sampleRate <= 0.0 || reader->lengthInSamples > std::numeric_limits<int>::max() / 4)
        {
            error = "could not read " + audio.getFileName();
            return false;
        }
        const int length = (int) reader->lengthInSamples, channels = (int) reader->numChannels;
        sampleRate = reader->sampleRate;
        mono.resize((size_t) length);
        constexpr int blockSize = 16384;
        juce::AudioBuffer<float> block(channels, blockSize);
        for (int offset = 0; offset < length; offset += blockSize)
        {
            const int count = juce::jmin(blockSize, length - offset);
            if (cancelled() || !reader->read(&block, 0, count, offset, true, true))
            {
                error = cancelled() ? juce::String("cancelled") : "could not decode " + audio.getFileName();
                return false;
            }
            for (int c = 0; c < channels; ++c)
                juce::FloatVectorOperations::addWithMultiply(mono.data() + offset, block.getReadPointer(c),
                                                             1.0f / (float) channels, count);
        }
        return true;
    }

    std::shared_ptr<Transcription> DettatoService::transcribe(const std::vector<float>& mono, double sampleRate,
                                                              Listen listen, const juce::String& instrument, bool useGpu,
                                                              juce::String& error)
    {
        if (!isInstalled())
        {
            error = "install dettato in settings first";
            return nullptr;
        }
        if (!ensureEngine(error))
            return nullptr;
        const auto* api = engine->api;

        dettato_error_v1 err {};
        err.size = sizeof err;
        api->error_init(&err);
        dettato_context_config_v1 config {};
        config.size = sizeof config;
        api->context_config_init(&config);
        const auto path = modelPath().getFullPathName();
        config.model_path = path.toRawUTF8();
        config.device = useGpu ? nullptr : "cpu";

        dettato_context* created = nullptr;
        if (api->context_create(&config, &created, &err) != DETTATO_STATUS_OK_V1)
        {
            error = juce::String::fromUTF8(err.message);
            return nullptr;
        }
        const std::unique_ptr<dettato_context, decltype(api->context_destroy)> context(created, api->context_destroy);

        auto transcription = std::make_shared<Transcription>();
        dettato_context_info_v1 info {};
        info.size = sizeof info;
        api->context_info_init(&info);
        if (api->context_info(context.get(), &info, &err) == DETTATO_STATUS_OK_V1)
            transcription->device = info.device_type == DETTATO_DEVICE_CPU_V1
                ? juce::String("the CPU") : juce::String::fromUTF8(info.device_name);

        const bool drums = listen == Listen::Everything || listen == Listen::Drums;
        std::vector<float> resampled;
        if (drums && sampleRate < kLowestDrumRate)
        {
            resampled = resample(mono, sampleRate, kResampledRate);
            sampleRate = kResampledRate;
        }
        const auto& samples = resampled.empty() ? mono : resampled;

        dettato_request_v1 request {};
        request.size = sizeof request;
        api->request_init(&request);
        request.pitched = listen != Listen::Drums;
        request.drums = drums;
        request.bass_line = listen == Listen::BassLine;
        request.samples = samples.data();
        request.n_samples = samples.size();
        request.sample_rate = sampleRate;
        request.on_progress = CallbackBridge::onProgress;
        request.should_cancel = CallbackBridge::shouldCancel;
        request.callback_user = this;

        dettato_result_v1 result {};
        result.size = sizeof result;
        api->result_init(&result);
        const auto freeResult = [api](dettato_result_v1* r) { api->result_free(r); };
        const std::unique_ptr<dettato_result_v1, decltype(freeResult)> resultOwner(&result, freeResult);

        setProgress(0.0, "listening");
        const auto status = api->transcribe(context.get(), &request, &result, &err);
        if (status != DETTATO_STATUS_OK_V1)
        {
            error = status == DETTATO_STATUS_CANCELLED_V1 ? juce::String("cancelled") : juce::String::fromUTF8(err.message);
            return nullptr;
        }

        transcription->seconds = (double) samples.size() / sampleRate;
        const bool onePart = listen == Listen::OneInstrument;
        transcription->parts.resize(onePart ? 1 : result.n_tracks);
        if (onePart)
            transcription->parts[0].name = instrument;
        else
            for (uint32_t t = 0; t < result.n_tracks; ++t)
            {
                transcription->parts[t].name = juce::String::fromUTF8(result.tracks[t].name);
                transcription->parts[t].isDrum = result.tracks[t].is_drum != 0;
            }
        for (uint64_t i = 0; i < result.n_notes; ++i)
        {
            const auto& note = result.notes[i];
            transcription->parts[onePart ? 0 : (size_t) note.track].notes.push_back(
                { note.onset, note.offset, note.pitch, note.velocity });
        }
        auto& parts = transcription->parts;
        parts.erase(std::remove_if(parts.begin(), parts.end(), [](const auto& part) { return part.notes.empty(); }),
                    parts.end());
        return transcription;
    }

    bool DettatoService::ensureEngine(juce::String& error)
    {
        const auto library = installation().library();
        if (engine != nullptr && engine->library == library)
            return true;
        const auto* api = loadApi(library, error);
        if (api == nullptr)
            return false;
        engine = std::make_unique<Engine>();
        engine->library = library;
        engine->api = api;
        return true;
    }
}
