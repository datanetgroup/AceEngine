#include <MaterialEditor/Document.h>

#include <algorithm>
#include <stdexcept>

namespace Ace::Edit::Materials
{
    namespace
    {
        void Require(bool good, const char* message)
        {
            if (!good)
                throw std::invalid_argument(message);
        }

        // A partially connected expression can be wired before its arguments are known.
        // The compiler is authoritative once the graph is complete.
        std::string Result(const Graph& graph, Key id, std::map<Key, std::string>& cache)
        {
            if (!id)
                return "Value";
            auto [entry, fresh] = cache.try_emplace(id, "Value");
            if (!fresh)
                return entry->second;
            auto& type = entry->second;
            const auto& node = graph.nodes.at(id);
            if (node.op == Op::Color)
                type = "Color";
            else if (node.op == Op::Scalar)
                type = "Scalar";
            else
            {
                type = Result(graph, node.inputs[0], cache);
                if (node.op == Op::Multiply)
                {
                    const auto b = Result(graph, node.inputs[1], cache);
                    type = type == "Color" || b == "Color" ? "Color" :
                        type == "Scalar" && b == "Scalar" ? "Scalar" : "Value";
                }
                else if (type == "Value" && (node.op == Op::Add || node.op == Op::Mix))
                    type = Result(graph, node.inputs[1], cache);
            }
            return type;
        }

        Key& Input(Graph& graph, Port port)
        {
            Require(!port.output, "Select a material input");
            if (port.node == Surface)
                return graph.outputs.at(port.socket);
            auto& node = graph.nodes.at(port.node);
            Require(port.socket < Source::Inputs(node.op), "Missing expression input");
            return node.inputs.at(port.socket);
        }
    }

    std::string Document::Type(Port port) const
    {
        const auto* graph = Master();
        Require(graph, "Create or assign a graph to this slot");
        if (port.node == Surface)
        {
            Require(!port.output && port.socket < Source::Outputs.size(), "Missing surface input");
            return port.socket == 0 || port.socket == 3 ? "Color" : "Scalar";
        }
        const auto& node = graph->nodes.at(port.node);
        std::map<Key, std::string> cache;
        if (port.output)
        {
            Require(!port.socket, "Missing expression output");
            return Result(*graph, port.node, cache);
        }
        Require(port.socket < Source::Inputs(node.op), "Missing expression input");
        if ((node.op == Op::Power && port.socket == 1) || (node.op == Op::Mix && port.socket == 2))
            return "Scalar";
        if (node.op == Op::Add || node.op == Op::Mix)
            return Result(*graph, node.inputs[1 - port.socket], cache);
        return "Value";
    }

    GraphCanvas::Pin Document::Pin(Port port) const
    {
        return {port.node, port.socket, Type(port), port.output};
    }

    std::vector<std::pair<Port, Port>> Document::Links() const
    {
        std::vector<std::pair<Port, Port>> result;
        if (const auto* graph = Master())
        {
            const auto collect = [&](Key id, const auto& inputs) {
                for (Key i = 0; i < inputs.size(); ++i)
                    if (inputs[i])
                        result.push_back({{inputs[i], 0, true}, {id, i, false}});
            };
            for (const auto& [id, node] : graph->nodes)
                collect(id, node.inputs);
            collect(Surface, graph->outputs);
        }
        return result;
    }

    void Document::Connect(Port first, Port second)
    {
        if (!first.output)
            std::swap(first, second);
        const GraphCanvas::Schema schema(GraphCanvas::Rule::ScalarOrColor);
        auto from = Pin(first);
        const auto to = Pin(second);
        if (from.type == "Value")
            from.type = to.type;
        const auto wire = schema.Connect(from, to);
        std::vector<GraphCanvas::Link> existing;
        for (const auto& [a, b] : Links())
            if (b != second)
                existing.push_back({Pin(a), Pin(b)});
        schema.CheckCycles(existing, wire);
        Change([&](Graph& graph) { Input(graph, second) = first.node; });
    }

    void Document::Disconnect(Port port)
    {
        Pin(port);
        Change([&](Graph& graph) {
            if (port.output)
            {
                for (const auto& [from, to] : Links())
                    if (from == port)
                        Input(graph, to) = 0;
            }
            else
                Input(graph, port) = 0;
        });
    }
}
