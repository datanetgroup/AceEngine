#include <AssetTools/Content.h>
#include "Import.h"
#include "Json.h"

#include <Core/Path.h>

#include <algorithm>
#include <cctype>
#include <fstream>
#include <stdexcept>

namespace Ace::AssetTools
{
    namespace
    {
        Assets::Bytes ReadSource(const fs::path& path)
        {
            std::ifstream input(path, std::ios::ate | std::ios::binary);
            const auto length = input.tellg();
            if (!input || length <= 0 || length > 64 * 1024 * 1024)
                throw std::invalid_argument("Missing, empty or oversized asset " + path.filename().string());
            Assets::Bytes bytes(static_cast<std::size_t>(length));
            input.seekg(0);
            if (!input.read(reinterpret_cast<char*>(bytes.data()), length))
                throw std::runtime_error("Cannot read asset " + path.filename().string());
            return bytes;
        }

        std::string Utf8(const fs::path& path)
        {
            const auto text = path.generic_u8string();
            return {text.begin(), text.end()};
        }

        std::string Extension(const fs::path& path)
        {
            auto ext = Utf8(path.extension());
            std::ranges::transform(ext, ext.begin(), [](unsigned char ch) { return char(std::tolower(ch)); });
            if (ext != ".gltf" && ext != ".obj" && ext != ".png" && ext != ".tga")
                throw std::invalid_argument("Choose a static .gltf or .obj mesh, or a .png or .tga texture");
            return ext;
        }

        fs::path Dependency(const fs::path& root, const std::string& uri)
        {
            const fs::path relative(std::u8string(uri.begin(), uri.end()));
            if (uri.empty() || uri.size() > 128 || uri.find_first_of("\\:*?") != uri.npos || uri.find('\0') != uri.npos
                || relative.has_root_path() || std::ranges::find(relative, "..") != relative.end()
                || Extension(relative) != ".png" || !Within(root / relative, root))
                throw std::invalid_argument("Expect a relative PNG inside the glTF source folder");
            return root / relative;
        }
    }

    void Content::Source(Entry& entry, Assets::Bytes bytes)
    {
        const auto ext = entry.path.substr(entry.path.rfind('.'));
        entry.recipe.source = fs::path("Sources") / (Digest(bytes) + ext);
        pending.try_emplace(entry.recipe.source, std::move(bytes));
    }

    Content::Id Content::Texture(const std::string& path, Assets::Bytes bytes, Id replace, bool dependency)
    {
        if (!replace)
        {
            for (const auto& [id, entry] : entries)
            {
                if (entry.path != path)
                    continue;
                if (dependency && entry.recipe.kind == Kind::Texture && entry.recipe.source.stem() == Digest(bytes))
                    return id;
                throw std::invalid_argument(path + " already exists. Select it and use Reimport.");
            }
        }
        Entry entry;
        entry.path = path;
        entry.recipe.id = replace ? replace : next++;
        entry.recipe.kind = Kind::Texture;
        if (replace)
            entry.collections = At(replace).collections;
        if (path.ends_with(".tga"))
            ImportTga(entry.recipe, bytes);
        else
            ImportImage(entry.recipe, bytes);
        Source(entry, std::move(bytes));
        const auto id = entry.recipe.id;
        entries[id] = std::move(entry);
        return id;
    }

    Content::Id Content::Add(const fs::path& source, std::string path, Id replace)
    {
        const auto ext = Extension(source);
        if (!path.ends_with(ext))
            throw std::invalid_argument("Reimport requires an asset of the same type");
        auto bytes = ReadSource(source);
        if (ext == ".png" || ext == ".tga")
            return Texture(path, std::move(bytes), replace, false);

        Entry entry;
        entry.path = std::move(path);
        auto& recipe = entry.recipe;
        recipe.id = replace ? replace : next++;
        recipe.kind = Kind::Model;
        const Entry* previous = replace ? &At(replace) : nullptr;
        if (previous)
        {
            entry.collections = previous->collections;
            entry.lods = previous->lods;
            entry.proxy = previous->proxy;
            recipe.materials = previous->recipe.materials;
        }
        if (ext == ".obj")
        {
            if (previous)
                recipe = previous->recipe;
            recipe.slots = ImportObj(recipe, bytes, true).slots;
        }
        else
            Gltf(entry, previous, source, bytes);
        Source(entry, std::move(bytes));
        const auto id = recipe.id;
        entries[id] = std::move(entry);
        return id;
    }

    void Content::Gltf(Entry& entry, const Entry* previous, const fs::path& source, const Assets::Bytes& bytes)
    {
        auto& recipe = entry.recipe;
        const auto file = Json::Parse({reinterpret_cast<const char*>(bytes.data()), bytes.size()});
        const auto prefix = entry.path.substr(0, entry.path.rfind('/') + 1);
        Id slot = 1;
        if (previous)
            for (const auto& [name, old] : previous->recipe.slots)
                slot = std::max(slot, old + 1);

        for (const auto& material : file.At("materials").Items())
        {
            const auto name = material.At("name").String();
            const auto key = previous && previous->recipe.slots.contains(name)
                ? previous->recipe.slots.at(name) : slot++;
            if (!recipe.slots.emplace(name, key).second)
                throw std::invalid_argument("Give each glTF material a unique name");
            const auto* binding = material.At("pbrMetallicRoughness").Find("baseColorTexture");
            if (!binding)
                continue;
            const auto& texture = file.At("textures").Index(binding->At("index").Uint());
            const auto uri = file.At("images").Index(texture.At("source").Uint()).At("uri").String();
            if (recipe.textures.contains(uri))
                continue;
            // A reimported mesh still points to a renamed or recolored project texture.
            if (previous && previous->recipe.textures.contains(uri))
                recipe.textures.emplace(uri, previous->recipe.textures.at(uri));
            else
            {
                const auto image = Dependency(source.parent_path(), uri);
                const auto label = prefix + Utf8(image.stem()) + ".png";
                recipe.textures.emplace(uri, Texture(label, ReadSource(image), 0, true));
            }
        }
        ImportGltf(recipe, bytes);
    }

    Content::Id Content::Import(const fs::path& source, const std::string& folder)
    {
        auto draft = *this;
        const auto label = (folder.empty() ? "" : folder + "/") + Utf8(source.stem()) + Extension(source);
        const auto id = draft.Add(fs::absolute(source), label);
        draft.Validate();
        *this = std::move(draft);
        return id;
    }

    Content::Id Content::Solid(const std::string& path, std::uint32_t color)
    {
        if (!path.ends_with(".png"))
            throw std::invalid_argument("Use a .png name for a solid texture");
        auto draft = *this;
        const auto id = draft.Texture(path, SolidPng(color), 0, false);
        draft.Validate();
        *this = std::move(draft);
        return id;
    }

    void Content::Replace(Id id, const fs::path& source)
    {
        auto draft = *this;
        draft.Add(fs::absolute(source), At(id).path, id);
        draft.Validate();
        *this = std::move(draft);
    }
}
