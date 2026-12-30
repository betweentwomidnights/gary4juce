// SPDX-FileCopyrightText: 2025-2026 Kevin Griffing
// SPDX-License-Identifier: AGPL-3.0-only

/*
  ==============================================================================
    DettatoRuntime.h

    Audio to MIDI inside the plugin: dettato.cpp's runtime (dettato.dll and its
    ggml libraries) and its one model, downloaded on request into the gary4juce
    data folder beside the stem separator's:

        <gary data>/dettato/runtime/<tag>/   dettato.dll / libdettato.dylib / libdettato.so
        <gary data>/dettato/models/          dettato-f16.gguf

    DettatoService runs one job at a time on a background thread, and its
    callers poll getJob(), as they do StemsService's.
  ==============================================================================
*/

#pragma once

#include <JuceHeader.h>
#include "MidiParts.h"
#include "../Utils/NativeRuntime.h"

#include <atomic>
#include <list>
#include <memory>
#include <mutex>
#include <vector>

namespace dettato
{
    const native_runtime::RuntimeRelease& pinnedRuntime();
    const native_runtime::PackageFile& modelFile();

    // What the audio is, when the caller knows. A separated stem is one instrument, and dettato
    // makes fewer mistakes when it is told.
    enum class Listen
    {
        Everything,      // a full mix: every instrument in its own part, and the drums
        Pitched,         // no drums in it
        OneInstrument,   // no drums, and all notes in one part
        BassLine,        // one bass part, one note at a time, with its octaves checked
        Drums            // drums alone
    };

    // What a stem of the separator's is. model is stems.cpp's name for it.
    Listen listenForStem(const juce::String& model, const juce::String& stem);

    struct Transcription
    {
        std::vector<midi_parts::Part> parts;   // largest first, then the drums
        double seconds = 0.0;                  // of audio
        bool nearlySilent = false;             // so nothing was transcribed
        juce::String device;                   // "NVIDIA GeForce RTX 5070 Laptop GPU"
    };

    class DettatoService : public std::enable_shared_from_this<DettatoService>
    {
    public:
        enum class JobKind { None, Install, Test, Transcribe };

        struct Job
        {
            JobKind kind = JobKind::None;
            juce::String key;           // Transcribe: see keyFor
            bool running = false;
            double progress = -1.0;     // 0..1, or negative when unknown
            juce::String status;        // one short line
            bool succeeded = false;     // meaningful once running is false
            juce::String error;
        };

        explicit DettatoService(juce::File garyDataDirectory);
        ~DettatoService();

        void setDataDirectory(juce::File garyDataDirectory);
        juce::File getDirectory() const;

        bool isAvailableForPlatform() const;
        bool isInstalled() const;                     // the pinned runtime and the model
        juce::String installedOlderRuntimeTag() const;
        juce::int64 downloadBytes() const;            // what install would still fetch
        bool hasPendingRemoval() const;

        // Jobs. Each returns false, and changes nothing, while another is running.
        bool startInstall();                          // whatever is missing
        // Transcribes a few made-up notes, which proves the whole path on this computer.
        bool startTest(bool useGpu);
        // Then find(keyFor(audio, listen)) has the result, for the rest of the session.
        bool startTranscription(const juce::File& audio, Listen listen, const juce::String& instrument, bool useGpu);
        void cancelJob();
        Job getJob() const;

        // Names the audio as it is now: the same file with other audio in it has another key.
        static juce::String keyFor(const juce::File& audio, Listen listen);
        std::shared_ptr<const Transcription> find(const juce::String& key) const;

        void remove();   // the runtime and the model

    private:
        struct Engine;
        struct CallbackBridge;
        friend struct CallbackBridge;

        bool beginJob(JobKind kind, const juce::String& key, const juce::String& status);
        void finishJob(bool succeeded, const juce::String& message);
        void setProgress(double progress, const juce::String& status);
        bool cancelled() const { return cancelRequested.load(); }
        native_runtime::Progress jobProgress();

        native_runtime::Installation installation() const;
        juce::File modelPath() const;
        bool isModelInstalled() const;
        // GARY4JUCE_DETTATO_PACKAGE_DIR: a folder with the release zips and their SHA256SUMS, to test
        // a dettato.cpp release before it is published. The model is taken from it too when it is there.
        juce::File packageOverrideDirectory() const;

        void runInstall();
        void runTest(bool useGpu);
        void runTranscription(const juce::File& audio, Listen listen, const juce::String& instrument, bool useGpu,
                              const juce::String& key);
        bool readMono(const juce::File& audio, std::vector<float>& mono, double& sampleRate, juce::String& error);
        std::shared_ptr<Transcription> transcribe(const std::vector<float>& mono, double sampleRate, Listen listen,
                                                  const juce::String& instrument, bool useGpu, juce::String& error);
        bool ensureEngine(juce::String& error);

        mutable std::mutex mutex;
        juce::File dataDirectory;
        Job job;
        std::list<std::pair<juce::String, std::shared_ptr<const Transcription>>> results;   // newest first
        std::atomic<bool> cancelRequested { false };
        std::unique_ptr<Engine> engine;   // used only by the job thread, and there is one job at a time
    };
}
