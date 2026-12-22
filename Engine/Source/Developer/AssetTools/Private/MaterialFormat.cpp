#include <AssetTools/Materials.h>

#include <bit>
#include <iomanip>
#include <istream>
#include <ostream>

namespace Ace::AssetTools::Materials
{
    namespace
    {
        void Check(bool good)
        {
            if (!good)
                throw std::invalid_argument("Invalid material graph record");
        }

        // Preserve the exact float across saves, independent of the current number format.
        void WriteValue(std::ostream& out, const Value& value)
        {
            if (const auto* number = std::get_if<float>(&value))
                out << " scalar " << std::bit_cast<std::uint32_t>(*number);
            else
                out << " rgb " << std::get<std::uint32_t>(value);
        }

        Value ReadValue(std::istream& in)
        {
            std::string type;
            std::uint32_t data{};
            Check(bool(in >> type >> data));
            if (type == "scalar")
                return std::bit_cast<float>(data);
            Check(type == "rgb");
            return data;
        }
    }

    void Library::Write(std::ostream& out) const
    {
        out << "materials " << graphs.size() << ' ' << slots.size() << '\n';
        for (const auto& [name, graph] : graphs)
        {
            out << "master " << std::quoted(name) << ' ' << std::uint32_t(graph.shading) << ' ' << graph.cutoff
                << ' ' << graph.nodes.size();
            for (const auto pin : graph.outputs)
                out << ' ' << pin;
            out << '\n';
            for (const auto& [id, node] : graph.nodes)
            {
                out << "node " << id << ' ' << int(node.op) << ' ' << node.x << ' ' << node.y
                    << ' ' << std::quoted(node.parameter);
                WriteValue(out, node.value);
                for (const auto pin : node.inputs)
                    out << ' ' << pin;
                out << '\n';
            }
        }
        for (const auto& [name, instance] : slots)
        {
            out << "instance " << std::quoted(name) << ' ' << std::quoted(instance.graph)
                << ' ' << instance.overrides.size() << '\n';
            for (const auto& [key, value] : instance.overrides)
            {
                out << "override " << key;
                WriteValue(out, value);
                out << '\n';
            }
        }
    }

    Library Library::Read(std::istream& in)
    {
        Library library;
        std::string tag, name;
        unsigned masters{}, instances{};
        Check(bool(in >> tag >> masters >> instances) && tag == "materials" &&
            masters <= MaxGraphs && instances <= MaxInstances);
        for (unsigned i = 0; i < masters; ++i)
        {
            Graph graph;
            unsigned mode{}, count{};
            Check(bool(in >> tag >> std::quoted(name) >> mode >> graph.cutoff >> count) &&
                tag == "master" && count <= MaxNodes);
            graph.shading = Assets::Shading(mode);
            for (auto& pin : graph.outputs)
                Check(bool(in >> pin));
            for (unsigned j = 0; j < count; ++j)
            {
                Key id{};
                Node node;
                unsigned op{};
                Check(bool(in >> tag >> id >> op >> node.x >> node.y >> std::quoted(node.parameter))
                    && tag == "node" && op < Operations.size());
                node.op = Operations[op];
                node.value = ReadValue(in);
                for (auto& pin : node.inputs)
                    Check(bool(in >> pin));
                Check(graph.nodes.emplace(id, std::move(node)).second);
            }
            Check(library.graphs.emplace(name, std::move(graph)).second);
        }
        for (unsigned i = 0; i < instances; ++i)
        {
            Instance instance;
            unsigned count{};
            Check(bool(in >> tag >> std::quoted(name) >> std::quoted(instance.graph) >> count) &&
                tag == "instance" && count <= MaxNodes);
            for (unsigned j = 0; j < count; ++j)
            {
                Key id{};
                Check(bool(in >> tag >> id) && tag == "override");
                Check(instance.overrides.emplace(id, ReadValue(in)).second);
            }
            Check(library.slots.emplace(name, std::move(instance)).second);
        }
        library.Compile();
        return library;
    }
}
