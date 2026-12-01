// SPDX-FileCopyrightText: 2025-2026 Kevin Griffing
// SPDX-License-Identifier: AGPL-3.0-only

#include "StemsRuntime.h"
#include "libstems_v1.h"

#include <cmath>
#include <map>
#include <limits>

#if JUCE_WINDOWS
 #ifndef WIN32_LEAN_AND_MEAN
  #define WIN32_LEAN_AND_MEAN
 #endif
 #ifndef NOMINMAX
  #define NOMINMAX
 #endif
 #include <windows.h>
#else
 #include <dlfcn.h>
#endif

namespace stems
{
    namespace
    {
        // The C ABI library at the root of an installed runtime.
#if JUCE_WINDOWS
        constexpr auto kLibraryName = "stems.dll";
#elif JUCE_MAC
        constexpr auto kLibraryName = "libstems.dylib";
#else
        constexpr auto kLibraryName = "libstems.so";
#endif
        constexpr auto kInstalledMarker = "installed.json";
        constexpr auto kPendingRemovalFile = "pending-removal.txt";
        constexpr int kDownloadChunkBytes = 1 << 20;

        juce::String huggingFaceUrl(const juce::String& repo, const juce::String& fileName)
        {
            return "https://huggingface.co/thepatch/" + repo + "/resolve/main/" + fileName;
        }

        // "a b  c" lines of a SHA256SUMS file -> file name -> lowercase hash.
        std::map<juce::String, juce::String> readSha256Sums(const juce::File& file)
        {
            std::map<juce::String, juce::String> sums;
            juce::StringArray lines;
            lines.addLines(file.loadFileAsString());
            for (const auto& line : lines)
            {
                const auto trimmed = line.trim();
                const auto space = trimmed.indexOfChar(' ');
                if (space <= 0)
                    continue;
                const auto hash = trimmed.substring(0, space).toLowerCase();
                const auto name = trimmed.substring(space).trim().trimCharactersAtStart("*");
                if (hash.length() == 64 && name.isNotEmpty())
                    sums[name] = hash;
            }
            return sums;
        }
    }

    const RuntimeRelease& pinnedRuntime()
    {
        // core = stems.dll, stems-ggml.dll, stems-ggml-base.dll, the CPU variants; vulkan =
        // stems-ggml-vulkan.dll. Vulkan covers NVIDIA, AMD and Intel GPUs without the CUDA runtime.
        // Hashes and sizes from the published release's SHA256SUMS (and its build attestation).
        // A new stems.cpp release means a new tag, file names, hashes and sizes here together.
        static const RuntimeRelease release = []
        {
            RuntimeRelease r;
#if JUCE_WINDOWS
            r.tag = "v0.1.9";
            r.downloadBaseUrl = "https://github.com/betweentwomidnights/stems.cpp/releases/download/v0.1.9/";
            r.packages = {
                { "stems-v0.1.9-windows-x64-core.zip",
                  "8ff6cd5c6ef53b08a367eef4f6388f40ea13b1b51124d299e89da91013f747f4", 4532625 },
                { "stems-v0.1.9-windows-x64-vulkan.zip",
                  "1812d821c3eb525fbc3b364912098459564201b27b5c175692320a51b19e6713", 12477415 },
            };
#elif JUCE_MAC
            // One universal zip: a signed, notarized libstems.dylib with ggml linked in. Metal on
            // Apple Silicon; the CPU (AVX2) on Intel. The precompiled .metallib files beside the
            // dylib must stay there, which extracting the whole zip does.
            r.tag = "v0.1.9";
            r.downloadBaseUrl = "https://github.com/betweentwomidnights/stems.cpp/releases/download/v0.1.9/";
            r.packages = {
                { "stems-v0.1.9-macos-universal.zip",
                  "61d97ad2147e71f9d1dafa10eb13014915356459508cf70b2b5e1f3c894ff790", 18087441 },
            };
#elif JUCE_LINUX && (defined(__x86_64__) || defined(__aarch64__))
            // Flat core + Vulkan archives, with private ggml libraries beside libstems.so.
            // Ubuntu 24.04 builds: GLIBC >= 2.38 and GLIBCXX >= 3.4.32.
            r.tag = "v0.1.9";
            r.downloadBaseUrl = "https://github.com/betweentwomidnights/stems.cpp/releases/download/v0.1.9/";
 #if defined(__aarch64__)
            r.packages = {
                { "stems-v0.1.9-linux-arm64-core.zip",
                  "e08e66e64cf7cd787b3e70444d8c6bb8ef4dc7d2ec324c55844b5032afd04cef", 5309712 },
                { "stems-v0.1.9-linux-arm64-vulkan.zip",
                  "571ac951abde1ca010900cea5446a4285782bf625078fa74e325b88cc982c3b4", 10463457 },
            };
 #else
            r.packages = {
                { "stems-v0.1.9-linux-x64-core.zip",
                  "48c4309a9a876a9bab4300d5c5827536f115359746988466522941258d254b1b", 9026683 },
                { "stems-v0.1.9-linux-x64-vulkan.zip",
                  "47108b6b70bd2e0c79febc2d446312da23fe84163c278049ffd335d600ba33af", 10482892 },
            };
 #endif
#endif
            return r;
        }();
        return release;
    }

    const std::vector<ModelInfo>& modelCatalog()
    {
        // From the thepatch/*-GGUF repositories. F16 where it was published (each model card has its
        // parity numbers); everything else only as F32. Grouped as the settings list shows them; the
        // stem order is the one each model writes (checked against stems.cpp v0.1.5's output).
        static const std::vector<ModelInfo> catalog = {
            { "htdemucs", ModelGroup::Stems, "drums, bass, other, vocals", "",
              huggingFaceUrl("htdemucs-GGUF", "htdemucs-42M-v1.0-F16.gguf"),
              { "htdemucs-42M-v1.0-F16.gguf",
                "0531c009533f69d292f71263815d447ce23224062fbf6335db19d3577efb87c7", 105072000 } },
            { "htdemucs_6s", ModelGroup::Stems, "drums, bass, other, vocals, guitar, piano", "",
              huggingFaceUrl("htdemucs-GGUF", "htdemucs_6s-27M-v1.0-F16.gguf"),
              { "htdemucs_6s-27M-v1.0-F16.gguf",
                "37f766646feb272ab022d83f054f0d395f7326915b3edd72535adb7c432aba13", 74318816 } },
            { "htdemucs_ft", ModelGroup::Stems, "drums, bass, other, vocals", "best quality, 4x slower",
              huggingFaceUrl("htdemucs-GGUF", "htdemucs_ft-4x42M-v1.0-F16.gguf"),
              { "htdemucs_ft-4x42M-v1.0-F16.gguf",
                "a3eb551fbdcd55f8f01a43984445e1675398b56d7fba3cba84f0b669c3da228a", 420284832 } },
            { "mel_band_roformer_kim", ModelGroup::Vocals, "vocals, instrumental", "",
              huggingFaceUrl("mel-band-roformer-kim-GGUF", "mel_band_roformer_kim-0.2B-v1.0-F16.gguf"),
              { "mel_band_roformer_kim-0.2B-v1.0-F16.gguf",
                "096e097b66367654c9b909979a55cf873a7a4d784f4599d4754ff420492ee139", 456987072 } },
            { "bs_roformer_viperx_317", ModelGroup::Vocals, "vocals, instrumental", "no stated upstream license",
              huggingFaceUrl("bs-roformer-viperx-317-GGUF", "bs_roformer_viperx_317-0.2B-v1.0-F32.gguf"),
              { "bs_roformer_viperx_317-0.2B-v1.0-F32.gguf",
                "57425b20ea63d886bcecf8e59a1374613d4a4bb81373262f9e7463d718c02162", 639074304 } },
            { "mdx_net_kim_vocal_2", ModelGroup::Vocals, "vocals, instrumental", "small and quick; no stated upstream license",
              huggingFaceUrl("mdx-net-kim-vocal-2-GGUF", "mdx_net_kim_vocal_2-17M-v1.0-F32.gguf"),
              { "mdx_net_kim_vocal_2-17M-v1.0-F32.gguf",
                "fb8810bb08c96724b1bee802f05ce943303429157b8b05b9189a272fd74d3a83", 66709536 } },
            { "uvr_denoise", ModelGroup::Cleanup, "noise, denoised", "no stated upstream license",
              huggingFaceUrl("uvr-vr-GGUF", "uvr_denoise-32M-v1.0-F32.gguf"),
              { "uvr_denoise-32M-v1.0-F32.gguf",
                "194ba9028567b9db80b1783ae63736a7dcadefce0865eacfd2a4d06be714604b", 126704832 } },
            { "uvr_denoise_lite", ModelGroup::Cleanup, "noise, denoised", "smaller and quicker; no stated upstream license",
              huggingFaceUrl("uvr-vr-GGUF", "uvr_denoise_lite-4M-v1.0-F32.gguf"),
              { "uvr_denoise_lite-4M-v1.0-F32.gguf",
                "34d259e2550ca4dd1e3c7e51c05a0a0ba883d9bebf8ae756da0dd06382e29bcb", 17584320 } },
            { "uvr_deecho_normal", ModelGroup::Cleanup, "no_echo, echo", "no stated upstream license",
              huggingFaceUrl("uvr-vr-GGUF", "uvr_deecho_normal-32M-v1.0-F32.gguf"),
              { "uvr_deecho_normal-32M-v1.0-F32.gguf",
                "7a28d774629e0d51930835fdc77e3e0e798414ddae70dd394364c773b1fe2500", 126704864 } },
            { "uvr_deecho_aggressive", ModelGroup::Cleanup, "echo, no_echo", "stronger; no stated upstream license",
              huggingFaceUrl("uvr-vr-GGUF", "uvr_deecho_aggressive-32M-v1.0-F32.gguf"),
              { "uvr_deecho_aggressive-32M-v1.0-F32.gguf",
                "9279ebbb42f9bf2cfe53e26fb90e6ba7849685d9edb6b207f3b5dedf530be208", 126704896 } },
            { "uvr_deecho_dereverb", ModelGroup::Cleanup, "no_reverb, reverb", "echo and reverb; no stated upstream license",
              huggingFaceUrl("uvr-vr-GGUF", "uvr_deecho_dereverb-56M-v1.0-F32.gguf"),
              { "uvr_deecho_dereverb-56M-v1.0-F32.gguf",
                "23fd6610a854835dd69925c4ab39e229c79a5e563c7c8c79c585694e3df57e2a", 223149472 } },
            { "bs_roformer_dereverb_room", ModelGroup::Cleanup, "noreverb, reverb", "vocals recorded in a room; GPL-3.0",
              huggingFaceUrl("bs-roformer-dereverb-room-GGUF", "bs_roformer_dereverb_room-29M-v1.0-F32.gguf"),
              { "bs_roformer_dereverb_room-29M-v1.0-F32.gguf",
                "3af2436aabce675b06fd2668583a4f12bccd9be009b3193e9f49ed8f11e52b3f", 117804928 } },
            // A drum kit, not a mix: in the popup it splits a drum loop, or the drums stem of a
            // separation, into its pieces. Slow on the CPU, about 0.1x realtime.
            { "mdx23c_drumsep", ModelGroup::Drums, "kick, snare, toms, hh, ride, crash", "for drums; no stated upstream license",
              huggingFaceUrl("mdx23c-drumsep-GGUF", "mdx23c_drumsep-0.1B-v1.0-F32.gguf"),
              { "mdx23c_drumsep-0.1B-v1.0-F32.gguf",
                "0b6bce6ca5d52ae300e31f457e12595f11fbde81d5d2b65bb96813f6e0fd51dd", 437545920 },
              "drums" },
        };
        return catalog;
    }

    juce::String groupName(ModelGroup group)
    {
        switch (group)
        {
            case ModelGroup::Stems:   return "stems";
            case ModelGroup::Vocals:  return "vocals and instrumental";
            case ModelGroup::Cleanup: return "noise, echo and reverb";
            case ModelGroup::Drums:   return "drum kit";
        }
        return {};
    }

    const ModelInfo* findModel(const juce::String& id)
    {
        for (const auto& model : modelCatalog())
            if (model.id == id)
                return &model;
        return nullptr;
    }

    juce::String defaultModelId() { return "htdemucs"; }

    juce::StringArray stemNamesFor(const juce::String& modelId)
    {
        juce::StringArray names;
        if (const auto* model = findModel(modelId))
            names.addTokens(model->stemsSummary, ",", {});
        names.trim();
        names.removeEmptyStrings();
        return names;
    }

    juce::String formatBytes(juce::int64 bytes)
    {
        const double mb = (double) bytes / (1024.0 * 1024.0);
        if (mb >= 1024.0)
            return juce::String(mb / 1024.0, 2) + " GB";
        if (mb >= 100.0)
            return juce::String(juce::roundToInt(mb)) + " MB";
        return juce::String(mb, 1) + " MB";
    }

    // ---------------------------------------------------------------------------------------------
    // The loaded library. Never unloaded: FreeLibrary on ggml while its GPU backend's threads are
    // alive is a crash waiting to happen, and the DLL is small. Contexts (the model weights in VRAM)
    // are created per job and destroyed after it, so nothing stays resident between uses.

    struct StemsService::Engine
    {
        juce::File library;
        const stems_api_v1* api = nullptr;
    };

    // separate() calls these on the job thread, between segments; user is the StemsService.
    struct StemsService::CallbackBridge
    {
        static int32_t STEMS_CALL shouldCancel(void* user)
        {
            return static_cast<StemsService*>(user)->cancelled() ? 1 : 0;
        }

        static void STEMS_CALL onProgress(void* user, const stems_progress_v1* progress)
        {
            auto* self = static_cast<StemsService*>(user);
            if (progress != nullptr && progress->size >= STEMS_PROGRESS_V1_MIN_SIZE)
                self->setProgress((double) progress->fraction, {});
        }
    };

    namespace
    {
#if JUCE_WINDOWS
        const stems_api_v1* loadApi(const juce::File& library, juce::String& error)
        {
            HMODULE module = LoadLibraryExW(library.getFullPathName().toWideCharPointer(), nullptr,
                                            LOAD_LIBRARY_SEARCH_DLL_LOAD_DIR | LOAD_LIBRARY_SEARCH_DEFAULT_DIRS);
            if (module == nullptr)
            {
                error = "could not load " + library.getFileName() + " (Windows error "
                    + juce::String((int) GetLastError()) + ")";
                return nullptr;
            }
            using GetApi = const stems_api_v1* (STEMS_CALL*)(uint32_t);
            const auto getApi = reinterpret_cast<GetApi>(GetProcAddress(module, "stems_get_api"));
            const stems_api_v1* api = getApi != nullptr ? getApi(STEMS_ABI_VERSION_1) : nullptr;
            if (api == nullptr || api->size < STEMS_API_V1_MIN_SIZE)
                error = library.getFileName() + " does not provide the stems C ABI v1";
            return error.isEmpty() ? api : nullptr;
        }
#else
        // RTLD_LOCAL keeps the runtime's symbols to itself, beside any other ggml in the process.
        const stems_api_v1* loadApi(const juce::File& library, juce::String& error)
        {
            void* module = dlopen(library.getFullPathName().toRawUTF8(), RTLD_NOW | RTLD_LOCAL);
            if (module == nullptr)
            {
                const char* reason = dlerror();
                error = "could not load " + library.getFileName()
                    + (reason != nullptr ? ": " + juce::String::fromUTF8(reason) : juce::String());
                return nullptr;
            }
            using GetApi = const stems_api_v1* (STEMS_CALL*)(uint32_t);
            const auto getApi = reinterpret_cast<GetApi>(dlsym(module, "stems_get_api"));
            const stems_api_v1* api = getApi != nullptr ? getApi(STEMS_ABI_VERSION_1) : nullptr;
            if (api == nullptr || api->size < STEMS_API_V1_MIN_SIZE)
                error = library.getFileName() + " does not provide the stems C ABI v1";
            return error.isEmpty() ? api : nullptr;
        }
#endif

        // Three seconds of something with drums, bass, a chord and a voice-like tone in it.
        std::vector<float> makeTestAudio(int sampleRate, int seconds)
        {
            const int n = sampleRate * seconds;
            std::vector<float> planar((size_t) n * 2);
            juce::Random random(4);
            for (int i = 0; i < n; ++i)
            {
                const double t = (double) i / sampleRate;
                const double beat = std::fmod(t, 0.5);
                const double kick = std::sin(2.0 * juce::MathConstants<double>::pi * 55.0 * beat) * std::exp(-beat * 18.0);
                const double hat = (random.nextFloat() * 2.0f - 1.0f) * std::exp(-std::fmod(t, 0.25) * 60.0) * 0.3;
                const double bass = std::sin(2.0 * juce::MathConstants<double>::pi * 110.0 * t) * 0.25;
                const double chord = (std::sin(2.0 * juce::MathConstants<double>::pi * 261.6 * t)
                                    + std::sin(2.0 * juce::MathConstants<double>::pi * 329.6 * t)
                                    + std::sin(2.0 * juce::MathConstants<double>::pi * 392.0 * t)) * 0.08;
                const double voice = std::sin(2.0 * juce::MathConstants<double>::pi * (440.0 + 6.0 * std::sin(2.0 * juce::MathConstants<double>::pi * 5.0 * t)) * t) * 0.12;
                const float mix = (float) (0.6 * (kick + hat + bass + chord + voice));
                planar[(size_t) i] = mix;
                planar[(size_t) n + (size_t) i] = mix * 0.9f;
            }
            return planar;
        }
    }

    // ---------------------------------------------------------------------------------------------

    StemsService::StemsService(juce::File garyDataDirectory)
        : dataDirectory(std::move(garyDataDirectory))
    {
        deletePendingRemovals();
        sweepStaleSessions();
    }

    StemsService::~StemsService() = default;

    void StemsService::setDataDirectory(juce::File garyDataDirectory)
    {
        std::lock_guard<std::mutex> lock(mutex);
        dataDirectory = std::move(garyDataDirectory);
    }

    juce::File StemsService::getStemsDirectory() const
    {
        std::lock_guard<std::mutex> lock(mutex);
        return dataDirectory.getChildFile("stems");
    }

    juce::File StemsService::getRuntimeDirectory() const
    {
        return getStemsDirectory().getChildFile("runtime").getChildFile(pinnedRuntime().tag);
    }

    juce::File StemsService::getModelsDirectory() const
    {
        return getStemsDirectory().getChildFile("models");
    }

    bool StemsService::isRuntimeAvailableForPlatform() const
    {
        return !pinnedRuntime().packages.empty();
    }

    bool StemsService::isRuntimeInstalled() const
    {
        if (!isRuntimeAvailableForPlatform())
            return false;
        const auto dir = getRuntimeDirectory();
        return dir.getChildFile(kLibraryName).existsAsFile() && dir.getChildFile(kInstalledMarker).existsAsFile();
    }

    juce::String StemsService::installedOlderRuntimeTag() const
    {
        const auto pinned = pinnedRuntime().tag;
        for (const auto& dir : getStemsDirectory().getChildFile("runtime").findChildFiles(juce::File::findDirectories, false))
            if (dir.getFileName() != pinned && !dir.getFileName().startsWithChar('.')
                && dir.getChildFile(kLibraryName).existsAsFile() && dir.getChildFile(kInstalledMarker).existsAsFile())
                return dir.getFileName();
        return {};
    }

    bool StemsService::isModelInstalled(const juce::String& modelId) const
    {
        const auto* model = findModel(modelId);
        if (model == nullptr)
            return false;
        const auto file = getModelsDirectory().getChildFile(model->file.fileName);
        return file.existsAsFile() && file.getSize() == model->file.sizeBytes;
    }

    bool StemsService::hasPendingRemoval() const
    {
        return getStemsDirectory().getChildFile(kPendingRemovalFile).existsAsFile();
    }

    juce::File StemsService::packageOverrideDirectory() const
    {
        const auto value = juce::SystemStats::getEnvironmentVariable("GARY4JUCE_STEMS_PACKAGE_DIR", {});
        return value.isNotEmpty() ? juce::File(value) : juce::File();
    }

    // --- jobs ------------------------------------------------------------------------------------

    bool StemsService::beginJob(JobKind kind, const juce::String& modelId, const juce::String& status)
    {
        std::lock_guard<std::mutex> lock(mutex);
        if (job.running)
            return false;
        job = Job();
        job.kind = kind;
        job.modelId = modelId;
        job.running = true;
        job.status = status;
        cancelRequested.store(false);
        return true;
    }

    void StemsService::finishJob(bool succeeded, const juce::String& message)
    {
        std::lock_guard<std::mutex> lock(mutex);
        job.running = false;
        job.succeeded = succeeded;
        job.progress = succeeded ? 1.0 : job.progress;
        if (succeeded)
            job.status = message;
        else
            job.error = message;
    }

    void StemsService::setProgress(double progress, const juce::String& status)
    {
        std::lock_guard<std::mutex> lock(mutex);
        job.progress = progress;
        if (status.isNotEmpty())
            job.status = status;
    }

    StemsService::Job StemsService::getJob() const
    {
        std::lock_guard<std::mutex> lock(mutex);
        return job;
    }

    void StemsService::cancelJob()
    {
        cancelRequested.store(true);
    }

    bool StemsService::startRuntimeInstall()
    {
        if (!isRuntimeAvailableForPlatform())
            return false;
        if (!beginJob(JobKind::InstallRuntime, {}, "starting"))
            return false;
        juce::Thread::launch([self = shared_from_this()] { self->runRuntimeInstall(); });
        return true;
    }

    bool StemsService::startModelDownload(const juce::String& modelId)
    {
        if (findModel(modelId) == nullptr)
            return false;
        if (!beginJob(JobKind::DownloadModel, modelId, "starting"))
            return false;
        juce::Thread::launch([self = shared_from_this(), modelId] { self->runModelDownload(modelId); });
        return true;
    }

    bool StemsService::startTest(const juce::String& modelId, bool useGpu)
    {
        if (findModel(modelId) == nullptr)
            return false;
        if (!beginJob(JobKind::Test, modelId, "loading"))
            return false;
        juce::Thread::launch([self = shared_from_this(), modelId, useGpu] { self->runTest(modelId, useGpu); });
        return true;
    }

    // Fetches url (or copies localSource, when it exists) to destination through a .part file, and
    // keeps it only if its size and SHA-256 match.
    bool StemsService::download(const juce::String& url, const PackageFile& expected, const juce::File& localSource,
                                const juce::File& destination, const juce::String& label,
                                double progressStart, double progressSpan, juce::String& error)
    {
        if (expected.sha256.length() != 64)
        {
            error = "no pinned SHA-256 for " + expected.fileName;
            return false;
        }

        const auto part = destination.getSiblingFile(destination.getFileName() + ".part");
        part.deleteFile();
        if (!destination.getParentDirectory().createDirectory())
        {
            error = "cannot create " + destination.getParentDirectory().getFullPathName();
            return false;
        }

        std::unique_ptr<juce::InputStream> in;
        if (localSource.existsAsFile())
        {
            in = localSource.createInputStream();
        }
        else
        {
            int statusCode = 0;
            in = juce::URL(url).createInputStream(
                juce::URL::InputStreamOptions(juce::URL::ParameterHandling::inAddress)
                    .withConnectionTimeoutMs(20000)
                    .withNumRedirectsToFollow(10)
                    .withStatusCode(&statusCode));
            if (in != nullptr && statusCode != 0 && statusCode != 200)
            {
                error = "download failed for " + expected.fileName + " (HTTP " + juce::String(statusCode) + ")";
                return false;
            }
        }
        if (in == nullptr)
        {
            error = "could not reach " + (localSource.existsAsFile() ? localSource.getFullPathName() : url);
            return false;
        }

        const juce::int64 total = expected.sizeBytes > 0 ? expected.sizeBytes : in->getTotalLength();
        juce::int64 done = 0;
        {
            juce::FileOutputStream out(part);
            if (!out.openedOk())
            {
                error = "cannot write " + part.getFullPathName();
                return false;
            }
            juce::HeapBlock<char> buffer(kDownloadChunkBytes);
            while (!in->isExhausted())
            {
                if (cancelled())
                {
                    out.flush();
                    error = "cancelled";
                    break;
                }
                const int got = in->read(buffer.get(), kDownloadChunkBytes);
                if (got <= 0)
                    break;
                if (!out.write(buffer.get(), (size_t) got))
                {
                    error = "could not write " + part.getFullPathName() + " (disk full?)";
                    break;
                }
                done += got;
                if (total > 0)
                    setProgress(progressStart + progressSpan * (double) done / (double) total,
                                label + "  " + formatBytes(done) + " / " + formatBytes(total));
            }
        }
        if (error.isEmpty() && expected.sizeBytes > 0 && done != expected.sizeBytes)
            error = expected.fileName + " is " + formatBytes(done) + ", expected " + formatBytes(expected.sizeBytes);

        if (error.isEmpty())
        {
            setProgress(progressStart + progressSpan, "checking " + expected.fileName);
            const auto actual = juce::SHA256(part).toHexString().toLowerCase();
            if (actual != expected.sha256.toLowerCase())
                error = expected.fileName + " failed its SHA-256 check";
        }
        if (error.isEmpty())
        {
            destination.deleteFile();
            if (!part.moveFileTo(destination))
                error = "could not move " + part.getFileName() + " into place";
        }
        if (error.isNotEmpty())
            part.deleteFile();
        return error.isEmpty();
    }

    void StemsService::runRuntimeInstall()
    {
        const auto& release = pinnedRuntime();
        const auto stemsDir = getStemsDirectory();
        const auto runtimeRoot = stemsDir.getChildFile("runtime");
        const auto staging = runtimeRoot.getChildFile(".staging-" + release.tag);
        const auto downloads = stemsDir.getChildFile("downloads");
        const auto overrideDir = packageOverrideDirectory();

        std::vector<PackageFile> packages = release.packages;
        if (overrideDir.isDirectory())
        {
            const auto sums = readSha256Sums(overrideDir.getChildFile("SHA256SUMS"));
            for (auto& package : packages)
            {
                const auto found = sums.find(package.fileName);
                package.sha256 = found != sums.end() ? found->second : juce::String();
                package.sizeBytes = overrideDir.getChildFile(package.fileName).getSize();
            }
        }

        juce::String error;
        staging.deleteRecursively();
        if (!staging.createDirectory())
            error = "cannot create " + staging.getFullPathName();

        const double span = 0.9 / (double) juce::jmax<size_t>(1, packages.size());
        for (size_t i = 0; error.isEmpty() && i < packages.size(); ++i)
        {
            const auto& package = packages[i];
            const auto zip = downloads.getChildFile(package.fileName);
            const auto local = overrideDir.isDirectory() ? overrideDir.getChildFile(package.fileName) : juce::File();
            if (!download(release.downloadBaseUrl + package.fileName, package, local, zip,
                          "downloading", span * (double) i, span, error))
                break;

            setProgress(span * (double) (i + 1), "unpacking " + package.fileName);
            juce::ZipFile archive(zip);
            const auto result = archive.uncompressTo(staging, true);
            if (result.failed())
                error = "could not unpack " + package.fileName + ": " + result.getErrorMessage();
            zip.deleteFile();
        }

        if (error.isEmpty() && !staging.getChildFile(kLibraryName).existsAsFile())
            error = juce::String("the runtime package has no ") + kLibraryName;

        if (error.isEmpty())
        {
            auto* marker = new juce::DynamicObject();
            marker->setProperty("tag", release.tag);
            juce::Array<juce::var> files;
            for (const auto& package : packages)
            {
                auto* entry = new juce::DynamicObject();
                entry->setProperty("file", package.fileName);
                entry->setProperty("sha256", package.sha256);
                files.add(juce::var(entry));
            }
            marker->setProperty("packages", files);
            marker->setProperty("installed_utc", juce::Time::getCurrentTime().toISO8601(true));
            staging.getChildFile(kInstalledMarker).replaceWithText(juce::JSON::toString(juce::var(marker)));

            setProgress(0.97, "installing");
            const auto finalDir = getRuntimeDirectory();
            if (finalDir.exists() && !finalDir.deleteRecursively())
                error = "an earlier copy of " + release.tag + " is still in use; restart your DAW and install again";
            else if (!staging.moveFileTo(finalDir))
                error = "could not move the runtime into " + finalDir.getFullPathName();
        }

        if (error.isNotEmpty())
        {
            staging.deleteRecursively();
            finishJob(false, error);
            return;
        }

        // Older versions go now if they are not loaded, otherwise next session.
        juce::StringArray stale;
        for (const auto& dir : runtimeRoot.findChildFiles(juce::File::findDirectories, false))
            if (dir.getFileName() != release.tag && !dir.deleteRecursively())
                stale.add(dir.getFullPathName());
        if (!stale.isEmpty())
            stemsDir.getChildFile(kPendingRemovalFile).appendText(stale.joinIntoString("\n") + "\n");

        finishJob(true, "installed stems.cpp " + release.tag
            + (overrideDir.isDirectory() ? " from " + overrideDir.getFullPathName() : juce::String()));
    }

    void StemsService::runModelDownload(const juce::String& modelId)
    {
        const auto* model = findModel(modelId);
        juce::String error;
        const auto destination = getModelsDirectory().getChildFile(model->file.fileName);
        if (download(model->url, model->file, {}, destination, "downloading", 0.0, 1.0, error))
            finishJob(true, model->id + " ready");
        else
            finishJob(false, error);
    }

    void StemsService::runTest(const juce::String& modelId, bool useGpu)
    {
        const auto* model = findModel(modelId);
        if (!isRuntimeInstalled())
            return finishJob(false, "install the runtime first");
        if (!isModelInstalled(modelId))
            return finishJob(false, "download " + model->id + " first");

        juce::String loadError;
        if (!ensureEngine(loadError))
            return finishJob(false, loadError);
        const auto* api = engine->api;

        stems_context_config_v1 config {};
        config.size = sizeof config;
        api->context_config_init(&config);
        const auto modelPath = getModelsDirectory().getChildFile(model->file.fileName).getFullPathName();
        config.model_path = modelPath.toRawUTF8();
        config.device = useGpu ? nullptr : "cpu";

        stems_error_v1 err {};
        err.size = sizeof err;
        api->error_init(&err);

        setProgress(-1.0, "loading " + model->id + (useGpu ? " on the GPU" : " on the CPU"));
        const double start = juce::Time::getMillisecondCounterHiRes();
        stems_context* context = nullptr;
        if (api->context_create(&config, &context, &err) != STEMS_STATUS_OK_V1)
            return finishJob(false, juce::String::fromUTF8(err.message));

        stems_model_info_v1 info {};
        info.size = sizeof info;
        api->model_info_init(&info);
        api->model_info(context, &info, &err);
        const juce::String backend = info.backend != nullptr ? juce::String::fromUTF8(info.backend) : juce::String("?");

        const int sampleRate = 44100, seconds = 3;
        const auto audio = makeTestAudio(sampleRate, seconds);
        stems_request_v1 request {};
        request.size = sizeof request;
        api->request_init(&request);
        request.input.samples = audio.data();
        request.input.n_samples = (uint64_t) sampleRate * (uint64_t) seconds;
        request.input.n_channels = 2;
        request.input.sample_rate = (uint32_t) sampleRate;
        request.input.layout = STEMS_AUDIO_PLANAR_V1;
        request.should_cancel = CallbackBridge::shouldCancel;
        request.callback_user = this;

        stems_result_v1 result {};
        result.size = sizeof result;
        api->result_init(&result);

        setProgress(-1.0, "separating on " + backend);
        const auto status = api->separate(context, &request, &result, &err);
        bool finite = true;
        if (status == STEMS_STATUS_OK_V1)
            for (uint64_t i = 0; i < (uint64_t) result.n_sources * result.n_channels * result.n_samples; ++i)
                if (!std::isfinite(result.samples[i])) { finite = false; break; }
        const uint32_t sources = result.n_sources;
        api->result_free(&result);
        api->context_destroy(context);
        const double seconds_taken = (juce::Time::getMillisecondCounterHiRes() - start) / 1000.0;

        if (status == STEMS_STATUS_CANCELLED_V1)
            return finishJob(false, "cancelled");
        if (status != STEMS_STATUS_OK_V1)
            return finishJob(false, juce::String::fromUTF8(err.message));
        if (!finite)
            return finishJob(false, model->id + " on " + backend + " produced invalid audio");
        finishJob(true, model->id + " on " + backend + ": " + juce::String((int) sources)
            + " stems in " + juce::String(seconds_taken, 1) + " s");
    }

    // --- separation -----------------------------------------------------------------------------

    bool StemsService::ensureEngine(juce::String& error)
    {
        const auto library = getRuntimeDirectory().getChildFile(kLibraryName);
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

    bool StemsService::startSeparation(const juce::String& modelId, bool useGpu,
                                       const juce::File& source, const juce::File& outputDirectory)
    {
        if (findModel(modelId) == nullptr)
            return false;
        if (!beginJob(JobKind::Separate, modelId, "loading " + modelId))
            return false;
        juce::Thread::launch([self = shared_from_this(), modelId, useGpu, source, outputDirectory]
        {
            try
            {
                self->runSeparation(modelId, useGpu, source, outputDirectory);
            }
            catch (const std::bad_alloc&)
            {
                self->finishJob(false, "not enough memory to separate this audio");
            }
            catch (const std::exception& error)
            {
                self->finishJob(false, juce::String(error.what()));
            }
        });
        return true;
    }

    void StemsService::runSeparation(const juce::String& modelId, bool useGpu, const juce::File& source,
                                     const juce::File& outputDirectory)
    {
        const auto* model = findModel(modelId);
        if (!isRuntimeInstalled())
            return finishJob(false, "install the stem separator runtime in settings first");
        if (!isModelInstalled(modelId))
            return finishJob(false, "download " + modelId + " in settings first");

        // The source, planar: samples[channel * n + i].
        juce::AudioFormatManager formats;
        formats.registerBasicFormats();
        std::unique_ptr<juce::AudioFormatReader> reader(formats.createReaderFor(source));
        if (reader == nullptr || reader->lengthInSamples <= 0 || reader->numChannels == 0
            || reader->numChannels > 2 || reader->sampleRate <= 0.0
            || reader->lengthInSamples > std::numeric_limits<int>::max())
            return finishJob(false, "could not read " + source.getFileName());
        const int channels = (int) reader->numChannels;
        const int length = (int) reader->lengthInSamples;
        const double sampleRate = reader->sampleRate;
        std::vector<float> planar((size_t) channels * (size_t) length);
        constexpr int blockSize = 16384;
        juce::AudioBuffer<float> input(channels, blockSize);
        for (int offset = 0; offset < length; offset += blockSize)
        {
            if (cancelled())
                return finishJob(false, "cancelled");
            const int count = juce::jmin(blockSize, length - offset);
            if (!reader->read(&input, 0, count, offset, true, true))
                return finishJob(false, "could not decode " + source.getFileName());
            for (int c = 0; c < channels; ++c)
                std::copy_n(input.getReadPointer(c), count, planar.data() + (size_t)c * length + offset);
        }
        reader.reset();

        juce::String loadError;
        if (!ensureEngine(loadError))
            return finishJob(false, loadError);
        const auto* api = engine->api;

        stems_context_config_v1 config {};
        config.size = sizeof config;
        api->context_config_init(&config);
        const auto modelPath = getModelsDirectory().getChildFile(model->file.fileName).getFullPathName();
        config.model_path = modelPath.toRawUTF8();
        config.device = useGpu ? nullptr : "cpu";

        stems_error_v1 err {};
        err.size = sizeof err;
        api->error_init(&err);

        stems_context* context = nullptr;
        if (api->context_create(&config, &context, &err) != STEMS_STATUS_OK_V1)
            return finishJob(false, juce::String::fromUTF8(err.message));
        std::unique_ptr<stems_context, decltype(api->context_destroy)> contextOwner(context, api->context_destroy);

        stems_model_info_v1 info {};
        info.size = sizeof info;
        api->model_info_init(&info);
        api->model_info(context, &info, &err);
        juce::StringArray names;
        for (uint32_t s = 0; s < info.n_sources; ++s)
            names.add(info.source_names[s] != nullptr ? juce::String::fromUTF8(info.source_names[s])
                                                      : "stem " + juce::String((int) s + 1));

        stems_request_v1 request {};
        request.size = sizeof request;
        api->request_init(&request);
        request.input.samples = planar.data();
        request.input.n_samples = (uint64_t) length;
        request.input.n_channels = (uint32_t) channels;
        request.input.sample_rate = (uint32_t) juce::roundToInt(sampleRate);
        request.input.layout = STEMS_AUDIO_PLANAR_V1;
        request.on_progress = CallbackBridge::onProgress;
        request.should_cancel = CallbackBridge::shouldCancel;
        request.callback_user = this;

        stems_result_v1 result {};
        result.size = sizeof result;
        api->result_init(&result);
        const auto freeResult = [api](stems_result_v1* r) { api->result_free(r); };
        const std::unique_ptr<stems_result_v1, decltype(freeResult)> resultOwner(&result, freeResult);

        setProgress(0.0, "separating");
        const auto status = api->separate(context, &request, &result, &err);
        const juce::String separateError = juce::String::fromUTF8(err.message);
        contextOwner.reset();   // release weights before writing; RAII also covers exceptions
        if (status == STEMS_STATUS_CANCELLED_V1)
        {
            api->result_free(&result);
            return finishJob(false, "cancelled");
        }
        if (status != STEMS_STATUS_OK_V1)
        {
            api->result_free(&result);
            return finishJob(false, separateError);
        }

        // Stems can each exceed full scale where the mix did not. Scale them all by one factor, as
        // demucs' --clip-mode rescale does, so they still add up to the mix.
        const size_t total = (size_t) result.n_sources * result.n_channels * (size_t) result.n_samples;
        float peak = 0.0f;
        for (size_t i = 0; i < total; ++i)
            peak = juce::jmax(peak, std::abs(result.samples[i]));
        const float gain = peak > 0.999f ? 0.999f / peak : 1.0f;

        // The popup may have closed during the run: it cancels and deletes its session, which must
        // not come back as a folder of stems nobody asked to keep.
        if (cancelled() || !outputDirectory.isDirectory())
        {
            api->result_free(&result);
            return finishJob(false, "cancelled");
        }

        setProgress(1.0, "writing stems");
        const auto modelDir = outputDirectory.getChildFile(modelId);
        modelDir.deleteRecursively();
        juce::Array<juce::File> files;
        juce::String writeError;
        if (!modelDir.createDirectory())
            writeError = "cannot create " + modelDir.getFullPathName();
        for (uint32_t s = 0; writeError.isEmpty() && s < result.n_sources; ++s)
        {
            juce::AudioBuffer<float> stem((int) result.n_channels, blockSize);
            const auto file = modelDir.getChildFile(juce::File::createLegalFileName(names[(int) s]) + ".wav");
            juce::WavAudioFormat wav;
            auto stream = std::make_unique<juce::FileOutputStream>(file);
            std::unique_ptr<juce::AudioFormatWriter> writer(wav.createWriterFor(
                stream.get(), (double) result.sample_rate, result.n_channels, 24, {}, 0));
            if (writer != nullptr)
                stream.release();   // the writer owns it now; on failure it stays ours to delete
            if (writer == nullptr)
                writeError = "could not write " + file.getFileName();
            for (uint64_t offset = 0; writeError.isEmpty() && offset < result.n_samples; offset += blockSize)
            {
                if (cancelled())
                {
                    writeError = "cancelled";
                    break;
                }
                const int count = (int)std::min<uint64_t>(blockSize, result.n_samples - offset);
                for (uint32_t c = 0; c < result.n_channels; ++c)
                {
                    const float* src = result.samples + ((size_t)s * result.n_channels + c) * (size_t)result.n_samples + offset;
                    juce::FloatVectorOperations::multiply(stem.getWritePointer((int)c), src, gain, count);
                }
                if (!writer->writeFromAudioSampleBuffer(stem, 0, count))
                    writeError = "could not write " + file.getFileName();
            }
            writer.reset();
            files.add(file);
        }
        api->result_free(&result);
        if (writeError.isNotEmpty())
        {
            modelDir.deleteRecursively();
            return finishJob(false, writeError);
        }

        {
            std::lock_guard<std::mutex> lock(mutex);
            job.stemNames = names;
            job.stemFiles = files;
        }
        finishJob(true, modelId + ": " + juce::String(names.size()) + " stems");
    }

    // --- sessions --------------------------------------------------------------------------------

    juce::File StemsService::createSessionDirectory()
    {
        const auto session = getStemsDirectory().getChildFile("session")
                                 .getChildFile(juce::Uuid().toString().substring(0, 12));
        session.createDirectory();
        return session;
    }

    void StemsService::deleteSessionDirectory(const juce::File& session)
    {
        // Only ever inside our own session folder.
        if (session.isAChildOf(getStemsDirectory().getChildFile("session")))
            session.deleteRecursively();
    }

    void StemsService::sweepStaleSessions()
    {
        const auto cutoff = juce::Time::getCurrentTime() - juce::RelativeTime::days(1.0);
        const auto root = getStemsDirectory().getChildFile("session");
        for (const auto& dir : root.findChildFiles(juce::File::findDirectories, false))
            if (dir.getLastModificationTime() < cutoff)
                dir.deleteRecursively();
    }

    // --- removal ---------------------------------------------------------------------------------

    void StemsService::removeRuntime()
    {
        const auto stemsDir = getStemsDirectory();
        const auto runtimeRoot = stemsDir.getChildFile("runtime");
        // Drop the marker first, so a half-deleted folder never looks installed.
        getRuntimeDirectory().getChildFile(kInstalledMarker).deleteFile();
        juce::StringArray stale;
        for (const auto& dir : runtimeRoot.findChildFiles(juce::File::findDirectories, false))
            if (!dir.deleteRecursively())
                stale.add(dir.getFullPathName());
        if (!stale.isEmpty())
            stemsDir.getChildFile(kPendingRemovalFile).appendText(stale.joinIntoString("\n") + "\n");
    }

    void StemsService::removeModel(const juce::String& modelId)
    {
        if (const auto* model = findModel(modelId))
        {
            const auto file = getModelsDirectory().getChildFile(model->file.fileName);
            file.deleteFile();
            file.getSiblingFile(file.getFileName() + ".part").deleteFile();
        }
    }

    void StemsService::deletePendingRemovals()
    {
        const auto listFile = getStemsDirectory().getChildFile(kPendingRemovalFile);
        if (!listFile.existsAsFile())
            return;
        juce::StringArray lines, remaining;
        lines.addLines(listFile.loadFileAsString());
        const auto stemsPath = getStemsDirectory().getFullPathName();
        for (const auto& line : lines)
        {
            const juce::File dir(line.trim());
            // Only ever delete inside our own stems folder.
            if (line.trim().isEmpty() || !dir.isAChildOf(juce::File(stemsPath)))
                continue;
            if (dir.exists() && !dir.deleteRecursively())
                remaining.add(dir.getFullPathName());
        }
        if (remaining.isEmpty())
            listFile.deleteFile();
        else
            listFile.replaceWithText(remaining.joinIntoString("\n") + "\n");
    }
}
