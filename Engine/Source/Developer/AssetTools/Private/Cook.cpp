#include "Import.h"
#include "Json.h"
#include <Core/Path.h>

#include <algorithm>
#include <bit>
#include <fstream>
#include <iomanip>
#include <optional>
#include <set>
#include <sstream>
#include <stdexcept>

namespace Ace::AssetTools
{
    namespace
    {
        using Assets::Bytes;
        using Assets::Id;
        constexpr std::string_view Converter = "AceCook/1 Windows-x64";

        Bytes Read(const fs::path& path, std::size_t limit = 256 * 1024 * 1024)
        {
            std::ifstream input(path, std::ios::ate | std::ios::binary);
            const auto length = input.tellg();
            if (!input || length <= 0 || length > std::streamoff(limit))
                throw std::runtime_error("Missing, empty or oversized file " + path.string());
            Bytes bytes(static_cast<std::size_t>(length));
            input.seekg(0);
            if (!input.read(reinterpret_cast<char*>(bytes.data()), length))
                throw std::runtime_error("Short read " + path.string());
            return bytes;
        }

        fs::path Source(const fs::path& root, const fs::path& relative)
        {
            if (relative.empty() || relative.has_root_path() || relative.has_root_directory()
                || relative.string().find_first_of(":*?") != std::string::npos
                || relative.string().find('\0') != std::string::npos
                || std::ranges::find(relative, "..") != relative.end())
                throw std::invalid_argument("Invalid relative source " + relative.string());
            const auto base = ResolvedPath(root);
            const auto full = ResolvedPath(base / relative);
            const auto inside = full.lexically_relative(base);
            if (inside.empty() || *inside.begin() == "..")
                throw std::invalid_argument("Source outside content directory " + relative.string());
            return full;
        }

        void Fields(const Json& item, std::initializer_list<std::string_view> allowed)
        {
            for (const auto& [name, field] : item.Fields())
                if (std::ranges::find(allowed, name) == allowed.end())
                    throw std::invalid_argument("Unknown recipe field " + name);
        }

        Scene::Vec3 Vector(const Json& item, const char* name, Scene::Vec3 fallback)
        {
            const auto* field = item.Find(name);
            if (!field)
                return fallback;
            if (field->Items().size() != 3)
                throw std::invalid_argument(std::string("Expected three numbers for ") + name);
            return {field->Index(0).Number(), field->Index(1).Number(), field->Index(2).Number()};
        }

        Recipe Parse(const Json& entry)
        {
            Recipe recipe;
            recipe.id = entry.At("id").Uint();
            const auto path = entry.At("source").String();
            if (path.find('\0') != path.npos)
                throw std::invalid_argument("Null in source path");
            recipe.source = fs::path(std::u8string(path.begin(), path.end()));
            const auto kind = entry.At("kind").String();
            if (kind == "model")
            {
                Fields(entry, {"id", "kind", "source", "scale", "slots", "textures", "cutoffs"});
                recipe.scale = entry.At("scale").Number();
                const auto ext = recipe.source.extension();
                if ((ext != ".gltf" && ext != ".obj") || recipe.scale <= 0)
                    throw std::invalid_argument("Expected a glTF or OBJ model with positive scale " + path);
                for (const auto& [name, value] : entry.At("slots").Fields())
                    recipe.slots.emplace(name, value.Uint());
                if (const auto* textures = entry.Find("textures"))
                    for (const auto& [name, value] : textures->Fields())
                        recipe.textures.emplace(name, value.Uint());
                if (const auto* cutoffs = entry.Find("cutoffs"))
                {
                    if (ext != ".obj")
                        throw std::invalid_argument("Only OBJ recipes accept alpha cutoffs");
                    for (const auto& [name, value] : cutoffs->Fields())
                        recipe.cutoffs.emplace(name, value.Uint());
                }
            }
            else if (kind == "texture")
            {
                Fields(entry, {"id", "kind", "source", "encoding"});
                recipe.kind = Kind::Texture;
                const auto ext = recipe.source.extension();
                if ((ext != ".png" && ext != ".tga") || entry.At("encoding").String() != "srgb")
                    throw std::invalid_argument("Expected an sRGB PNG or TGA " + path);
            }
            else
                throw std::invalid_argument("Unknown asset kind " + kind);
            return recipe;
        }

        Assets::Placement Place(const Json& entry)
        {
            Fields(entry, {"id", "model", "position", "rotation", "scale", "footprintCm"});
            Assets::Placement placement;
            placement.id = entry.At("id").Uint();
            placement.model = entry.At("model").Uint();
            placement.transform = Scene::Transform::Local(Vector(entry, "position", {}),
                Vector(entry, "rotation", {}), Vector(entry, "scale", {1, 1, 1}));
            if (const auto* footprint = entry.Find("footprintCm"))
            {
                if (footprint->Items().size() != 2)
                    throw std::invalid_argument("Expected width and depth for footprintCm");
                placement.widthCm = footprint->Index(0).Uint();
                placement.depthCm = footprint->Index(1).Uint();
            }
            return placement;
        }

        template<class T>
        T Cached(const Recipe& recipe, const fs::path& path, const std::string& key, Result& result,
                 auto decode, auto import)
        {
            if (fs::is_regular_file(path))
            {
                std::optional<T> value;
                try
                {
                    value.emplace(decode(Read(path)));
                }
                catch (const std::invalid_argument&) {}
                catch (const std::runtime_error&) {}
                if (value && value->id == recipe.id)
                {
                    result.actions.push_back({recipe.id, key, false});
                    return std::move(*value);
                }
            }
            auto value = import();
            Publish(path, Assets::Encode(value));
            result.actions.push_back({recipe.id, key, true});
            return value;
        }

        class Builder
        {
        public:
            Builder(const Catalog& source, const fs::path& folder) : catalog(source), cache(folder) {}

            Result Run(const fs::path& output, Scope scope)
            {
                if (output.extension() != ".acepack" || cache.empty())
                    throw std::invalid_argument("Set a cache folder and an .acepack output");
                if (catalog.placements.empty() && scope == Scope::Placed)
                    throw std::invalid_argument("Catalog has no placements");
                for (const auto& [id, recipe] : catalog.assets)
                {
                    if (id != recipe.id || !id)
                        throw std::invalid_argument("Inconsistent recipe ID");
                    if (Source(catalog.root, recipe.source) == ResolvedPath(output))
                        throw std::invalid_argument("Output overlaps a source file");
                }
                library = scope == Scope::Library;
                result.package.placements = catalog.placements;
                for (const auto& placement : catalog.placements)
                    Resolve(placement.model, Kind::Model);
                if (scope == Scope::Library)
                    for (const auto& [id, recipe] : catalog.assets)
                        Resolve(id, recipe.kind);
                auto bytes = Assets::Encode(result.package);
                result.changed = !fs::is_regular_file(output) || fs::file_size(output) != bytes.size() || Read(output) != bytes;
                if (result.changed)
                {
                    // Only replace an existing package of this format.
                    if (fs::exists(output))
                    {
                        std::ifstream existing(output, std::ios::binary);
                        char magic[4]{};
                        if (!existing.read(magic, 4) || std::string_view(magic, 4) != "ACEA")
                            throw std::invalid_argument("Refusing to overwrite an unrelated file " + output.string());
                    }
                    Publish(output, bytes);
                }
                return std::move(result);
            }

        private:
            const Catalog& catalog;
            fs::path cache;
            Result result;
            bool library{};
            std::map<Id, std::string> keys;

            std::string Resolve(Id id, Kind expected)
            {
                const auto it = catalog.assets.find(id);
                if (it == catalog.assets.end() || it->second.kind != expected)
                    throw std::invalid_argument("Missing or incompatible recipe for ID " + std::to_string(id));
                if (const auto key = keys.find(id); key != keys.end())
                    return key->second;
                const auto& recipe = it->second;
                try
                {
                    auto source = Read(Source(catalog.root, recipe.source), 64 * 1024 * 1024);
                    const auto digest = Digest(source);
                    if (library && recipe.source.stem() != digest)
                        throw std::invalid_argument("Stored source modified outside the asset library");
                    std::ostringstream settings;
                    const auto materials = recipe.materials.Compile();
                    const auto ext = recipe.source.extension();
                    settings.imbue(std::locale::classic());
                    settings << Converter << ' ' << Assets::Schema << ' ' << id << ' ' << digest;
                    if (recipe.kind == Kind::Model)
                    {
                        if (ext != ".obj" && (ext != ".gltf" || !recipe.cutoffs.empty()))
                            throw std::invalid_argument("Invalid model format or alpha cutoffs");
                        settings << (ext == ".obj" ? " obj/1 " : " gltf ") << std::bit_cast<std::uint32_t>(recipe.scale);
                        for (const auto& [name, slot] : recipe.slots)
                            settings << " slot " << std::quoted(name) << ' ' << slot;
                        for (const auto& [name, texture] : recipe.textures)
                            settings << " texture " << std::quoted(name) << ' ' << Resolve(texture, Kind::Texture);
                        for (const auto& [name, cutoff] : recipe.cutoffs)
                            settings << " cutoff " << std::quoted(name) << ' ' << cutoff;
                        for (const auto& [name, compiled] : materials)
                        {
                            if (!recipe.slots.contains(name))
                                throw std::invalid_argument("Missing material instance slot " + name);
                            // Only a changed shader variant or uniform value invalidates the mesh.
                            const auto& finish = compiled.finish;
                            settings << " pbr/1 " << std::quoted(name) << ' ' << compiled.color << ' ' << compiled.cutoff
                                << ' ' << int(finish.shading) << ' ' << finish.metallic << ' ' << finish.roughness
                                << ' ' << finish.opacity << ' ' << finish.emission;
                        }
                    }
                    else
                    {
                        if (ext != ".png" && ext != ".tga")
                            throw std::invalid_argument("Invalid texture format");
                        settings << (ext == ".tga" ? " tga/1 srgb straight" : " png srgb straight");
                    }
                    const auto identity = settings.str();
                    const auto key = Digest(Bytes(identity.begin(), identity.end()));
                    const auto path = cache / (key + ".acedata");
                    if (recipe.kind == Kind::Model)
                    {
                        result.package.models.push_back(Cached<Assets::Model>(recipe, path, key, result,
                            Assets::DecodeModel, [&] {
                                auto mesh = ext == ".obj" ? ImportObj(recipe, source).model : ImportGltf(recipe, source);
                                for (const auto& [name, compiled] : materials)
                                {
                                    const auto slot = recipe.slots.at(name);
                                    const auto surface = std::ranges::find(mesh.materials, slot, &Assets::Material::slot);
                                    if (surface == mesh.materials.end())
                                        throw std::invalid_argument("Unknown material slot " + name);
                                    surface->color = compiled.color;
                                    surface->finish = compiled.finish;
                                    surface->cutoff = compiled.cutoff;
                                }
                                return mesh;
                            }));
                    }
                    else
                    {
                        result.package.textures.push_back(Cached<Assets::Texture>(recipe, path, key, result,
                            Assets::DecodeTexture, [&] {
                                return ext == ".tga" ? ImportTga(recipe, source) : ImportImage(recipe, source);
                            }));
                    }
                    keys.emplace(id, key);
                    return key;
                }
                catch (const std::exception& error)
                {
                    throw std::runtime_error("Asset " + std::to_string(id) + " " + recipe.source.string()
                        + " -> " + error.what());
                }
            }
        };
    }

    Catalog ReadCatalog(const fs::path& path)
    {
        try
        {
            const auto bytes = Read(path, 8 * 1024 * 1024);
            const auto file = Json::Parse({reinterpret_cast<const char*>(bytes.data()), bytes.size()});
            Fields(file, {"schema", "assets", "placements"});
            if (file.At("schema").Uint() != 1)
                throw std::invalid_argument("Unsupported catalog schema");
            Catalog catalog;
            catalog.root = fs::absolute(path).parent_path();
            for (const auto& entry : file.At("assets").Items())
            {
                auto recipe = Parse(entry);
                Source(catalog.root, recipe.source);
                const auto id = recipe.id;
                if (!id || !catalog.assets.emplace(id, std::move(recipe)).second)
                    throw std::invalid_argument("Invalid or duplicate asset ID " + std::to_string(id));
            }
            for (const auto& entry : file.At("placements").Items())
                catalog.placements.push_back(Place(entry));
            return catalog;
        }
        catch (const std::exception& error)
        {
            throw std::runtime_error(path.string() + " - " + error.what());
        }
    }

    Result Cook(const Catalog& catalog, const fs::path& cache, const fs::path& output, Scope scope)
    {
        return Builder(catalog, cache).Run(output, scope);
    }
}
