#pragma once

#include <Assets/Finish.h>

#include <array>
#include <cstdint>
#include <iosfwd>
#include <map>
#include <stdexcept>
#include <string>
#include <variant>

namespace Ace::AssetTools
{
    namespace Materials
    {
        using Key = std::uint32_t;
        // A color parameter is sRGB 0xRRGGBB. Graph operations run in linear space.
        using Value = std::variant<float, std::uint32_t>;
        using Parameters = std::map<Key, Value>;
        enum class Op { Scalar, Color, Multiply, Add, Mix, Invert, Clamp, Power };
        constexpr std::array Operations{Op::Scalar, Op::Color, Op::Multiply, Op::Add, Op::Mix, Op::Invert, Op::Clamp, Op::Power};
        constexpr std::array Outputs{"Base tint", "Roughness", "Metallic", "Emission", "Opacity"};
        inline constexpr std::size_t MaxNodes = 64, MaxGraphs = 32, MaxInstances = 256;
        const char* Name(Op op);
        std::size_t Inputs(Op op);

        struct Node
        {
            Op op{};
            Value value{};
            std::string parameter; // Nonempty exposes a scalar or color by stable node ID.
            std::array<Key, 3> inputs{};
            int x{}, y{};
            bool operator==(const Node&) const = default;
        };

        struct Error : std::invalid_argument
        {
            Key node; // Zero denotes the surface output.
            Error(Key key, const std::string& reason);
        };

        struct Compiled
        {
            std::uint32_t color{}, cutoff{};
            Assets::Finish finish;
            bool operator==(const Compiled&) const = default;
        };

        struct Graph
        {
            Assets::Shading shading = Assets::Shading::Opaque;
            std::uint32_t cutoff = 128;
            std::map<Key, Node> nodes;
            std::array<Key, Outputs.size()> outputs{};
            static Graph Default(std::uint32_t cutoff = 0);
            Compiled Compile(const Parameters& parameters = {}) const;
            bool operator==(const Graph&) const = default;
        };

        struct Instance
        {
            std::string graph;
            Parameters overrides;
            bool operator==(const Instance&) const = default;
        };

        // One mesh may reuse the same master graph across any number of its named slots.
        struct Library
        {
            std::map<std::string, Graph> graphs;
            std::map<std::string, Instance> slots;
            std::map<std::string, Compiled> Compile() const;
            bool operator==(const Library&) const = default;
            static Library Read(std::istream& input);
            void Write(std::ostream& output) const;
        };
    }
}
