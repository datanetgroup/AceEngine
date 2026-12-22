#include <AssetTools/Content.h>
#include "Import.h"

#include <Core/Path.h>

#include <algorithm>
#include <cctype>
#include <fstream>
#include <iomanip>
#include <sstream>
#include <stdexcept>

namespace Ace::AssetTools
{
    namespace
    {
        constexpr std::size_t Limit = 4096;
        constexpr std::size_t MaxIndex = 8 * 1024 * 1024;

        void Check(bool good, const std::string& message)
        {
            if (!good)
                throw std::invalid_argument(message);
        }

        std::string Lower(std::string text)
        {
            std::ranges::transform(text, text.begin(), [](unsigned char ch) { return char(std::tolower(ch)); });
            return text;
        }

        void Label(const std::string& text)
        {
            Check(!text.empty() && text.size() <= 128 && std::ranges::none_of(text, [](unsigned char c) { return c < 32; }),
                "Expected a name with 1 to 128 printable characters");
        }

        std::string Parent(const std::string& path)
        {
            const auto slash = path.rfind('/');
            return slash == path.npos ? std::string{} : path.substr(0, slash);
        }

        void Path(const std::string& path)
        {
            Label(path);
            Check(path.front() != '/' && path.back() != '/' && path.find_first_of("\\:*?\"<>|") == path.npos,
                "Use a relative asset path with / between folders");
            std::istringstream parts(path);
            for (std::string part; std::getline(parts, part, '/');)
                Check(!part.empty() && part.front() != ' ' && part.back() != ' ' && part.back() != '.',
                    "Invalid folder or asset name");
        }

        std::string ReadIndex(const fs::path& directory)
        {
            const auto file = directory / "Library.aceassets";
            Check(!fs::is_symlink(file) && Within(file, directory), "Invalid asset index location");
            if (!fs::exists(file))
                return {};
            Check(fs::is_regular_file(file) && fs::file_size(file) <= MaxIndex, "Invalid asset index file");
            std::ifstream input(file, std::ios::binary);
            std::string data(std::istreambuf_iterator<char>{input}, {});
            Check(!input.bad() && !data.empty(), "Cannot read asset index");
            return data;
        }
    }

    Content Content::Open(const fs::path& root)
    {
        Content result;
        result.directory = fs::absolute(root).lexically_normal();
        Check(Within(result.directory, result.directory.parent_path()) && !fs::is_symlink(result.directory),
            "Asset library must be inside project content");
        result.stamp = ReadIndex(result.directory);
        if (result.stamp.empty())
            return result;
        std::istringstream input(result.stamp);
        std::string key, name, value;
        unsigned version{}, folderCount{}, count{}, saved{};
        Check(bool(input >> key >> version >> result.next >> folderCount >> count >> saved) && key == "AceContent"
            && version >= 1 && version <= 3 && folderCount <= Limit && count <= Limit && saved <= Limit,
            "Incompatible asset index");
        for (unsigned i = 0; i < folderCount; ++i)
            Check(bool(input >> key >> std::quoted(name)) && key == "folder" && result.folders.insert(name).second,
                "Invalid folder entry");
        for (unsigned i = 0; i < count; ++i)
        {
            Entry entry;
            auto& recipe = entry.recipe;
            unsigned slots{}, textures{}, collections{};
            Check(bool(input >> key >> recipe.id >> std::quoted(entry.path) >> std::quoted(value) >> slots
                >> textures >> collections) && (key == "mesh" || key == "texture") && slots <= Limit && textures <= Limit
                && collections <= Limit, "Invalid asset entry");
            recipe.kind = key == "mesh" ? Kind::Model : Kind::Texture;
            recipe.source = fs::path(value);
            Id id{};
            for (unsigned j = 0; j < slots; ++j)
                Check(bool(input >> key >> std::quoted(name) >> id) && key == "slot" && recipe.slots.emplace(name, id).second,
                    "Invalid material slot");
            for (unsigned j = 0; j < textures; ++j)
            {
                Check(bool(input >> key >> std::quoted(name) >> id) && key == "uses" && recipe.textures.emplace(name, id).second,
                    "Invalid texture link");
                if (version >= 2)
                {
                    unsigned cutoff{};
                    Check(bool(input >> cutoff) && cutoff <= 255, "Invalid texture alpha cutoff");
                    if (cutoff)
                        recipe.cutoffs.emplace(name, cutoff);
                }
            }
            for (unsigned j = 0; j < collections; ++j)
                Check(bool(input >> key >> std::quoted(name)) && key == "collection" && entry.collections.insert(name).second,
                    "Invalid collection");
            if (version >= 3 && recipe.kind == Kind::Model)
                recipe.materials = Materials::Library::Read(input);
            Check(result.entries.emplace(recipe.id, std::move(entry)).second, "Duplicate asset ID");
        }
        for (unsigned i = 0; i < saved; ++i)
            Check(bool(input >> key >> std::quoted(name) >> std::quoted(value)) && key == "search"
                && result.searches.emplace(name, value).second, "Invalid saved search");
        while (input >> key && key == "preview")
        {
            Id model{}, proxy{};
            unsigned levels{};
            Check(version >= 2 && bool(input >> model >> proxy >> levels) && result.entries.contains(model)
                && levels <= Limit && (levels || proxy), "Invalid mesh preview");
            auto& entry = result.entries.at(model);
            Check(!entry.proxy && entry.lods.empty(), "Duplicate mesh preview");
            entry.proxy = proxy;
            entry.lods.resize(levels);
            for (auto& level : entry.lods)
                Check(bool(input >> level), "Missing LOD mesh ID");
        }
        Check(input && key == "end" && (input >> std::ws).eof(), "Incomplete or trailing asset data");
        result.Validate();
        return result;
    }

    void Content::Validate() const
    {
        Check(next >= 1000001 && next <= 0xffffffff && entries.size() <= Limit && folders.size() <= Limit
            && searches.size() <= Limit, "Project asset limit exceeded");
        std::set<std::string> paths;
        std::map<Id, std::size_t> incoming;
        std::map<Id, std::set<Id>> previews;
        const auto add = [&](const std::string& path) {
            Path(path);
            const auto parent = Parent(path);
            Check(parent.empty() || folders.contains(parent), "Create folder " + parent + " first");
            Check(paths.insert(Lower(path)).second, "A folder or asset named " + path + " already exists");
        };
        for (const auto& path : folders)
            add(path);
        for (const auto& [id, entry] : entries)
        {
            const auto& recipe = entry.recipe;
            const auto mesh = recipe.kind == Kind::Model;
            add(entry.path);
            const auto ext = recipe.source.extension().string();
            Check(id >= 1000001 && id < next && id == recipe.id && entry.path.ends_with(ext),
                "Keep the original asset extension");
            const auto stem = recipe.source.stem().string();
            Check(recipe.source.parent_path() == "Sources" && (mesh ? ext == ".gltf" || ext == ".obj"
                : ext == ".png" || ext == ".tga")
                && stem.size() == 64 && stem.find_first_not_of("0123456789abcdef") == stem.npos,
                "Invalid asset source name");
            Check(recipe.slots.size() <= Limit && recipe.textures.size() <= Limit && entry.collections.size() <= Limit,
                "Oversized asset entry");
            Check(mesh ? !recipe.slots.empty() : recipe.slots.empty() && recipe.textures.empty(), "Invalid asset dependencies");
            Check(mesh || (recipe.materials.graphs.empty() && recipe.materials.slots.empty()),
                "Only meshes can have material graphs");
            for (const auto& [slot, finish] : recipe.materials.Compile())
                Check(recipe.slots.contains(slot), "Missing material instance slot " + slot);
            if (!entry.lods.empty() || entry.proxy)
            {
                Check(mesh && entry.lods.size() <= Limit, "Invalid mesh previews");
                auto& links = previews[id];
                for (const auto lod : entry.lods)
                    Check(links.insert(lod).second, "Duplicate LOD mesh");
                if (entry.proxy)
                    links.insert(entry.proxy);
                for (const auto link : links)
                {
                    Check(entries.contains(link) && At(link).recipe.kind == Kind::Model && id != link,
                        "A preview requires another project mesh");
                    ++incoming[link];
                }
            }
            std::set<Id> slots;
            for (const auto& [slot, key] : recipe.slots)
            {
                Label(slot);
                Check(key && slots.insert(key).second, "Duplicate or missing material slot");
            }
            for (const auto& [uri, texture] : recipe.textures)
            {
                Label(uri);
                Check(ext != ".obj" || recipe.slots.contains(uri), "Missing OBJ material slot " + uri);
                Check(entries.contains(texture) && At(texture).recipe.kind == Kind::Texture, "Broken texture link " + uri);
            }
            for (const auto& [name, cutoff] : recipe.cutoffs)
                Check(ext == ".obj" && recipe.textures.contains(name) && cutoff && cutoff <= 255,
                    "Invalid texture mask on " + name);
            for (const auto& collection : entry.collections)
                Label(collection);
        }
        // Keep the preview links acyclic so every comparison can be detached or removed.
        std::vector<Id> ready;
        for (const auto& [id, links] : previews)
            if (!incoming.contains(id))
                ready.push_back(id);
        while (!ready.empty())
        {
            const auto id = ready.back();
            ready.pop_back();
            for (const auto link : previews.at(id))
                if (!--incoming.at(link) && previews.contains(link))
                    ready.push_back(link);
            previews.erase(id);
        }
        Check(previews.empty(), "The mesh preview links would form a cycle");
        for (const auto& [name, filter] : searches)
        {
            Label(name);
            Label(filter);
        }
    }

    void Content::Save()
    {
        Validate();
        std::ostringstream data;
        const bool materials = std::ranges::any_of(entries, [](const auto& item) {
            return !item.second.recipe.materials.graphs.empty();
        });
        const bool extended = materials || std::ranges::any_of(entries, [](const auto& item) {
            const auto& entry = item.second;
            return entry.path.ends_with(".obj") || entry.path.ends_with(".tga") || entry.proxy || !entry.lods.empty();
        });
        data << "AceContent " << (materials ? 3 : extended ? 2 : 1) << ' ' << next << ' ' << folders.size()
             << ' ' << entries.size() << ' ' << searches.size() << '\n';
        for (const auto& folder : folders)
            data << "folder " << std::quoted(folder) << '\n';
        for (const auto& [id, entry] : entries)
        {
            const auto& recipe = entry.recipe;
            data << (recipe.kind == Kind::Model ? "mesh " : "texture ") << id << ' ' << std::quoted(entry.path)
                << ' ' << std::quoted(recipe.source.generic_string()) << ' ' << recipe.slots.size()
                << ' ' << recipe.textures.size() << ' ' << entry.collections.size() << '\n';
            for (const auto& [slot, key] : recipe.slots)
                data << "slot " << std::quoted(slot) << ' ' << key << '\n';
            for (const auto& [uri, texture] : recipe.textures)
            {
                data << "uses " << std::quoted(uri) << ' ' << texture;
                if (extended)
                    data << ' ' << (recipe.cutoffs.contains(uri) ? recipe.cutoffs.at(uri) : 0u);
                data << '\n';
            }
            for (const auto& collection : entry.collections)
                data << "collection " << std::quoted(collection) << '\n';
            if (materials && recipe.kind == Kind::Model)
                recipe.materials.Write(data);
        }
        for (const auto& [name, filter] : searches)
            data << "search " << std::quoted(name) << ' ' << std::quoted(filter) << '\n';
        for (const auto& [id, entry] : entries)
        {
            if (!entry.proxy && entry.lods.empty())
                continue;
            data << "preview " << id << ' ' << entry.proxy << ' ' << entry.lods.size();
            for (const auto lod : entry.lods)
                data << ' ' << lod;
            data << '\n';
        }
        data << "end\n";
        auto text = data.str();
        Check(text.size() <= MaxIndex, "Asset index too large");
        Check(ReadIndex(directory) == stamp, "Asset library changed on disk. Reload before editing.");
        WriteSources();
        Publish(directory / "Library.aceassets", Assets::Bytes(text.begin(), text.end()));
        stamp = std::move(text);
        pending.clear();
    }

    std::set<Content::Id> Content::Uses(Id id) const
    {
        const auto& entry = At(id);
        std::set<Id> result(entry.lods.begin(), entry.lods.end());
        if (entry.proxy)
            result.insert(entry.proxy);
        for (const auto& [uri, texture] : entry.recipe.textures)
            result.insert(texture);
        return result;
    }

    bool Entry::References(Assets::Id id) const
    {
        return id && (proxy == id || std::ranges::find(lods, id) != lods.end()
            || std::ranges::any_of(recipe.textures, [id](const auto& pair) { return pair.second == id; }));
    }

    std::set<Content::Id> Content::UsedBy(Id id) const
    {
        std::set<Id> result;
        for (const auto& [other, entry] : entries)
            if (entry.References(id))
                result.insert(other);
        return result;
    }

    std::vector<Content::Id> Content::Find(const std::string& folder, const std::string& filter,
                                          const std::string& collection) const
    {
        std::vector<Id> result;
        std::vector<std::string> terms;
        std::istringstream query(Lower(filter));
        for (std::string word; query >> word;)
            terms.push_back(word);
        for (const auto& [id, entry] : entries)
        {
            if ((!folder.empty() && !entry.path.starts_with(folder + "/"))
                || (!collection.empty() && !entry.collections.contains(collection)))
                continue;
            const auto path = Lower(entry.path);
            if (std::ranges::all_of(terms, [&](const std::string& term) {
                if (term.starts_with("type:"))
                    return term == (entry.recipe.kind == Kind::Model ? "type:mesh" : "type:texture");
                if (term.starts_with('#'))
                    return term == "#" + std::to_string(id);
                return path.find(term) != path.npos;
            }))
                result.push_back(id);
        }
        std::ranges::sort(result, {}, [&](Id id) { return Lower(At(id).path); });
        return result;
    }

    void Content::AddFolder(const std::string& path)
    {
        Path(path);
        auto draft = *this;
        for (auto end = path.find('/'); end != path.npos; end = path.find('/', end + 1))
            draft.folders.insert(path.substr(0, end));
        Check(draft.folders.insert(path).second, "Folder already exists");
        draft.Validate();
        *this = std::move(draft);
    }

    void Content::Move(Id id, const std::string& path)
    {
        auto draft = *this;
        draft.entries.at(id).path = path;
        draft.Validate();
        *this = std::move(draft);
    }

    void Content::BindTexture(Id model, const std::string& slot, Id texture, std::uint32_t cutoff)
    {
        auto draft = *this;
        auto& recipe = draft.entries.at(model).recipe;
        Check(recipe.source.extension() == ".obj" && recipe.slots.contains(slot), "Select an OBJ material slot");
        Check(!cutoff || texture, "An alpha mask requires a texture");
        if (texture)
            recipe.textures[slot] = texture;
        else
            recipe.textures.erase(slot);
        if (cutoff)
            recipe.cutoffs[slot] = cutoff;
        else
            recipe.cutoffs.erase(slot);
        draft.Validate();
        *this = std::move(draft);
    }

    void Content::SetPreviews(Id model, std::vector<Id> lods, Id proxy)
    {
        auto draft = *this;
        auto& entry = draft.entries.at(model);
        Check(entry.recipe.kind == Kind::Model, "Select a mesh for comparison");
        entry.lods = std::move(lods);
        entry.proxy = proxy;
        draft.Validate();
        *this = std::move(draft);
    }

    void Content::SetMaterials(Id model, Materials::Library materials)
    {
        auto draft = *this;
        auto& recipe = draft.entries.at(model).recipe;
        Check(recipe.kind == Kind::Model, "Select a project mesh");
        recipe.materials = std::move(materials);
        draft.Validate();
        *this = std::move(draft);
    }

    void Content::RestoreRevision(const Entry& revision)
    {
        auto draft = *this;
        auto& current = draft.entries.at(revision.recipe.id);
        Check(current.recipe.kind == revision.recipe.kind
            && current.recipe.source.extension() == revision.recipe.source.extension()
            && current.recipe.scale == revision.recipe.scale, "Incompatible asset revision");
        current.recipe = revision.recipe;
        current.lods = revision.lods;
        current.proxy = revision.proxy;
        draft.Validate();
        *this = std::move(draft);
    }

    void Content::Collect(Id id, const std::string& name)
    {
        Label(name);
        auto& list = entries.at(id).collections;
        if (!list.erase(name))
        {
            Check(list.size() < Limit, "Too many collections");
            list.insert(name);
        }
    }

    void Content::SaveSearch(const std::string& name, const std::string& filter)
    {
        Label(name);
        Label(filter);
        Check(searches.size() < Limit || searches.contains(name), "Too many searches");
        searches[name] = filter;
    }

    void Content::Remove(Id id)
    {
        std::string names;
        for (const auto other : UsedBy(id))
            names += (names.empty() ? "" : ", ") + At(other).path;
        Check(names.empty(), "Used by " + names);
        Check(entries.erase(id) == 1, "Select an asset first");
    }

    void Content::WriteSources() const
    {
        for (const auto& [relative, bytes] : pending)
        {
            const auto file = directory / relative;
            Check(Within(file, directory) && !fs::is_symlink(file), "Invalid asset source location");
            if (!fs::exists(file))
                Publish(file, bytes);
            else
            {
                std::ifstream in(file, std::ios::binary);
                Check(fs::file_size(file) == bytes.size()
                    && std::equal(bytes.begin(), bytes.end(), std::istreambuf_iterator<char>{in},
                        std::istreambuf_iterator<char>{}, [](auto a, char b) { return a == std::uint8_t(b); }),
                    "Stored asset has been modified " + relative.string());
            }
        }
    }

    Result Content::Build(const fs::path& cache, const std::optional<std::set<Id>>& roots) const
    {
        Validate();
        Catalog catalog;
        catalog.root = directory;
        for (const auto& [id, entry] : entries)
        {
            if (roots && !roots->contains(id))
                continue;
            catalog.assets.emplace(id, entry.recipe);
            // Comparison meshes remain editor metadata. Runtime roots pull in only their surfaces.
            for (const auto& [name, linked] : entry.recipe.textures)
                catalog.assets.emplace(linked, At(linked).recipe);
        }
        if (catalog.assets.empty())
            return {};
        WriteSources();
        return Cook(catalog, cache, cache / (roots ? "Runtime.acepack" : "Library.acepack"), Scope::Library);
    }
}
