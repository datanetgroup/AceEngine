#include "Releases.h"

#include "Executor.h"
#include "Installation.h"
#include "Json.h"

#include <algorithm>
#include <array>
#include <charconv>
#include <chrono>
#include <optional>
#include <stdexcept>
#include <variant>

namespace Ace::Hub
{
    namespace
    {
        using AssetTools::Json;
        using Version = std::array<std::uint32_t, 3>;
        constexpr std::uint32_t ArchiveLimit = 2u * 1024 * 1024 * 1024 - 1;

        std::optional<Version> ParseVersion(std::string_view text)
        {
            Version result{};
            for (size_t i = 0; i < result.size(); ++i)
            {
                const auto part = text.substr(0, text.find('.'));
                if (part.empty() || (part.size() > 1 && part.front() == '0'))
                    return {};
                const auto end = part.data() + part.size();
                const auto parsed = std::from_chars(part.data(), end, result[i]);
                if (parsed.ec != std::errc{} || parsed.ptr != end)
                    return {};
                if (part.size() == text.size())
                    return i + 1 == result.size() ? std::optional(result) : std::nullopt;
                text.remove_prefix(part.size() + 1);
            }
            return {};
        }

        bool Valid(const Release& release)
        {
            return ParseVersion(release.version) && (release.tag == release.version || release.tag == "v" + release.version)
                && Build::IsDigest(release.digest) && release.bytes && release.bytes <= ArchiveLimit;
        }

        std::optional<Release> ReadRelease(const Json& item)
        {
            const auto draft = std::get_if<bool>(&item.At("draft").value);
            const auto preview = std::get_if<bool>(&item.At("prerelease").value);
            if (!draft || *draft || !preview)
                return {};
            Release result;
            result.prerelease = *preview;
            result.tag = item.At("tag_name").String();
            result.version = result.tag.substr(result.tag.starts_with('v') ? 1 : 0);
            if (!ParseVersion(result.version))
                return {};
            for (const auto& asset : item.At("assets").Items())
            {
                if (asset.At("name").String() != result.FileName() || asset.At("state").String() != "uploaded")
                    continue;
                const auto hash = asset.At("digest").String();
                if (!hash.starts_with("sha256:") || !result.digest.empty())
                    return {};
                result.digest = hash.substr(7);
                result.bytes = asset.At("size").Uint();
            }
            if (!Valid(result))
                return {};
            return result;
        }

        struct Staging
        {
            fs::path path;
            Staging(const Staging&) = delete;
            Staging& operator=(const Staging&) = delete;

            explicit Staging(const fs::path& engines)
            {
                fs::create_directories(engines);
                const auto id = std::chrono::steady_clock::now().time_since_epoch().count();
                path = engines / (".download-" + std::to_string(id));
                if (!fs::create_directory(path))
                    throw std::runtime_error("Cannot reserve a new SDK download folder.");
            }

            ~Staging()
            {
                std::error_code ignored;
                fs::remove_all(path, ignored);
            }
        };
    }

    std::string Release::FileName() const
    {
        return "Ace-" + version + "-Windows-x64.zip";
    }

    void Transfer::Check() const
    {
        if (cancelled)
            throw std::runtime_error("Cancelled.");
    }

    void AppendReleases(Releases& releases, std::string_view page)
    {
        const auto data = Json::Parse(page);
        for (const auto& item : data.Items())
        {
            try
            {
                if (auto sdk = ReadRelease(item))
                {
                    const auto previous = std::ranges::find(releases, sdk->version, &Release::version);
                    if (previous == releases.end())
                        releases.push_back(std::move(*sdk));
                    // Both tags share an install path. Prefer a stable SDK,
                    // then the v-prefixed tag within the same channel.
                    else if (previous->prerelease != sdk->prerelease ? !sdk->prerelease : sdk->tag.starts_with('v'))
                        *previous = std::move(*sdk);
                }
            }
            catch (const std::invalid_argument&) { /* Skip malformed or incomplete releases independently. */ }
        }
        std::ranges::sort(releases, std::greater{}, [](const Release& sdk) { return ParseVersion(sdk.version); });
    }

    fs::path InstallRelease(const Release& release, const fs::path& engines, Transfer& transfer, const Download& fetch)
    {
        transfer.Check();
        if (!Valid(release))
            throw std::runtime_error("Invalid release metadata. Refresh the release list.");
        const auto target = engines / release.version;
        if (fs::exists(target))
            throw std::runtime_error("The installation folder already exists. Use Add engine or move the folder first.");
        const Staging staging(engines);
        const auto archive = staging.path / release.FileName();
        transfer.phase = Phase::Downloading;
        fetch(release, archive, transfer);
        transfer.Check();
        transfer.phase = Phase::Hashing;
        if (fs::file_size(archive) != release.bytes || Build::HashFile(archive) != release.digest)
            throw std::runtime_error("The download failed its size or SHA-256 check. Refresh and retry.");
        transfer.Check();
        transfer.phase = Phase::Extracting;
        ExtractSdk(archive, staging.path, release.version, transfer);
        transfer.Check();
        transfer.phase = Phase::Verifying;
        const auto root = staging.path / ("Ace-" + release.version);
        if (Build::EngineVersion(root) != release.version)
            throw std::runtime_error("The SDK version does not match the release tag.");
        Build::VerifyInventory(root, Build::OpenInventory(root));
        transfer.Check();
        // Keep the entire partial tree out of discovery. Publish only after
        // all files pass verification, refusing even a concurrent install.
        Build::Publish(root, target);
        return target;
    }
}
