#pragma once

#include <AssetTools/Cook.h>

#include <optional>
#include <set>

namespace Ace::AssetTools
{
    struct Entry
    {
        std::string path; // Logical path. A rename never changes the stable ID.
        Recipe recipe;
        std::set<std::string> collections;
        // Optional meshes for comparison at the same local origin in the editor.
        std::vector<Assets::Id> lods;
        Assets::Id proxy{};
        bool References(Assets::Id id) const;
    };

    // Edit a copy, validate it with Build, then publish the index with Save.
    // Source blobs are immutable and may be shared across imports or revisions.
    class Content
    {
    public:
        using Id = Assets::Id;
        static Content Open(const fs::path& root);
        const auto& Entries() const { return entries; }
        const auto& Folders() const { return folders; }
        const auto& Searches() const { return searches; }
        const Entry& At(Id id) const { return entries.at(id); }
        std::set<Id> Uses(Id id) const;
        std::set<Id> UsedBy(Id id) const;
        std::vector<Id> Find(const std::string& folder, const std::string& filter,
                             const std::string& collection = {}) const;
        void AddFolder(const std::string& path);
        void Move(Id id, const std::string& path);
        void Collect(Id id, const std::string& name);
        void SaveSearch(const std::string& name, const std::string& filter);
        Id Import(const fs::path& source, const std::string& folder = {});
        Id Solid(const std::string& path, std::uint32_t color);
        // Choose a project texture for an OBJ surface. Zero clears the binding.
        void BindTexture(Id model, const std::string& slot, Id texture, std::uint32_t cutoff = 0);
        void SetPreviews(Id model, std::vector<Id> lods, Id proxy);
        void SetMaterials(Id model, Materials::Library materials);
        // Restore imported data and links while keeping the current path and collections.
        void RestoreRevision(const Entry& revision);
        void Replace(Id id, const fs::path& source);
        void Remove(Id id);
        // No roots means every asset, including standalone texture thumbnails.
        Result Build(const fs::path& cache, const std::optional<std::set<Id>>& roots = {}) const;
        void Save();

    private:
        fs::path directory;
        std::string stamp;
        Id next = 1000001;
        std::set<std::string> folders;
        std::map<Id, Entry> entries;
        std::map<std::string, std::string> searches;
        std::map<fs::path, Assets::Bytes> pending;
        void Validate() const;
        void WriteSources() const;
        Id Add(const fs::path& source, std::string path, Id replace = 0);
        void Gltf(Entry& entry, const Entry* previous, const fs::path& source, const Assets::Bytes& bytes);
        Id Texture(const std::string& path, Assets::Bytes bytes, Id replace, bool dependency);
        void Source(Entry& entry, Assets::Bytes bytes);
    };
}
