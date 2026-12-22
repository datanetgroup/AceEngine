#pragma once

#include <Assets/Package.h>
#include <AssetTools/Materials.h>

#include <filesystem>
#include <map>
#include <string>

namespace Ace::AssetTools
{
    namespace fs = std::filesystem;

    enum class Kind { Model, Texture };

    struct Recipe
    {
        Assets::Id id{};
        Kind kind{};
        fs::path source;
        float scale = 1;
        // glTF textures use image URIs. OBJ textures and optional cutoffs use slot names.
        std::map<std::string, Assets::Id> slots, textures;
        std::map<std::string, std::uint32_t> cutoffs;
        Materials::Library materials{};
        bool operator==(const Recipe&) const = default;
    };

    struct Catalog
    {
        fs::path root;
        std::map<Assets::Id, Recipe> assets;
        std::vector<Assets::Placement> placements;
    };

    struct Action
    {
        Assets::Id id{};
        std::string key;
        bool rebuilt{};
    };

    struct Result
    {
        Assets::Package package;
        std::vector<Action> actions;
        bool changed{};
    };

    void Publish(const fs::path& path, const Assets::Bytes& bytes);
    Catalog ReadCatalog(const fs::path& path);
    // Library cooks verify immutable source names and include unplaced assets.
    // Ordinary catalogs import reachable recipes. Cache and output never contain
    // absolute source paths. An unsuccessful cook preserves the last package.
    enum class Scope { Placed, Library };
    Result Cook(const Catalog& catalog, const fs::path& cache, const fs::path& output, Scope scope = Scope::Placed);
}
