// SPDX-FileCopyrightText: 2025-2026 Kevin Griffing
// SPDX-License-Identifier: AGPL-3.0-only

#include "NativeRuntime.h"

#include <map>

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

namespace native_runtime
{
    namespace
    {
        constexpr auto kInstalledMarker = "installed.json";
        constexpr auto kPendingRemovalFile = "pending-removal.txt";
        constexpr int kDownloadChunkBytes = 1 << 20;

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

    juce::String formatBytes(juce::int64 bytes)
    {
        const double mb = (double) bytes / (1024.0 * 1024.0);
        if (mb >= 1024.0)
            return juce::String(mb / 1024.0, 2) + " GB";
        if (mb >= 100.0)
            return juce::String(juce::roundToInt(mb)) + " MB";
        return juce::String(mb, 1) + " MB";
    }

    bool download(const juce::String& url, const PackageFile& expected, const juce::File& localSource,
                  const juce::File& destination, const juce::String& label,
                  double progressStart, double progressSpan, const Progress& progress, juce::String& error)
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
                if (progress.cancelled())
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
                    progress.report(progressStart + progressSpan * (double) done / (double) total,
                                    label + "  " + formatBytes(done) + " / " + formatBytes(total));
            }
        }
        if (error.isEmpty() && expected.sizeBytes > 0 && done != expected.sizeBytes)
            error = expected.fileName + " is " + formatBytes(done) + ", expected " + formatBytes(expected.sizeBytes);

        if (error.isEmpty())
        {
            progress.report(progressStart + progressSpan, "checking " + expected.fileName);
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

    juce::String libraryFileName(const juce::String& name)
    {
#if JUCE_WINDOWS
        return name + ".dll";
#elif JUCE_MAC
        return "lib" + name + ".dylib";
#else
        return "lib" + name + ".so";
#endif
    }

    void* loadFunction(const juce::File& library, const char* functionName, juce::String& error)
    {
#if JUCE_WINDOWS
        HMODULE module = LoadLibraryExW(library.getFullPathName().toWideCharPointer(), nullptr,
                                        LOAD_LIBRARY_SEARCH_DLL_LOAD_DIR | LOAD_LIBRARY_SEARCH_DEFAULT_DIRS);
        if (module == nullptr)
        {
            error = "could not load " + library.getFileName() + " (Windows error "
                + juce::String((int) GetLastError()) + ")";
            return nullptr;
        }
        return reinterpret_cast<void*>(GetProcAddress(module, functionName));
#else
        // RTLD_LOCAL keeps the runtime's symbols to itself, beside any other ggml in the process.
        void* module = dlopen(library.getFullPathName().toRawUTF8(), RTLD_NOW | RTLD_LOCAL);
        if (module == nullptr)
        {
            const char* reason = dlerror();
            error = "could not load " + library.getFileName()
                + (reason != nullptr ? ": " + juce::String::fromUTF8(reason) : juce::String());
            return nullptr;
        }
        return dlsym(module, functionName);
#endif
    }

    // ---------------------------------------------------------------------------------------------

    Installation::Installation(juce::File rootFolder, const RuntimeRelease& pinned, juce::String libraryName)
        : root(std::move(rootFolder)), release(pinned), libraryFile(libraryFileName(libraryName)) {}

    juce::File Installation::runtimeDirectory() const
    {
        return root.getChildFile("runtime").getChildFile(release.tag);
    }

    juce::File Installation::library() const { return runtimeDirectory().getChildFile(libraryFile); }

    bool Installation::isInstalled() const
    {
        return !release.packages.empty() && library().existsAsFile()
            && runtimeDirectory().getChildFile(kInstalledMarker).existsAsFile();
    }

    juce::String Installation::olderTag() const
    {
        for (const auto& dir : root.getChildFile("runtime").findChildFiles(juce::File::findDirectories, false))
            if (dir.getFileName() != release.tag && !dir.getFileName().startsWithChar('.')
                && dir.getChildFile(libraryFile).existsAsFile() && dir.getChildFile(kInstalledMarker).existsAsFile())
                return dir.getFileName();
        return {};
    }

    bool Installation::hasPendingRemoval() const
    {
        return root.getChildFile(kPendingRemovalFile).existsAsFile();
    }

    bool Installation::install(const juce::File& overrideDir, double totalSpan, const Progress& progress,
                               juce::String& error) const
    {
        const auto runtimeRoot = root.getChildFile("runtime");
        const auto staging = runtimeRoot.getChildFile(".staging-" + release.tag);
        const auto downloads = root.getChildFile("downloads");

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

        error.clear();
        staging.deleteRecursively();
        if (!staging.createDirectory())
            error = "cannot create " + staging.getFullPathName();

        const double span = 0.9 * totalSpan / (double) juce::jmax<size_t>(1, packages.size());
        for (size_t i = 0; error.isEmpty() && i < packages.size(); ++i)
        {
            const auto& package = packages[i];
            const auto zip = downloads.getChildFile(package.fileName);
            const auto local = overrideDir.isDirectory() ? overrideDir.getChildFile(package.fileName) : juce::File();
            if (!download(release.downloadBaseUrl + package.fileName, package, local, zip,
                          "downloading", span * (double) i, span, progress, error))
                break;

            progress.report(span * (double) (i + 1), "unpacking " + package.fileName);
            juce::ZipFile archive(zip);
            const auto result = archive.uncompressTo(staging, true);
            if (result.failed())
                error = "could not unpack " + package.fileName + ": " + result.getErrorMessage();
            zip.deleteFile();
        }

        if (error.isEmpty() && !staging.getChildFile(libraryFile).existsAsFile())
            error = "the runtime package has no " + libraryFile;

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

            progress.report(0.97 * totalSpan, "installing");
            const auto finalDir = runtimeDirectory();
            if (finalDir.exists() && !finalDir.deleteRecursively())
                error = "an earlier copy of " + release.tag + " is still in use; restart your DAW and install again";
            else if (!staging.moveFileTo(finalDir))
                error = "could not move the runtime into " + finalDir.getFullPathName();
        }

        if (error.isNotEmpty())
        {
            staging.deleteRecursively();
            return false;
        }

        // Older versions go now if they are not loaded, otherwise next session.
        juce::StringArray stale;
        for (const auto& dir : runtimeRoot.findChildFiles(juce::File::findDirectories, false))
            if (dir.getFileName() != release.tag && !dir.deleteRecursively())
                stale.add(dir.getFullPathName());
        if (!stale.isEmpty())
            root.getChildFile(kPendingRemovalFile).appendText(stale.joinIntoString("\n") + "\n");

        return true;
    }

    void Installation::remove() const
    {
        const auto runtimeRoot = root.getChildFile("runtime");
        // Drop the marker first, so a half-deleted folder never looks installed.
        runtimeDirectory().getChildFile(kInstalledMarker).deleteFile();
        juce::StringArray stale;
        for (const auto& dir : runtimeRoot.findChildFiles(juce::File::findDirectories, false))
            if (!dir.deleteRecursively())
                stale.add(dir.getFullPathName());
        if (!stale.isEmpty())
            root.getChildFile(kPendingRemovalFile).appendText(stale.joinIntoString("\n") + "\n");
    }

    void Installation::deletePendingRemovals() const
    {
        const auto listFile = root.getChildFile(kPendingRemovalFile);
        if (!listFile.existsAsFile())
            return;
        juce::StringArray lines, remaining;
        lines.addLines(listFile.loadFileAsString());
        for (const auto& line : lines)
        {
            const juce::File dir(line.trim());
            // Only ever delete inside our own folder.
            if (line.trim().isEmpty() || !dir.isAChildOf(root))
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
