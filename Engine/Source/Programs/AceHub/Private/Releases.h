#pragma once

#include "Library.h"

#include <atomic>
#include <cstdint>
#include <functional>
#include <string_view>

namespace Ace::Hub
{
    struct Release
    {
        std::string version, tag, digest;
        std::uint32_t bytes{};
        bool prerelease{};

        std::string FileName() const;
    };

    using Releases = std::vector<Release>;

    // Only the worker touches network and archive handles. The window owns
    // this state until it has joined the worker and collected its result.
    enum class Phase { Listing, Downloading, Hashing, Extracting, Verifying };

    struct Transfer
    {
        std::atomic<Phase> phase{Phase::Listing};
        std::atomic<std::uint32_t> received{};
        std::atomic<bool> cancelled{};

        void Check() const;
    };

    using Download = std::function<void(const Release&, const fs::path&, Transfer&)>;

    void AppendReleases(Releases& releases, std::string_view page);
    Releases ListReleases(Transfer& transfer);
    void DownloadRelease(const Release& release, const fs::path& output, Transfer& transfer);
    void ExtractSdk(const fs::path& archive, const fs::path& stage, const std::string& version, const Transfer& transfer);
    fs::path InstallRelease(const Release& release, const fs::path& engines, Transfer& transfer,
                            const Download& fetch = DownloadRelease);
}
