#include "Import.h"
#include "Json.h"

#include <algorithm>
#include <array>
#include <bit>
#include <cmath>
#include <cstring>
#include <set>
#include <stdexcept>
#include <tuple>

namespace Ace::AssetTools
{
    namespace
    {
        using namespace Assets;
        using Scene::Vec3;
        using Scene::Transform;

        void Require(bool ok, const std::string& reason)
        {
            if (!ok)
                throw std::invalid_argument(reason);
        }

        Bytes Embedded(const Json& buffer)
        {
            constexpr std::string_view prefix = "data:application/octet-stream;base64,";
            constexpr std::string_view alphabet = "ABCDEFGHIJKLMNOPQRSTUVWXYZabcdefghijklmnopqrstuvwxyz0123456789+/";
            const auto uri = buffer.At("uri").String();
            Require(uri.starts_with(prefix), "Expected an embedded base64 buffer");
            auto data = std::string_view(uri).substr(prefix.size());
            const auto size = buffer.At("byteLength").Uint();
            Require(size <= 32 * 1024 * 1024 && data.size() == ((std::size_t(size) + 2) / 3) * 4,
                "Invalid embedded buffer length");
            Bytes decoded;
            decoded.reserve(size);
            unsigned bits{}, available{};
            for (const char c : data)
            {
                if (decoded.size() == size)
                {
                    Require(c == '=', "Bad base64 padding");
                    continue;
                }
                const auto n = alphabet.find(c);
                Require(n != alphabet.npos, "Bad base64 byte");
                bits = (bits << 6) | unsigned(n);
                available += 6;
                if (available >= 8)
                {
                    available -= 8;
                    decoded.push_back(static_cast<std::uint8_t>(bits >> available));
                }
            }
            Require(decoded.size() == size && (bits & ((1u << available) - 1)) == 0, "Invalid base64 tail");
            return decoded;
        }

        struct Accessor
        {
            const std::uint8_t* data{};
            std::size_t count{}, stride{}, width{};

            template<class T>
            T At(std::size_t index) const
            {
                T value{};
                std::memcpy(&value, data + stride * index, sizeof(T));
                return value;
            }
        };

        template<std::size_t N>
        std::array<float, N> Array(const Json& field)
        {
            Require(field.Items().size() == N, "Wrong glTF vector length");
            std::array<float, N> values{};
            for (std::size_t i = 0; i < N; ++i)
                values[i] = field.Index(i).Number();
            return values;
        }

        Vec3 Vector(const Json* field, Vec3 fallback)
        {
            if (!field)
                return fallback;
            const auto v = Array<3>(*field);
            return {v[0], v[1], v[2]};
        }

        Transform Local(const Json& node)
        {
            Require(!node.Find("skin") && !node.Find("weights"), "Skinned and morphed nodes are unsupported");
            if (const auto* matrix = node.Find("matrix"))
            {
                Require(!node.Find("translation") && !node.Find("rotation") && !node.Find("scale"),
                    "Cannot combine glTF matrix and TRS");
                const auto m = Array<16>(*matrix);
                Require(m[3] == 0 && m[7] == 0 && m[11] == 0 && m[15] == 1, "Non-affine matrix");
                return {{m[0], m[1], m[2]}, {m[4], m[5], m[6]}, {m[8], m[9], m[10]}, {m[12], m[13], m[14]}};
            }
            auto result = Transform::Local(Vector(node.Find("translation"), {}), {},
                Vector(node.Find("scale"), {1, 1, 1}));
            if (const auto* rotation = node.Find("rotation"))
            {
                const auto q = Array<4>(*rotation);
                const Vec3 v{q[0], q[1], q[2]};
                const auto norm = Dot(v, v) + q[3] * q[3];
                Require(std::abs(norm - 1.f) < .001f, "Non-unit glTF rotation");
                const auto rotate = [&](Vec3 basis) {
                    const auto twice = Cross(v, basis) * (2.f / norm);
                    return basis + twice * q[3] + Cross(v, twice);
                };
                result.x = rotate(result.x);
                result.y = rotate(result.y);
                result.z = rotate(result.z);
            }
            return result;
        }

        // Source factors are linear. The current renderer consumes sRGB tints.
        std::uint32_t Srgb(float value)
        {
            Require(value >= 0 && value <= 1, "Invalid base color");
            const auto encoded = value <= .0031308f ? 12.92f * value : 1.055f * std::pow(value, 1.f / 2.4f) - .055f;
            return static_cast<std::uint32_t>(std::lround(255 * encoded));
        }

        class Importer
        {
        public:
            Importer(const Recipe& source, const Json& root) : recipe(source), file(root)
            {
                model.id = recipe.id;
            }

            Model Run()
            {
                static_assert(std::endian::native == std::endian::little && sizeof(Vec3) == 12);
                Require(file.At("asset").At("version").String() == "2.0", "Expected glTF 2.0");
                Require(!file.Find("extensionsRequired") && !file.Find("animations"), "Expected static glTF");
                Require(file.At("buffers").Items().size() == 1, "Expected one embedded buffer");
                buffer = Embedded(file.At("buffers").Index(0));
                const auto& scene = file.At("scenes").Index(file.Optional("scene", 0));
                for (const auto& node : scene.At("nodes").Items())
                    Visit(node.Uint(), NoParent, 0);
                Require(model.materials.size() == recipe.slots.size(), "Material slots changed, check the import recipe");
                Require(usedTextures.size() == recipe.textures.size(), "Texture references changed, check the import recipe");
                model.Validate();
                return std::move(model);
            }

        private:
            const Recipe& recipe;
            const Json& file;
            Model model;
            Bytes buffer;
            std::set<std::uint32_t> visited;
            std::set<std::string> usedTextures;
            std::map<std::uint32_t, Id> surfaces;
            using Key = std::array<std::uint32_t, 4>;
            std::map<Key, std::uint32_t> geometries;
            std::size_t vertexBudget = 2000000, indexBudget = 6000000;

            Accessor Read(std::uint32_t index, const char* type, std::size_t components) const
            {
                const auto& field = file.At("accessors").Index(index);
                const auto& view = file.At("bufferViews").Index(field.At("bufferView").Uint());
                Require(field.At("type").String() == type && !field.Find("sparse") && !field.Find("normalized")
                    && view.At("buffer").Uint() == 0, "Unsupported accessor " + std::to_string(index));
                const auto component = field.At("componentType").Uint();
                const bool scalar = components == 1;
                Require(scalar ? (component == 5121 || component == 5123 || component == 5125) : component == 5126,
                    "Expected float attributes and unsigned triangle indices");
                const std::size_t size = component == 5121 ? 1u : component == 5123 ? 2u : 4u;
                const auto width = size * components;
                const std::size_t base = view.Optional("byteOffset", 0);
                const std::size_t length = view.At("byteLength").Uint();
                const auto offset = field.Optional("byteOffset", 0);
                const auto stride = view.Optional("byteStride", static_cast<std::uint32_t>(width));
                const auto count = field.At("count").Uint();
                Require(base <= buffer.size() && length <= buffer.size() - base && offset <= length
                    && width <= length - offset && (base + offset) % size == 0 && stride >= width
                    && stride <= 252 && stride % size == 0 && count && count - 1 <= (length - offset - width) / stride,
                    "Accessor outside buffer or invalid stride " + std::to_string(index));
                return {buffer.data() + base + offset, count, stride, width};
            }

            Id Surface(std::uint32_t index)
            {
                if (const auto found = surfaces.find(index); found != surfaces.end())
                    return found->second;
                const auto& source = file.At("materials").Index(index);
                const auto name = source.At("name").String();
                const auto it = recipe.slots.find(name);
                Require(it != recipe.slots.end(), "Missing material slot for " + name);
                Material material;
                material.slot = it->second;
                const auto& pbr = source.At("pbrMetallicRoughness");
                Require(!source.Find("normalTexture") && !source.Find("emissiveTexture")
                    && !pbr.Find("metallicRoughnessTexture") && !source.Find("occlusionTexture"),
                    "Unsupported texture on material " + name);
                if (const auto* factor = pbr.Find("baseColorFactor"))
                {
                    const auto color = Array<4>(*factor);
                    Require(color[3] == 1, "Use a cutout texture for opacity");
                    material.color = (Srgb(color[0]) << 16) | (Srgb(color[1]) << 8) | Srgb(color[2]);
                }
                if (const auto* map = pbr.Find("baseColorTexture"))
                {
                    const auto& texture = file.At("textures").Index(map->At("index").Uint());
                    Require(map->Optional("texCoord", 0) == 0 && !map->Find("extensions")
                        && !texture.Find("sampler"), "Only UV0 and default texture sampling are supported");
                    const auto& image = file.At("images").Index(texture.At("source").Uint());
                    const auto uri = image.At("uri").String();
                    auto dependency = recipe.textures.find(uri);
                    Require(dependency != recipe.textures.end(), "Missing texture mapping for " + uri);
                    usedTextures.insert(uri);
                    material.texture = dependency->second;
                }
                const auto mode = source.Find("alphaMode") ? source.At("alphaMode").String() : "OPAQUE";
                if (mode == "MASK")
                {
                    const float cutoff = source.Find("alphaCutoff") ? source.At("alphaCutoff").Number() : .5f;
                    Require(material.texture && cutoff >= 0 && cutoff <= 1, "Bad MASK material " + name);
                    material.cutoff = static_cast<std::uint32_t>(std::ceil(255 * cutoff));
                }
                else
                    Require(mode == "OPAQUE", "Unsupported alpha mode " + mode);
                model.materials.push_back(material);
                surfaces.emplace(index, material.slot);
                return material.slot;
            }

            std::uint32_t Mesh(const Key& key)
            {
                if (const auto found = geometries.find(key); found != geometries.end())
                    return found->second;
                const auto position = Read(key[0], "VEC3", 3);
                const auto normal = Read(key[1], "VEC3", 3);
                const auto uv = key[2] == NoParent ? Accessor{} : Read(key[2], "VEC2", 2);
                const auto triangles = Read(key[3], "SCALAR", 1);
                Require(position.count == normal.count && (!uv.count || uv.count == position.count)
                    && triangles.count % 3 == 0, "Inconsistent glTF attribute or triangle count");
                Require(position.count <= vertexBudget && triangles.count <= indexBudget, "Model exceeds import budget");
                vertexBudget -= position.count;
                indexBudget -= triangles.count;
                Geometry data;
                data.vertices.reserve(position.count);
                for (std::size_t i = 0; i < position.count; ++i)
                {
                    const auto st = uv.data ? uv.At<std::array<float, 2>>(i) : std::array<float, 2>{};
                    data.vertices.push_back({position.At<Vec3>(i), normal.At<Vec3>(i), st[0], st[1]});
                }
                data.indices.reserve(triangles.count);
                for (std::size_t i = 0; i < triangles.count; ++i)
                {
                    const auto index = triangles.width == 1 ? triangles.At<std::uint8_t>(i)
                        : triangles.width == 2 ? triangles.At<std::uint16_t>(i) : triangles.At<std::uint32_t>(i);
                    Require(index < position.count, "Triangle outside vertex array");
                    data.indices.push_back(index);
                }
                const auto number = static_cast<std::uint32_t>(model.geometry.size());
                model.geometry.push_back(std::move(data));
                geometries.emplace(key, number);
                return number;
            }

            void Visit(std::uint32_t index, std::uint32_t parent, unsigned depth)
            {
                Require(depth < 128 && visited.insert(index).second, "Repeated glTF node or hierarchy cycle");
                const auto& node = file.At("nodes").Index(index);
                const auto current = static_cast<std::uint32_t>(model.nodes.size());
                auto local = Local(node);
                if (parent == NoParent)
                {
                    const float s = recipe.scale;
                    local = Transform::Local({}, {}, {s, s, s}) * local;
                }
                model.nodes.push_back({parent, local});
                if (const auto* mesh = node.Find("mesh"))
                {
                    for (const auto& primitive : file.At("meshes").Index(mesh->Uint()).At("primitives").Items())
                    {
                        Require(model.parts.size() < 100000 && primitive.Optional("mode", 4) == 4 && !primitive.Find("targets"),
                            "Expected indexed triangles within the draw budget");
                        const auto slot = Surface(primitive.At("material").Uint());
                        const auto& attrs = primitive.At("attributes");
                        const auto uv = attrs.Optional("TEXCOORD_0", NoParent);
                        Require(!model.Surface(slot).texture || uv != NoParent, "Textured surface needs TEXCOORD_0");
                        const Key key{attrs.At("POSITION").Uint(), attrs.At("NORMAL").Uint(), uv, primitive.At("indices").Uint()};
                        model.parts.push_back({current, Mesh(key), slot});
                    }
                }
                if (const auto* children = node.Find("children"))
                    for (const auto& child : children->Items())
                        Visit(child.Uint(), current, depth + 1);
            }
        };
    }

    Assets::Model ImportGltf(const Recipe& recipe, const Assets::Bytes& bytes)
    {
        const auto text = std::string_view(reinterpret_cast<const char*>(bytes.data()), bytes.size());
        const auto root = Json::Parse(text);
        return Importer(recipe, root).Run();
    }
}
