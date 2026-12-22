#include <AssetTools/Materials.h>

#include <algorithm>
#include <cmath>
#include <set>

namespace Ace::AssetTools::Materials
{
    const char* Name(Op op)
    {
        switch (op)
        {
        case Op::Scalar: return "Scalar";
        case Op::Color: return "Color";
        case Op::Multiply: return "Multiply";
        case Op::Add: return "Add";
        case Op::Mix: return "Mix";
        case Op::Invert: return "One minus";
        case Op::Clamp: return "Saturate";
        case Op::Power: return "Power";
        }
        throw std::invalid_argument("Unknown material operation");
    }

    std::size_t Inputs(Op op)
    {
        switch (op)
        {
        case Op::Scalar: case Op::Color: return 0;
        case Op::Clamp: case Op::Invert: return 1;
        case Op::Add: case Op::Multiply: case Op::Power: return 2;
        case Op::Mix: return 3;
        }
        throw std::invalid_argument("Unknown material operation");
    }

    Error::Error(Key key, const std::string& reason)
        : std::invalid_argument((key ? "Node " + std::to_string(key) : "Surface output") + " - " + reason), node(key)
    {
    }

    Graph Graph::Default(std::uint32_t mask)
    {
        Graph graph;
        if (mask)
        {
            graph.shading = Assets::Shading::Masked;
            graph.cutoff = mask;
        }
        graph.nodes = {
            {1, {Op::Color, 0xffffffu, "Tint", {}, 20, 20}},
            {2, {Op::Scalar, .5f, "Roughness", {}, 20, 112}},
            {3, {Op::Scalar, 0.f, "Metallic", {}, 20, 204}},
            {4, {Op::Color, 0u, "Emission", {}, 20, 296}},
            {5, {Op::Scalar, .6f, "Opacity", {}, 20, 388}}
        };
        graph.outputs = {1, 2, 3, 4, 5};
        return graph;
    }

    namespace
    {
        void Require(bool good, Key id, const std::string& message)
        {
            if (!good)
                throw Error(id, message);
        }

        bool Label(const std::string& name)
        {
            return !name.empty() && name.size() <= 64 && name.front() != ' ' && name.back() != ' '
                && std::ranges::all_of(name, [](unsigned char ch) { return ch >= 32 && ch < 127; });
        }

        std::uint32_t Byte(float value)
        {
            return std::uint32_t(std::lround(255.f * std::clamp(value, 0.f, 1.f)));
        }

        // Scalar channels are replicated to allow scalar * color without an implicit
        // conversion at graph outputs or the other operators.
        struct Sample
        {
            bool color{};
            std::array<float, 3> channels{};

            std::uint32_t Srgb() const
            {
                std::uint32_t result{};
                for (const float v : channels)
                {
                    const auto x = std::clamp(v, 0.f, 1.f);
                    result = (result << 8) | Byte(x <= .0031308f ? 12.92f * x : 1.055f * std::pow(x, 1.f / 2.4f) - .055f);
                }
                return result;
            }
        };

        Sample Literal(Key id, Op op, const Value& value)
        {
            Sample result;
            if (const auto* number = std::get_if<float>(&value))
            {
                Require(op == Op::Scalar && std::isfinite(*number), id, "Expected a finite scalar parameter");
                result.channels.fill(*number);
            }
            else
            {
                const auto rgb = std::get<std::uint32_t>(value);
                Require(op == Op::Color && rgb <= 0xffffffu, id, "Expected a six-digit RGB color");
                result.color = true;
                for (unsigned i = 0; i < 3; ++i)
                {
                    const auto x = float((rgb >> (16 - 8 * i)) & 255u) / 255.f;
                    result.channels[i] = x <= .04045f ? x / 12.92f : std::pow((x + .055f) / 1.055f, 2.4f);
                }
            }
            return result;
        }

        Sample Calculate(Key id, Op op, Sample a, const Sample& b, const Sample& c)
        {
            if (op == Op::Mix || op == Op::Add)
                Require(a.color == b.color, id, "A and B must have the same type");
            if (op == Op::Mix)
                Require(!c.color, id, "Mix weight must be a scalar");
            if (op == Op::Power)
                Require(!b.color, id, "Power exponent must be a scalar");
            if (op == Op::Multiply)
                a.color = a.color || b.color;
            for (std::size_t i = 0; i < 3; ++i)
            {
                auto& x = a.channels[i];
                const auto y = b.channels[i];
                switch (op)
                {
                case Op::Multiply: x *= y; break;
                case Op::Add: x += y; break;
                case Op::Mix: x = std::lerp(x, y, c.channels[i]); break;
                case Op::Invert: x = 1.f - x; break;
                case Op::Clamp: x = std::clamp(x, 0.f, 1.f); break;
                case Op::Power: x = std::pow(x, y); break;
                default: throw Error(id, "Invalid operation");
                }
                Require(std::isfinite(x), id, "Expression produced a non-finite result");
            }
            return a;
        }
    }

    Compiled Graph::Compile(const Parameters& parameters) const
    {
        Require(shading >= Assets::Shading::Opaque && shading <= Assets::Shading::Translucent &&
            cutoff && cutoff <= 255, 0, "Invalid shading mode or mask threshold");
        Require(!nodes.empty() && nodes.size() <= MaxNodes, 0, "Use 1 to 64 nodes");
        std::set<std::string> names;
        for (const auto& [id, n] : nodes)
        {
            Require(id && id <= 65535 && n.x >= -4096 && n.x <= 4096 && n.y >= -4096 && n.y <= 4096,
                id, "Invalid node identity or position");
            Require(std::ranges::find(Operations, n.op) != Operations.end(), id, "Unknown operation");
            if (!n.parameter.empty())
                Require(!Inputs(n.op) && Label(n.parameter) && names.insert(n.parameter).second, id,
                    "Use a unique parameter name on a scalar or color");
            if (!Inputs(n.op))
                Literal(id, n.op, n.value);
            else
                Require(n.value == Value{}, id, "Only scalar and color nodes store constants");
            for (std::size_t i = Inputs(n.op); i < n.inputs.size(); ++i)
                Require(!n.inputs[i], id, "Unexpected input");
        }
        for (const auto& [id, value] : parameters)
            Require(nodes.contains(id) && !nodes.at(id).parameter.empty(), id, "Unknown parameter override");

        std::set<Key> visiting;
        std::map<Key, Sample> values;
        const auto evaluate = [&](const auto& self, Key id) -> Sample {
            if (const auto previous = values.find(id); previous != values.end())
                return previous->second;
            Require(visiting.insert(id).second, id, "Cycle in material graph");
            const auto& node = nodes.at(id);
            std::array<Sample, 3> args{};
            for (std::size_t pin = 0; pin < Inputs(node.op); ++pin)
            {
                const auto source = node.inputs[pin];
                Require(nodes.contains(source), id, std::string("Connect input ") + char('A' + pin));
                args[pin] = self(self, source);
            }
            const auto result = Inputs(node.op) ? Calculate(id, node.op, args[0], args[1], args[2])
                : Literal(id, node.op, parameters.contains(id) ? parameters.at(id) : node.value);
            visiting.erase(id);
            values.emplace(id, result);
            return result;
        };
        for (const auto& [id, node] : nodes)
            evaluate(evaluate, id);

        const auto output = [&](std::size_t pin, bool color) {
            const auto key = outputs[pin];
            Require(values.contains(key), 0, "Connect " + std::string(Outputs[pin]));
            const auto result = values.at(key);
            Require(result.color == color, key, std::string(Outputs[pin]) + (color ? " needs a color" : " needs a scalar"));
            return result;
        };
        const auto scalar = [&](std::size_t pin) { return Byte(output(pin, false).channels[0]); };
        Compiled result;
        result.color = output(0, true).Srgb();
        result.cutoff = shading == Assets::Shading::Masked ? cutoff : 0;
        result.finish = {shading, scalar(2), scalar(1), scalar(4), output(3, true).Srgb()};
        return result;
    }

    std::map<std::string, Compiled> Library::Compile() const
    {
        Require(graphs.size() <= MaxGraphs && slots.size() <= MaxInstances, 0, "Material library is too large");
        for (const auto& [name, graph] : graphs)
        {
            Require(Label(name), 0, "Invalid master material name");
            graph.Compile();
        }
        std::map<std::string, Compiled> result;
        for (const auto& [slot, instance] : slots)
        {
            Require(!slot.empty() && graphs.contains(instance.graph), 0, "Missing master material for " + slot);
            result.emplace(slot, graphs.at(instance.graph).Compile(instance.overrides));
        }
        return result;
    }
}
