// SPDX-FileCopyrightText: 2025-2026 Kevin Griffing
// SPDX-License-Identifier: AGPL-3.0-only

/*
  ==============================================================================
    NativeRuntime.h

    What the runtimes gary4juce downloads for itself have in common (the stem
    separator, dettato): a pinned GitHub release of flat zips, checked against
    their SHA-256 and unpacked into

        <root>/runtime/<tag>/       the library and its backends
        <root>/downloads/           while downloading
        <root>/pending-removal.txt  folders a loaded library still held

    Everything here blocks: call it from a service's job thread.
  ==============================================================================
*/

#pragma once

#include <JuceHeader.h>

#include <functional>
#include <vector>

namespace native_runtime
{
    struct PackageFile
    {
        juce::String fileName;
        juce::String sha256;
        juce::int64 sizeBytes = 0;
    };

    struct RuntimeRelease
    {
        juce::String tag;                  // "v0.1.0"
        juce::String downloadBaseUrl;      // ".../releases/download/v0.1.0/"
        std::vector<PackageFile> packages; // unzipped in order into one folder
    };

    struct Progress
    {
        std::function<void(double, const juce::String&)> report;   // 0..1, one short line
        std::function<bool()> cancelled;
    };

    juce::String formatBytes(juce::int64 bytes);

    // Fetches url (or copies localSource, when it exists) to destination through a .part file, and
    // keeps it only if its size and SHA-256 match.
    bool download(const juce::String& url, const PackageFile& expected, const juce::File& localSource,
                  const juce::File& destination, const juce::String& label,
                  double progressStart, double progressSpan, const Progress& progress, juce::String& error);

    // The library's file name for this platform: "stems" -> stems.dll, libstems.dylib or libstems.so.
    juce::String libraryFileName(const juce::String& name);

    class Installation
    {
    public:
        Installation(juce::File rootFolder, const RuntimeRelease& pinned, juce::String libraryName);

        juce::File runtimeDirectory() const;    // for the pinned tag
        juce::File library() const;
        bool isInstalled() const;
        juce::String olderTag() const;          // an installed runtime this build no longer pins, or empty
        bool hasPendingRemoval() const;

        // packageOverride: a folder holding the release zips and their SHA256SUMS, used instead of
        // GitHub when it exists; its SHA256SUMS stands in for the pinned hashes.
        bool install(const juce::File& packageOverride, double progressSpan, const Progress& progress,
                     juce::String& error) const;
        // Deletes what it can now. A runtime that is loaded in this session goes on the next.
        void remove() const;
        void deletePendingRemovals() const;

    private:
        juce::File root;
        const RuntimeRelease& release;
        juce::String libraryFile;
    };

    // Loads the library, whose dependencies sit beside it, and returns one exported function. Never
    // unloaded: FreeLibrary on ggml while its GPU backend's threads are alive is a crash waiting to
    // happen, and the libraries are small.
    void* loadFunction(const juce::File& library, const char* functionName, juce::String& error);
}
