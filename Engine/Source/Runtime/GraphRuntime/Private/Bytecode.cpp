#include <GraphRuntime/Program.h>

#include <algorithm>
#include <bit>
#include <limits>

namespace Ace::Graph
{
    namespace
    {
        constexpr std::string_view Magic = "AceCode";
        unsigned Version(const std::vector<Instruction>& code)
        {
            return std::ranges::any_of(code, [](const auto& step) { return step.action.RequiresV2(); }) ? 2u : 1u;
        }

        void Require(bool ok)
        {
            if (!ok)
                throw std::invalid_argument("Invalid or incompatible AceCode stream");
        }

        struct Writer
        {
            std::string data{Magic};

            void Byte(unsigned n)
            {
                Require(n <= 255);
                data.push_back(static_cast<char>(n));
            }

            void Word(Key n)
            {
                for (unsigned i = 0; i < 32; i += 8)
                    Byte((n >> i) & 255);
            }

            void Long(Id n)
            {
                Word(static_cast<Key>(n));
                Word(static_cast<Key>(n >> 32));
            }

            void Scalar(const Value& value)
            {
                CheckValue(value);
                const auto type = TypeOf(value);
                Byte(unsigned(type));
                switch (type)
                {
                case Pin::Bool: Byte(std::get<bool>(value)); break;
                case Pin::Int: Word(std::bit_cast<Key>(std::get<int>(value))); break;
                case Pin::Float: Word(std::bit_cast<Key>(std::get<float>(value))); break;
                case Pin::Text:
                {
                    const auto& text = std::get<std::string>(value);
                    Word(static_cast<Key>(text.size()));
                    data += text;
                    break;
                }
                default: Require(false);
                }
            }
        };

        struct Reader
        {
            std::string_view data;

            std::string_view Take(std::size_t count)
            {
                Require(count <= data.size());
                const auto part = data.substr(0, count);
                data.remove_prefix(count);
                return part;
            }

            unsigned Byte() { return static_cast<unsigned char>(Take(1).front()); }

            bool Flag()
            {
                const auto n = Byte();
                Require(n < 2);
                return n != 0;
            }

            Key Word()
            {
                Key n{};
                for (unsigned i = 0; i < 32; i += 8)
                    n |= Byte() << i;
                return n;
            }

            Id Long()
            {
                const Id low = Word();
                return low | (Id{Word()} << 32);
            }

            Value Scalar()
            {
                Value result;
                switch (Pin(Byte()))
                {
                case Pin::Bool: result = Flag(); break;
                case Pin::Int: result = std::bit_cast<int>(Word()); break;
                case Pin::Float: result = std::bit_cast<float>(Word()); break;
                case Pin::Text:
                {
                    const auto count = Word();
                    Require(count <= MaxString);
                    result = std::string(Take(count));
                    break;
                }
                default: Require(false);
                }
                CheckValue(result);
                return result;
            }
        };
    }

    std::string Program::Encode() const
    {
        Require(asset && code.size() <= MaxNodes && variables.size() <= MaxVariables);
        Writer out;
        out.Byte(Version(code));
        out.Long(asset);
        out.Word(static_cast<Key>(variables.size()));
        for (const auto& [id, variable] : variables)
        {
            out.Word(id);
            out.Byte(variable.exposed);
            out.Scalar(variable.initial);
        }
        out.Word(static_cast<Key>(code.size()));
        for (const auto& item : code)
        {
            const auto& a = item.action;
            out.Word(item.node);
            out.Byte(unsigned(a.op));
            out.Byte(unsigned(a.pin));
            out.Word(item.input);
            out.Word(item.next);
            out.Word(item.other);
            if (a.Native())
            {
                out.Long(a.target.actor);
                out.Long(a.target.component);
                out.Word(a.target.type);
                out.Word(a.target.member);
            }
            if (a.op == Op::Load || a.op == Op::Store || a.ReferencesEntry())
                out.Word(a.symbol);
            if (a.op == Op::Literal || a.Interface())
                out.Scalar(a.literal);
        }
        return std::move(out.data);
    }

    Program Program::Decode(std::string_view bytes)
    {
        Reader in{bytes};
        Require(in.Take(Magic.size()) == Magic);
        const auto version = in.Byte();
        Require(version == 1 || version == 2);
        Program program;
        program.asset = in.Long();
        const auto count = in.Word();
        Require(program.asset && count <= MaxVariables);
        for (Key i = 0; i < count; ++i)
        {
            const auto id = in.Word();
            const auto exposed = in.Flag();
            Require(id && program.variables.emplace(id, Variable{in.Scalar(), exposed}).second);
        }
        const auto length = in.Word();
        Require(length && length <= MaxNodes);
        for (Key i = 0; i < length; ++i)
        {
            Instruction item;
            item.node = in.Word();
            auto& a = item.action;
            a.op = Op(in.Byte());
            a.pin = Pin(in.Byte());
            Require(a.op <= Op::Send && a.pin <= Pin::Text);
            item.input = in.Word();
            item.next = in.Word();
            item.other = in.Word();
            if (a.Native())
                a.target = {in.Long(), in.Long(), in.Word(), in.Word()};
            if (a.op == Op::Load || a.op == Op::Store || a.ReferencesEntry())
                a.symbol = in.Word();
            if (a.op == Op::Literal || a.Interface())
                a.literal = in.Scalar();
            program.code.push_back(std::move(item));
        }
        Require(in.data.empty() && version == Version(program.code));
        return program;
    }
}
