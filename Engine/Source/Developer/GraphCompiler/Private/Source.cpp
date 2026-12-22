#include <GraphCompiler/Source.h>

#include <algorithm>
#include <iomanip>
#include <limits>
#include <set>
#include <sstream>

namespace Ace::Graph
{
    namespace
    {
        void Require(bool good, const char* message)
        {
            if (!good)
                throw std::invalid_argument(message);
        }

        void Label(const std::string& text)
        {
            Require(text.size() <= 128 && std::ranges::none_of(text, [](unsigned char ch) { return ch < 32; }),
                "Invalid graph label");
        }

        void ValueOut(std::ostream& out, const Value& value)
        {
            CheckValue(value);
            out << unsigned(TypeOf(value)) << ' ' << std::quoted(Reflect::Format(value));
        }

        Value ValueIn(std::istream& in)
        {
            unsigned pin{};
            std::string text;
            Require(bool(in >> pin >> std::quoted(text)) && pin && pin <= unsigned(Pin::Text), "Invalid graph value");
            return Reflect::Parse(Default(Pin(pin)), text);
        }
    }

    Key Source::Add(Operation action, int x, int y)
    {
        Require(nodes.size() < MaxNodes && nextNode < std::numeric_limits<Key>::max(), "No node IDs available");
        const auto id = nextNode++;
        nodes.emplace(id, Node{std::move(action), 0, 0, 0, x, y});
        return id;
    }

    Key Source::Declare(std::string name, Value initial, bool exposed)
    {
        Require(variables.size() < MaxVariables && nextVariable < std::numeric_limits<Key>::max(),
            "No variable IDs available");
        CheckValue(initial);
        const auto id = nextVariable++;
        variables.emplace(id, Declaration{std::move(name), {std::move(initial), exposed}});
        return id;
    }

    void Source::Remove(Key key)
    {
        nodes.erase(key);
        for (auto& [id, node] : nodes)
        {
            if (node.next == key) node.next = 0;
            if (node.other == key) node.other = 0;
            if (node.input == key) node.input = 0;
        }
    }

    void Source::Check() const
    {
        Require(nodes.size() <= MaxNodes && variables.size() <= MaxVariables && nextNode && nextVariable,
            "Invalid graph table");
        std::set<std::string> names;
        for (const auto& [id, decl] : variables)
        {
            Require(id && id < nextVariable && !decl.name.empty() && names.insert(decl.name).second,
                "Invalid or duplicate variable");
            Label(decl.name);
            CheckValue(decl.data.initial);
        }
        for (const auto& [id, node] : nodes)
        {
            Require(id && id < nextNode && node.action.op <= Op::Send && node.action.pin <= Pin::Text,
                "Invalid node, operation or pin");
            Require(node.x >= -100000 && node.x <= 100000 && node.y >= -100000 && node.y <= 100000,
                "Node position out of range");
            Label(node.note);
            CheckValue(node.action.literal);
            Require(!node.action.Interface() || std::holds_alternative<std::string>(node.action.literal),
                "Expected an interface name");
        }
    }

    std::string Source::Encode() const
    {
        Check();
        std::ostringstream out;
        const bool extended = std::ranges::any_of(nodes, [](const auto& pair) { return pair.second.action.RequiresV2(); });
        out << (extended ? "AceGraph 2 " : "AceGraph 1 ") << nextNode << ' ' << nextVariable
            << ' ' << nodes.size() << ' ' << variables.size() << '\n';
        for (const auto& [key, decl] : variables)
        {
            out << "var " << key << ' ' << std::quoted(decl.name) << ' ' << decl.data.exposed << ' ';
            ValueOut(out, decl.data.initial);
            out << '\n';
        }
        for (const auto& [key, node] : nodes)
        {
            const auto& a = node.action;
            out << "node " << key << ' ' << unsigned(a.op) << ' ' << unsigned(a.pin) << ' ' << a.target.actor
                << ' ' << a.target.component << ' ' << a.target.type << ' ' << a.target.member << ' ' << a.symbol
                << ' ' << node.input << ' ' << node.next << ' ' << node.other << ' ' << node.x << ' ' << node.y
                << ' ' << std::quoted(node.note) << ' ';
            ValueOut(out, a.literal);
            out << '\n';
        }
        out << "end\n";
        Require(out.good() && out.view().size() <= 2 * 1024 * 1024, "Graph source too large");
        return out.str();
    }

    Source Source::Decode(const std::string& data)
    {
        Require(data.size() <= 2 * 1024 * 1024, "Graph source too large");
        std::istringstream input(data);
        Source source;
        std::string tag;
        unsigned version{}, nodeCount{}, variableCount{};
        Require(bool(input >> tag >> version >> source.nextNode >> source.nextVariable >> nodeCount >> variableCount)
            && tag == "AceGraph" && (version == 1 || version == 2) && nodeCount <= MaxNodes && variableCount <= MaxVariables,
            "Incompatible AceGraph source");
        for (unsigned i = 0; i < variableCount; ++i)
        {
            Key id{};
            Declaration decl;
            Require(bool(input >> tag >> id >> std::quoted(decl.name) >> decl.data.exposed) && tag == "var",
                "Invalid graph variable");
            decl.data.initial = ValueIn(input);
            Require(source.variables.emplace(id, std::move(decl)).second, "Duplicate variable ID");
        }
        for (unsigned i = 0; i < nodeCount; ++i)
        {
            Node n;
            auto& a = n.action;
            Key id{};
            unsigned opcode{}, pin{};
            Require(bool(input >> tag >> id >> opcode >> pin >> a.target.actor >> a.target.component
                >> a.target.type >> a.target.member >> a.symbol >> n.input >> n.next >> n.other >> n.x >> n.y
                >> std::quoted(n.note)) && tag == "node" && opcode <= unsigned(Op::Send) && pin <= unsigned(Pin::Text),
                "Malformed graph node");
            a.op = Op(opcode);
            a.pin = Pin(pin);
            Require(version == 2 || !a.RequiresV2(), "This node requires AceGraph 2");
            a.literal = ValueIn(input);
            Require(source.nodes.emplace(id, std::move(n)).second, "Duplicate node ID");
        }
        Require(bool(input >> tag) && tag == "end", "Missing graph end");
        input >> std::ws;
        Require(input.eof() && !input.bad(), "Unexpected data after graph");
        source.Check();
        return source;
    }
}
