#include "Import.h"
#include "ObjFace.h"

#include <algorithm>
#include <array>
#include <charconv>
#include <cmath>
#include <limits>
#include <stdexcept>
#include <string_view>

namespace Ace::AssetTools
{
    namespace
    {
        using Assets::Id;
        using Scene::Vec3;
        using View = std::string_view;
        constexpr auto Missing = std::numeric_limits<std::uint32_t>::max();
        constexpr std::size_t Limit = 2'000'000;

        View Trim(View text)
        {
            constexpr View spaces = " \t\r";
            const auto first = text.find_first_not_of(spaces);
            return first == View::npos ? View{} : text.substr(first, text.find_last_not_of(spaces) - first + 1);
        }

        View Word(View& text)
        {
            const auto token = text.substr(0, text.find_first_of(" \t\r"));
            text.remove_prefix(token.size());
            const auto next = text.find_first_not_of(" \t\r");
            text.remove_prefix(next == View::npos ? text.size() : next);
            return token;
        }

        template<class T>
        T Number(View token)
        {
            if (token.starts_with('+'))
            {
                token.remove_prefix(1);
                if (token.starts_with('-'))
                    throw std::invalid_argument("Invalid number");
            }
            if (token.empty())
                throw std::invalid_argument("Missing number");
            T value{};
            const auto* end = token.data() + token.size();
            const auto result = std::from_chars(token.data(), end, value);
            if (result.ec != std::errc{} || result.ptr != end || !std::isfinite(value))
                throw std::invalid_argument("Invalid OBJ number");
            return value;
        }

        Vec3 Unit(Vec3 v)
        {
            const float length = std::hypot(v.x, v.y, v.z);
            if (!(length > 0) || !std::isfinite(length))
                throw std::invalid_argument("Invalid or zero-length normal");
            return {v.x / length, v.y / length, v.z / length};
        }

        std::uint32_t Index(View token, std::size_t count)
        {
            const auto index = Number<int>(token);
            const auto offset = index < 0 ? std::int64_t(count) + index : std::int64_t(index) - 1;
            if (offset < 0 || offset >= std::int64_t(count))
                throw std::invalid_argument("OBJ index outside the declared attributes");
            return static_cast<std::uint32_t>(offset);
        }

        struct Corner
        {
            std::uint32_t position{}, uv = Missing, normal = Missing;
        };

        using SmoothKey = std::pair<std::uint32_t, std::uint32_t>; // smoothing group, position
        struct Surface
        {
            std::uint32_t part{};
            std::map<std::array<std::uint32_t, 4>, std::uint32_t> indices;
        };

        class ObjReader
        {
        public:
            ObjReader(const Recipe& source, bool discovery) : recipe(source), discover(discovery)
            {
                output.model.id = recipe.id;
                output.model.nodes.emplace_back();
                for (const auto& [name, id] : recipe.slots)
                    highest = std::max(highest, id);
            }

            ObjImport Run(View text)
            {
                if (!std::isfinite(recipe.scale) || recipe.scale <= 0)
                    throw std::invalid_argument("Expected a positive OBJ import scale");
                if (text.starts_with("\xef\xbb\xbf"))
                    text.remove_prefix(3);
                std::size_t line = 0;
                while (!text.empty())
                {
                    const auto end = text.find('\n');
                    const auto row = text.substr(0, end);
                    text.remove_prefix(end == View::npos ? text.size() : end + 1);
                    ++line;
                    try
                    {
                        Read(Trim(row));
                    }
                    catch (const std::invalid_argument& error)
                    {
                        throw std::invalid_argument("OBJ line " + std::to_string(line) + " - " + error.what());
                    }
                }
                if (output.model.parts.empty())
                    throw std::invalid_argument("OBJ has no polygon faces");
                if (!discover && recipe.slots != output.slots)
                    throw std::invalid_argument("OBJ slots changed. Check the import recipe");
                for (const auto& [name, texture] : recipe.textures)
                    if (!texture || !output.slots.contains(name))
                        throw std::invalid_argument("OBJ lost a bound slot. Clear the texture on " + name + " first");
                for (const auto& [name, cutoff] : recipe.cutoffs)
                    if (!recipe.textures.contains(name) || !cutoff || cutoff > 255)
                        throw std::invalid_argument("Invalid OBJ alpha mask for " + name);
                for (const auto& [name, surface] : surfaces)
                {
                    auto& mesh = output.model.geometry[surface.part];
                    for (const auto& [key, index] : surface.indices)
                        if (key[2] == Missing)
                            mesh.vertices[index].normal = Unit(sums.at({key[3], key[0]}));
                }
                output.model.Validate();
                return std::move(output);
            }

        private:
            const Recipe& recipe;
            bool discover;
            ObjImport output;
            std::vector<Vec3> positions, normals;
            std::vector<std::array<float, 2>> uvs;
            std::map<SmoothKey, Vec3> sums;
            std::map<std::string, Surface> surfaces;
            std::string slot = "Default";
            std::uint32_t smoothing{};
            float units = 1.f;
            Id highest{};
            std::size_t vertices{}, triangles{};

            void Read(View row)
            {
                if (row.empty())
                    return;
                if (row.size() > 64 * 1024 || row.find('\0') != View::npos)
                    throw std::invalid_argument("Oversized or binary OBJ line");
                if (row.starts_with('#') && positions.empty() && row.find("uses centimeters as units") != View::npos)
                    units = .01f;
                row = Trim(row.substr(0, row.find('#')));
                if (row.empty())
                    return;
                const auto op = Word(row);
                if (op == "v" || op == "vn")
                {
                    if (positions.size() + normals.size() + uvs.size() >= Limit * 3)
                        throw std::invalid_argument("Too many OBJ attributes");
                    const Vec3 v{Number<float>(Word(row)), Number<float>(Word(row)), Number<float>(Word(row))};
                    if (op == "vn")
                        normals.push_back(Unit(v));
                    else
                    {
                        if (!row.empty() && Number<float>(Word(row)) != 1)
                            throw std::invalid_argument("Expected unweighted XYZ positions");
                        positions.push_back(v * (units * recipe.scale));
                    }
                }
                else if (op == "vt")
                {
                    if (positions.size() + normals.size() + uvs.size() >= Limit * 3)
                        throw std::invalid_argument("Too many OBJ attributes");
                    uvs.push_back({Number<float>(Word(row)), 1.f - Number<float>(Word(row))});
                    if (!row.empty() && Number<float>(Word(row)) != 0)
                        throw std::invalid_argument("Expected two dimensional UVs");
                }
                else if (op == "usemtl")
                {
                    if (row.empty() || row.size() > 128 || row.find_first_of("\t\r") != View::npos)
                        throw std::invalid_argument("Invalid material slot name");
                    slot = row;
                    return;
                }
                else if (op == "f")
                    return Face(row);
                else if (op == "s")
                    smoothing = row == "off" ? 0u : row == "on" ? 1u : Number<std::uint32_t>(row);
                else if (op == "o" || op == "g" || op == "mtllib")
                    return; // A static OBJ uses a single pivot. Never open external paths from an OBJ.
                else
                    throw std::invalid_argument("Unsupported OBJ statement " + std::string(op.substr(0, 40)));
                if (op != "s" && !row.empty())
                    throw std::invalid_argument("Unexpected extra OBJ attributes");
            }

            Corner ParseCorner(View token) const
            {
                const auto first = token.find('/');
                Corner ref;
                ref.position = Index(token.substr(0, first), positions.size());
                if (first == View::npos)
                    return ref;
                token.remove_prefix(first + 1);
                const auto second = token.find('/');
                if (second != 0)
                    ref.uv = Index(token.substr(0, second), uvs.size());
                if (second != View::npos)
                    ref.normal = Index(token.substr(second + 1), normals.size());
                return ref;
            }

            Surface& GetSurface()
            {
                if (const auto found = surfaces.find(slot); found != surfaces.end())
                    return found->second;
                if (surfaces.size() >= 4096)
                    throw std::invalid_argument("Too many OBJ material slots");

                Assets::Material material;
                if (recipe.slots.contains(slot))
                    material.slot = recipe.slots.at(slot);
                else if (discover && highest < std::numeric_limits<Id>::max())
                    material.slot = ++highest;
                else
                    throw std::invalid_argument("Missing material slot for " + slot);
                if (recipe.textures.contains(slot))
                    material.texture = recipe.textures.at(slot);
                if (recipe.cutoffs.contains(slot))
                    material.cutoff = recipe.cutoffs.at(slot);

                auto& surface = surfaces[slot];
                surface.part = static_cast<std::uint32_t>(output.model.parts.size());
                output.slots.emplace(slot, material.slot);
                output.model.parts.push_back({0, surface.part, material.slot});
                output.model.materials.push_back(material);
                output.model.geometry.emplace_back();
                return surface;
            }

            std::uint32_t Vertex(Surface& surface, Corner ref, Vec3 area)
            {
                auto& mesh = output.model.geometry[surface.part];
                const auto index = static_cast<std::uint32_t>(mesh.vertices.size());
                const bool generated = ref.normal == Missing;
                if (!generated || smoothing)
                {
                    if (generated)
                    {
                        auto& sum = sums[{smoothing, ref.position}];
                        sum = sum + area;
                    }
                    const std::array key{ref.position, ref.uv, ref.normal, generated ? smoothing : 0u};
                    const auto [it, added] = surface.indices.emplace(key, index);
                    if (!added)
                        return it->second;
                }
                if (++vertices > Limit)
                    throw std::invalid_argument("Too many OBJ vertices");
                const auto uv = ref.uv == Missing ? std::array<float, 2>{} : uvs[ref.uv];
                const auto normal = generated ? Unit(area) : normals[ref.normal];
                mesh.vertices.push_back({positions[ref.position], normal, uv[0], uv[1]});
                return index;
            }

            void Face(View row)
            {
                std::array<Corner, ObjFace::MaxCorners> refs;
                std::array<Vec3, ObjFace::MaxCorners> points;
                std::array<std::uint32_t, ObjFace::MaxCorners> indices;
                std::size_t count = 0;
                auto& surface = GetSurface();
                const bool textured = output.model.materials[surface.part].texture != 0;
                while (!row.empty())
                {
                    if (count == refs.size())
                        throw std::invalid_argument("OBJ face exceeds 128 corners");
                    const auto ref = ParseCorner(Word(row));
                    if (textured && ref.uv == Missing)
                        throw std::invalid_argument("Missing UVs on textured slot " + slot);
                    refs[count] = ref;
                    points[count++] = positions[ref.position];
                }
                const auto face = Triangulate({points.data(), count});
                triangles += face.corners.size() / 3;
                if (triangles > Limit)
                    throw std::invalid_argument("Too many OBJ triangles");
                for (std::size_t i = 0; i < count; ++i)
                    indices[i] = Vertex(surface, refs[i], face.area);
                auto& out = output.model.geometry[surface.part].indices;
                for (const auto corner : face.corners)
                    out.push_back(indices[corner]);
            }
        };
    }

    ObjImport ImportObj(const Recipe& recipe, const Assets::Bytes& bytes, bool discover)
    {
        return ObjReader(recipe, discover).Run({reinterpret_cast<const char*>(bytes.data()), bytes.size()});
    }
}
