#include <Renderer/Renderer.h>

#include <cmath>
#include <numbers>
#include <stdexcept>

namespace Ace::Render
{
    namespace
    {
        void Quad(Geometry& mesh, Vec3 a, Vec3 b, Vec3 c, Vec3 d, float u0 = 0, float u1 = 1)
        {
            const auto first = static_cast<std::uint32_t>(mesh.vertices.size());
            const auto normal = Unit(Cross(b - a, c - a));
            const auto vertex = [&](Vec3 p, float u, float v) {
                mesh.vertices.push_back({p.x, p.y, p.z, normal.x, normal.y, normal.z, u, v});
            };
            vertex(a, u0, 0);
            vertex(b, u1, 0);
            vertex(c, u1, 1);
            vertex(d, u0, 1);
            for (auto index : {0u, 1u, 2u, 0u, 2u, 3u})
                mesh.indices.push_back(first + index);
        }

        Geometry Cube()
        {
            Geometry mesh;
            constexpr Vec3 x{.5f, 0, 0}, y{0, .5f, 0}, z{0, 0, .5f};
            const auto side = [&](Vec3 center, Vec3 a, Vec3 b) {
                Quad(mesh, center - a - b, center + a - b, center + a + b, center - a + b);
            };
            for (float sign : {-1.f, 1.f})
            {
                side(x * sign, z * -sign, y);
                side(y * sign, x * sign, z * -1);
                side(z * sign, x * sign, y);
            }
            return mesh;
        }

        Geometry TurnedPart()
        {
            // A faceted spool with flared ends, a recessed bore and a UV seam.
            constexpr std::array<Pixel, 11> profile{{
                {.14f, -.5f}, {.44f, -.5f}, {.5f, -.44f}, {.5f, -.31f}, {.29f, -.25f},
                {.29f, .25f}, {.5f, .31f}, {.5f, .44f}, {.44f, .5f}, {.14f, .5f}, {.14f, -.5f}
            }};
            Geometry mesh;
            const auto point = [](Pixel p, float t) {
                const float angle = t * 2 * std::numbers::pi_v<float>;
                return Vec3{p.x * std::cos(angle), p.y, -p.x * std::sin(angle)};
            };
            for (unsigned i = 0; i < 24; ++i)
            {
                const float u = float(i) / 24, v = float(i + 1) / 24;
                for (std::size_t j = 1; j < profile.size(); ++j)
                {
                    const auto a = profile[j - 1], b = profile[j];
                    Quad(mesh, point(a, u), point(a, v), point(b, v), point(b, u), u, v);
                }
            }
            return mesh;
        }
    }

    Renderer::Renderer(RHI::Device& device)
    {
        Register(device, Box, Cube());
        Register(device, Spindle, TurnedPart());
        Register(device, White, 1, 1, std::array{0xffffffffu});
        Register(device, Checker, 2, 2, std::array{0xffffffffu, 0xffb4c9d4u, 0xffb4c9d4u, 0xffffffffu});
        std::array<std::uint32_t, 64 * 64> wood{};
        for (int v = 0; v < 64; ++v)
            for (int u = 0; u < 64; ++u)
            {
                const float grain = std::sin(float(u) * 1.86f + .55f * std::sin(float(v) * .098175f));
                const auto tone = static_cast<std::uint32_t>(237 + 13 * grain);
                wood[v * 64 + u] = 0xff000000u | (tone * 0x010101u);
            }
        Register(device, Timber, 64, 64, wood);
    }

    void Renderer::Register(RHI::Device& device, Id id, Geometry geometry)
    {
        if (!id || meshes.contains(id) || geometry.vertices.empty())
            throw std::invalid_argument("Invalid or duplicate mesh ID");
        const auto& first = geometry.vertices.front();
        Vec3 point{first.x, first.y, first.z};
        Bounds extent{point, point};
        for (const auto& v : geometry.vertices)
        {
            if (!std::isfinite(v.x + v.y + v.z + v.u + v.v))
                throw std::invalid_argument("Nonfinite mesh data");
            Unit({v.nx, v.ny, v.nz});
            extent.Include({v.x, v.y, v.z});
        }
        auto gpu = device.CreateGeometry(geometry.vertices, geometry.indices);
        meshes.emplace(id, Mesh{std::move(geometry), std::move(gpu), extent});
    }

    void Renderer::Register(RHI::Device& device, Id id, int width, int height,
                            std::span<const std::uint32_t> pixels)
    {
        if (!id || textures.contains(id))
            throw std::invalid_argument("Invalid or duplicate texture ID");
        Texture texture{device.CreateTexture(width, height, pixels), width, height, {}};
        texture.alpha.reserve(pixels.size());
        for (auto pixel : pixels)
            texture.alpha.push_back(static_cast<std::uint8_t>(pixel >> 24));
        textures.emplace(id, std::move(texture));
    }

    float Renderer::Texture::Alpha(float u, float v) const
    {
        if (!std::isfinite(u) || !std::isfinite(v))
            return 0;
        // Match the repeating linear sampler at texel centers.
        const auto x = (u - std::floor(u)) * float(width) - .5f;
        const auto y = (v - std::floor(v)) * float(height) - .5f;
        const auto i = static_cast<int>(std::floor(x)), j = static_cast<int>(std::floor(y));
        const auto sample = [&](int a, int b) {
            return float(alpha[std::size_t(((b + height) % height) * width + (a + width) % width)]);
        };
        const auto row = [&](int b) { return std::lerp(sample(i, b), sample(i + 1, b), x - float(i)); };
        return std::lerp(row(j), row(j + 1), y - float(j));
    }

    Bounds Renderer::Extent(const Item& item) const
    {
        return meshes.at(item.mesh).bounds.Apply(item.transform);
    }

    std::vector<Item> Extract(const Scene::World& world)
    {
        std::vector<Item> items;
        for (const auto actor : world.Actors())
            for (const auto& part : world.Read(actor).components)
                if (const auto* mesh = std::get_if<Scene::Mesh>(&part.data))
                    items.push_back({actor.actor, mesh->asset, world.Global(actor, part.id), {mesh->color}, false, world.Global(actor)});
        return items;
    }

    std::vector<Item> Extract(std::span<const RHI::Instance> boxes)
    {
        std::vector<Item> result;
        result.reserve(boxes.size());
        for (const auto& box : boxes)
            result.push_back({result.size() + 1, Box, Transform::Local({box.x, box.y, box.z},
                {0, box.yaw, 0}, {box.width, box.height, box.depth}), {box.color}});
        return result;
    }
}
