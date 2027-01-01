#include <AgentAI/StateTree.h>

#include <iomanip>
#include <limits>
#include <sstream>
#include <stdexcept>

namespace Ace::AI
{
    namespace
    {
        void ReadFields(std::istream& in, const char* expected, auto&&... fields)
        {
            std::string tag;
            if (!(in >> tag) || tag != expected || !(in >> ... >> fields))
                throw std::invalid_argument(std::string("Invalid AI record. Expected ") + expected);
        }

        void WriteTest(std::ostream& out, Test test)
        {
            out << ' ' << unsigned(test.kind) << ' ' << test.value << ' ' << test.field;
        }

        Test ReadTest(std::istream& in)
        {
            unsigned kind{};
            Test test;
            if (!(in >> kind >> test.value >> test.field) || kind > unsigned(Condition::HasText))
                throw std::invalid_argument("Invalid State Tree condition");
            test.kind = Condition(kind);
            return test;
        }
    }

    void Query::Write(std::ostream& out) const
    {
        out << "query " << unsigned(candidates) << ' ' << unsigned(rank) << ' ' << minimum << ' ' << maximum << '\n';
    }

    Query Query::Read(std::istream& in)
    {
        Query result;
        unsigned filter{}, order{};
        ReadFields(in, "query", filter, order, result.minimum, result.maximum);
        if (filter > unsigned(Candidates::Actors) || order > unsigned(Rank::Farthest))
            throw std::invalid_argument("Invalid Environment Query settings");
        result.candidates = Candidates(filter);
        result.rank = Rank(order);
        result.Validate();
        return result;
    }

    void StateTree::Write(std::ostream& out) const
    {
        out << "hierarchy " << memorySeconds << ' ' << stopDistance << ' ' << states.size() << '\n';
        for (const auto& state : states)
        {
            out << "branch " << state.id << ' ' << state.parent << ' ' << std::quoted(state.name);
            WriteTest(out, state.enter);
            out << ' ' << unsigned(state.task) << ' ' << state.write << ' ' << state.transitions.size() << '\n';
            for (const auto& link : state.transitions)
            {
                out << "on " << link.target;
                WriteTest(out, link.when);
                out << '\n';
            }
        }
    }

    StateTree StateTree::Read(std::istream& in)
    {
        StateTree tree;
        unsigned count{};
        ReadFields(in, "hierarchy", tree.memorySeconds, tree.stopDistance, count);
        if (!count || count > 64)
            throw std::invalid_argument("Invalid State Tree size");
        for (unsigned i = 0; i < count; ++i)
        {
            State state;
            unsigned task{}, links{};
            ReadFields(in, "branch", state.id, state.parent, std::quoted(state.name));
            state.enter = ReadTest(in);
            if (!(in >> task >> state.write >> links) || links > 8 || task > unsigned(Task::SetFalse))
                throw std::invalid_argument("Invalid State Tree task or transitions");
            state.task = Task(task);
            for (unsigned j = 0; j < links; ++j)
            {
                Transition link;
                ReadFields(in, "on", link.target);
                link.when = ReadTest(in);
                state.transitions.push_back(link);
            }
            tree.states.push_back(std::move(state));
        }
        return tree;
    }

    std::string Program::Encode() const
    {
        Validate();
        std::ostringstream out;
        out << std::setprecision(std::numeric_limits<float>::max_digits10) << "AceAI 1 " << fields.size() << '\n';
        for (const auto& [id, field] : fields)
            out << "key " << id << ' ' << field.value.index() << ' ' << std::quoted(field.name)
                << ' ' << std::quoted(Reflect::Format(field.value)) << '\n';
        query.Write(out);
        tree.Write(out);
        out << "end\n";
        if (!out || out.view().size() > 512 * 1024)
            throw std::invalid_argument("State Tree program too large");
        return out.str();
    }

    Program Program::Decode(const std::string& data)
    {
        if (data.size() > 512 * 1024)
            throw std::invalid_argument("State Tree program too large");
        Program result;
        std::istringstream in(data);
        unsigned version{}, count{};
        ReadFields(in, "AceAI", version, count);
        if (version != 1 || count > 128)
            throw std::invalid_argument("Unknown State Tree program format");
        const Reflect::Value types[]{false, 0, 0.f, std::string{}};
        for (unsigned i = 0; i < count; ++i)
        {
            Key id{};
            unsigned tag{};
            std::string name, value;
            ReadFields(in, "key", id, tag, std::quoted(name), std::quoted(value));
            if (tag >= std::size(types) || !result.fields.emplace(id, Field{name, Reflect::Parse(types[tag], value)}).second)
                throw std::invalid_argument("Invalid Blackboard key");
        }
        result.query = Query::Read(in);
        result.tree = StateTree::Read(in);
        std::string end;
        if (!(in >> end) || end != "end" || !(in >> std::ws).eof())
            throw std::invalid_argument("Unexpected State Tree program data");
        result.Validate();
        return result;
    }
}
