#pragma once

#include <Assets/Finish.h>
#include <World/Transform.h>

#include <cstdint>
#include <filesystem>
#include <span>
#include <vector>

namespace Ace::Assets
{
    using Id = std::uint64_t;
    using Bytes = std::vector<std::uint8_t>;
    inline constexpr std::uint32_t Schema = 1;
    inline constexpr std::uint32_t SurfaceSchema = 2;
    inline constexpr std::uint32_t NoParent = 0xffffffffu;

    struct Vertex
    {
        Scene::Vec3 position, normal;
        float u{}, v{};
    };

    struct Geometry
    {
        std::vector<Vertex> vertices;
        std::vector<std::uint32_t> indices;
    };

    struct Texture
    {
        Id id{};
        std::uint32_t width{}, height{};
        std::vector<std::uint32_t> pixels; // sRGB 0xAARRGGBB, straight linear alpha
        void Validate() const;
    };

    struct Material
    {
        Id slot{}, texture{}; // texture 0 uses white
        std::uint32_t color = 0xffffff;
        std::uint32_t cutoff{}; // zero is opaque, else keep alpha >= cutoff/255
        Finish finish{};
    };

    struct Node
    {
        std::uint32_t parent = NoParent; // Parents precede children.
        Scene::Transform local;
    };

    struct Part
    {
        std::uint32_t node{}, geometry{};
        Id slot{};
    };

    struct Model
    {
        Id id{};
        std::vector<Geometry> geometry;
        std::vector<Material> materials;
        std::vector<Node> nodes;
        std::vector<Part> parts;

        void Validate() const;
        std::vector<Scene::Transform> Transforms() const;
        const Material& Surface(Id slot) const;
        std::uint32_t Version() const;
    };

    struct Placement
    {
        Id id{}, model{};
        Scene::Transform transform;
        // Only explicit gameplay data can change the navigation footprint.
        std::uint32_t widthCm{}, depthCm{};
    };

    struct Package
    {
        std::vector<Model> models;
        std::vector<Texture> textures;
        std::vector<Placement> placements;

        const Model& FindModel(Id id) const;
        const Texture& FindTexture(Id id) const;
        std::uint32_t Version() const;
        void Validate() const;
    };

    // Values are versioned, bounded little-endian records without source paths.
    Bytes Encode(const Package& package);
    Bytes Encode(const Model& model);
    Bytes Encode(const Texture& texture);
    Package Decode(std::span<const std::uint8_t> bytes);
    Model DecodeModel(std::span<const std::uint8_t> bytes);
    Texture DecodeTexture(std::span<const std::uint8_t> bytes);
    Package Load(const std::filesystem::path& path);
    // Both packs must be self-contained. Reject collisions across their ID spaces.
    Package Merge(Package base, Package extension);
}
