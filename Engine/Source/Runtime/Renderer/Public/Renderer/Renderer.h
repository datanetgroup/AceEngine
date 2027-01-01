#pragma once

#include <Renderer/View.h>
#include <Assets/Package.h>
#include <RHI/Device.h>
#include <World/World.h>

#include <map>
#include <set>
#include <span>
#include <vector>

namespace Ace::Render
{
    using Scene::Id;

    inline constexpr Id Box = 1, Spindle = 2;
    inline constexpr Id White = 1, Checker = 2, Timber = 3;

    RHI::SurfacePass SurfacePassFor(Assets::Shading shading);

    struct Geometry
    {
        std::vector<RHI::MeshVertex> vertices;
        std::vector<std::uint32_t> indices;
    };

    struct Material
    {
        std::uint32_t tint = 0xffffff;
        Id texture = White;
        float tileU = 1, tileV = 1;
        bool unlit = false;
        std::uint32_t cutoff = 0;
        Assets::Finish finish{};
    };

    struct Item
    {
        Id id{};
        Id mesh = Box;
        Transform transform;
        Material material;
        bool hidden = false;
        // Submeshes sharing a placement ID also share a manipulation pivot.
        std::optional<Transform> pivot{};
        bool selectable = true;
    };

    struct Options
    {
        Vec3 sun{.47f, .9f, .58f};
        float intensity = .7f;
        bool shadows = true, wireframe = false, unlit = false;
        bool grid = false, bounds = false, worldNormals = false;
        std::set<Id> selected;
    };

    struct Stats
    {
        std::size_t visible{}, draws{}, uploadedBytes{};
        double cpuMs{}, gpuMs{};
    };

    struct Hit
    {
        Id id;
        Vec3 point;
        float distance;
        Vec3 normal{}; // World-space face normal pointing toward the ray origin.
    };

    using Lines = std::vector<RHI::LineVertex>;
    void Line(Lines& lines, Vec3 start, Vec3 end, std::uint32_t color);
    std::vector<Item> Extract(const Scene::World& world);
    std::vector<Item> Extract(std::span<const RHI::Instance> boxes);

    class Renderer
    {
    public:
        explicit Renderer(RHI::Device& device);
        void Register(RHI::Device& device, Id id, Geometry geometry);
        void Register(RHI::Device& device, Id id, int width, int height, std::span<const std::uint32_t> pixels);
        // Upload each unique geometry and texture once, then emit the placed instances.
        std::vector<Item> Load(RHI::Device& device, const Assets::Package& package);
        Bounds Extent(const Item& item) const;
        float LowestPoint(std::span<const Item> scene) const;
        Stats Draw(RHI::Device& output, const View& view, std::span<const Item> scene,
                   const Options& options = {}, std::span<const RHI::LineVertex> overlay = {}) const;
        std::optional<Hit> Pick(const View& view, std::span<const Item> scene, Pixel pixel, bool includeLocked = false) const;
        std::set<Id> Marquee(const View& view, std::span<const Item> scene, Pixel a, Pixel b) const;

    private:
        struct Mesh
        {
            Geometry source;
            RHI::GeometryRef gpu;
            Bounds bounds;
        };
        std::map<Id, Mesh> meshes;
        struct Texture
        {
            RHI::TextureRef gpu;
            int width{}, height{};
            std::vector<std::uint8_t> alpha;
            float Alpha(float u, float v) const;
        };
        std::map<Id, Texture> textures;
        Id nextMesh = Spindle + 1, nextTexture = Timber + 1;
    };

    // Maps authored asset IDs to immutable, renderer-local submeshes.
    class Library
    {
    public:
        void Load(Renderer& renderer, RHI::Device& device, const Assets::Package& package);
        std::vector<Item> Expand(std::span<const Item> items) const;
        bool Contains(Id mesh) const;

    private:
        std::map<Id, std::vector<Item>> parts;
    };
}
