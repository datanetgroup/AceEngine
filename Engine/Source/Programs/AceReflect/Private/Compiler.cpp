#include "Compiler.h"

#include <algorithm>
#include <charconv>
#include <cmath>
#include <cstdint>
#include <fstream>
#include <regex>
#include <set>
#include <sstream>
#include <stdexcept>
#include <string_view>

namespace Ace::ReflectTool
{
    namespace
    {
        using Strings = std::vector<std::string>;

        std::string Trim(std::string_view text)
        {
            constexpr auto space = " \t\r";
            const auto first = text.find_first_not_of(space);
            if (first == text.npos)
                return {};
            return std::string(text.substr(first, text.find_last_not_of(space) - first + 1));
        }

        void Require(bool valid, const std::string& reason)
        {
            if (!valid)
                throw std::runtime_error(reason);
        }

        Strings Split(std::string_view text, char delimiter)
        {
            Strings result;
            bool quoted = false;
            std::size_t start = 0;
            for (std::size_t i = 0; i < text.size(); ++i)
            {
                if (text[i] == '"')
                    quoted = !quoted;
                if (text[i] == delimiter && !quoted)
                {
                    result.push_back(Trim(text.substr(start, i - start)));
                    start = i + 1;
                }
            }
            Require(!quoted, "Missing closing quote");
            result.push_back(Trim(text.substr(start)));
            return result;
        }

        bool Identifier(const std::string& text)
        {
            static const std::regex pattern("[a-zA-Z][a-zA-Z0-9_]*");
            return std::regex_match(text, pattern);
        }

        std::string Label(const std::string& value, bool strip)
        {
            Require(value.size() >= 2 && value.front() == '"' && value.back() == '"'
                && value.find_first_of("\\\"", 1) == value.size() - 1, "Expected plain quoted label");
            return strip ? "\"\"" : value;
        }

        template<class T>
        T Number(const std::string& text)
        {
            T value{};
            const auto end = text.data() + text.size();
            const auto [pos, error] = std::from_chars(text.data(), end, value);
            Require(error == std::errc{} && pos == end, "Invalid number " + text);
            return value;
        }

        std::string Id(std::set<std::uint32_t>& ids, const std::string& text)
        {
            const auto value = Number<std::uint32_t>(text);
            Require(value && ids.insert(value).second, "Zero or duplicate ID " + text);
            return std::to_string(value) + "u";
        }

        std::string Version(const std::string& text)
        {
            const auto value = Number<std::uint32_t>(text);
            Require(value != 0, "Version must be positive");
            return std::to_string(value) + "u";
        }

        void Scalar(const std::string& name)
        {
            Require(name == "float" || name == "int" || name == "bool" || name == "std::string"
                || name == "Ace::Reflect::ObjectRef" || name == "Ace::Reflect::AssetRef",
                "Unsupported scalar type " + name);
        }

        struct Parser
        {
            bool strip{};
            std::string scope, line;
            unsigned lineNumber{};
            std::ifstream input;
            std::ostringstream body;
            std::set<std::uint32_t> typeIds, members;
            std::set<std::string> typeNames, names;

            bool Read()
            {
                while (std::getline(input, line))
                {
                    ++lineNumber;
                    line = Trim(line);
                    if (line.empty() || line.starts_with("//"))
                        continue;
                    return true;
                }
                Require(input.eof() && !input.bad(), "Cannot read header");
                return false;
            }

            void Next()
            {
                Require(Read(), "Unexpected end of annotated declaration");
            }

            Strings Marker(const std::string& keyword, std::size_t minimum, std::size_t maximum) const
            {
                Require(line.starts_with(keyword + "(") && line.ends_with(')'), "Expected " + keyword + "(...)");
                const auto parts = Split(std::string_view(line).substr(keyword.size() + 1,
                    line.size() - keyword.size() - 2), ',');
                Require(parts.size() >= minimum && parts.size() <= maximum, "Invalid argument count for " + keyword);
                return parts;
            }

            std::string TypeName(const std::string& name)
            {
                Require(!scope.empty(), "An annotated type requires namespace Ace::Name");
                const auto full = scope + "::" + name;
                Require(typeNames.insert(full).second, "Duplicate type " + full);
                return full;
            }

            void Enum()
            {
                const auto fields = Marker("ACE_ENUM", 3, 3);
                const auto id = Id(typeIds, fields[0]);
                const auto version = Version(fields[1]);
                const auto display = Label(fields[2], strip);
                Next();
                static const std::regex pattern(R"(enum class ([A-Za-z][A-Za-z0-9_]*) *\{([^}]+)\};)");
                std::smatch match;
                Require(std::regex_match(line, match, pattern), "Expected enum class Name { Item = 1, Other = 2 };");
                const auto name = TypeName(match[1]);
                body << "    registry.RegisterEnum(" << id << ", " << version << ", \"" << name << "\", "
                     << display << ", {\n";
                std::set<int> values;
                std::set<std::string> items;
                for (const auto& entry : Split(match[2].str(), ','))
                {
                    const auto pair = Split(entry, '=');
                    Require(pair.size() == 2 && Identifier(pair[0]), "Expected enumerator with explicit integer");
                    Require(values.insert(Number<int>(pair[1])).second && items.insert(pair[0]).second,
                        "Duplicate enumerator " + pair[0]);
                    body << "        {\"" << pair[0] << "\", static_cast<int>(" << name << "::" << pair[0] << ")},\n";
                }
                body << "    });\n";
            }

            void Property()
            {
                const auto parts = Marker("ACE_FIELD", 5, 8);
                Require(parts.size() != 6, "Specify both range limits");
                const auto id = Id(members, parts[0]);
                const auto display = Label(parts[1], strip);
                const auto group = Label(parts[2], strip);
                const auto units = Label(parts[3], false);
                std::set<std::string> flags;
                for (const auto& flag : Split(parts[4], '|'))
                    Require((flag == "Edit" || flag == "Save" || flag == "Script") && flags.insert(flag).second,
                        "Unknown or duplicate property permission " + flag);
                std::string range = "{}";
                if (parts.size() >= 7 && (parts[5] != "None" || parts[6] != "None"))
                {
                    const auto low = Number<float>(parts[5]), high = Number<float>(parts[6]);
                    Require(std::isfinite(low) && std::isfinite(high) && low <= high, "Invalid property range");
                    // Round-trip through float to avoid copying arbitrary source tokens.
                    std::ostringstream limits;
                    limits.precision(9);
                    limits << "Range{float(" << low << "), float(" << high << ")}";
                    range = limits.str();
                }
                const auto previous = parts.size() == 8 ? Id(members, parts[7]) : "0";
                Require(parts.size() < 8 || flags.contains("Save"), "Alias requires Save permission");
                Next();
                static const std::regex pattern(R"(([A-Za-z0-9_:]+) +([A-Za-z][A-Za-z0-9_]*) *(= *[^;]+|\{[^;]*\});)");
                std::smatch match;
                Require(std::regex_match(line, match, pattern), "Expected a public field with an explicit default");
                const std::string type = match[1], name = match[2];
                Scalar(type);
                Require(range == "{}" || type == "int" || type == "float", "Range on nonnumeric field");
                Require(names.insert(name).second, "Duplicate member " + name);
                body << "        type.Add(Field{" << id << ", \"" << name << "\", " << display << ", " << group
                     << ", " << units << ", " << flags.contains("Edit") << ", " << flags.contains("Save")
                     << ", " << flags.contains("Script") << ", " << range << ", " << previous << "}, &T::" << name << ");\n";
            }

            void Function(bool event)
            {
                const auto parts = Marker(event ? "ACE_EVENT" : "ACE_CALL", 3, 3);
                const auto id = Id(members, parts[0]);
                const auto display = Label(parts[1], strip);
                Require(parts[2] == "Script" || parts[2] == "Internal", "Expected Script or Internal");
                Next();
                static const std::regex pattern(R"(void +([A-Za-z][A-Za-z0-9_]*)\(([A-Za-z0-9_:]+( +[A-Za-z][A-Za-z0-9_]*)?)?\);)");
                std::smatch match;
                Require(std::regex_match(line, match, pattern), "Unsupported signature, expected void Name() or void Name(Value)");
                const std::string name = match[1];
                const auto parameter = Split(match[2].str(), ' ').front();
                if (!parameter.empty())
                    Scalar(parameter);
                Require(names.insert(name).second, "Duplicate member " + name);
                body << "        type.Add(Method{" << id << ", \"" << name << "\", " << display << ", "
                     << (parts[2] == "Script") << ", " << event << "}, static_cast<void (T::*)(" << parameter
                     << ")>(&T::" << name << "));\n";
            }

            void Record()
            {
                const auto parts = Marker("ACE_RECORD", 4, 4);
                const auto& kind = parts[0];
                Require(kind == "Struct" || kind == "Class" || kind == "Component", "Unknown record category " + kind);
                const auto id = Id(typeIds, parts[1]);
                const auto version = Version(parts[2]);
                const auto display = Label(parts[3], strip);
                Next();
                static const std::regex pattern(R"((struct|class) ([A-Za-z][A-Za-z0-9_]*))");
                std::smatch match;
                Require(std::regex_match(line, match, pattern), "Expected struct Name or class Name with no bases");
                const auto name = TypeName(match[2]);
                bool visible = match[1] == "struct";
                members.clear();
                names.clear();
                body << "    {\n        using T = ::" << name << ";\n"
                     << "        Schema<T> type(" << id << ", " << version << ", Kind::" << kind << ", \""
                     << name << "\", " << display << ");\n";
                Next();
                Require(line == "{", "Expected opening brace on its own line");
                for (;;)
                {
                    Next();
                    if (line == "};")
                        break;
                    if (line == "private:" || line == "protected:" || line == "public:")
                    {
                        visible = line == "public:";
                        continue;
                    }
                    Require(!line.starts_with('#') && !line.starts_with("struct ") && !line.starts_with("class ")
                        && !line.starts_with("private:") && !line.starts_with("protected:"), "Unsupported record syntax");
                    if (!line.starts_with("ACE_"))
                        continue;
                    Require(visible, "Cannot expose a private or protected member");
                    if (line.starts_with("ACE_FIELD("))
                        Property();
                    else if (line.starts_with("ACE_CALL(") || line.starts_with("ACE_EVENT("))
                        Function(line.starts_with("ACE_EVENT("));
                    else
                        throw std::runtime_error("Unknown annotation " + line);
                }
                body << "        registry.Register(std::move(type));\n    }\n";
            }

            void File(const fs::path& path)
            {
                lineNumber = 0;
                scope.clear();
                input = std::ifstream(path);
                const auto count = typeIds.size();
                try
                {
                    Require(input.good(), "Cannot open input");
                    while (Read())
                    {
                        if (line.starts_with("namespace "))
                        {
                            static const std::regex pattern(R"(namespace (Ace(::[a-zA-Z][a-zA-Z0-9_]*)+))");
                            std::smatch match;
                            Require(std::regex_match(line, match, pattern), "Use namespace Ace::Name on its own line");
                            scope = match[1];
                            Next();
                            Require(line == "{", "Expected namespace brace");
                        }
                        else if (line == "}")
                            scope.clear();
                        else if (line.starts_with("ACE_RECORD("))
                            Record();
                        else if (line.starts_with("ACE_ENUM("))
                            Enum();
                        else if (line.starts_with("ACE_"))
                            throw std::runtime_error("Invalid annotation outside a record " + line);
                    }
                    Require(typeIds.size() != count, "No annotated types");
                }
                catch (const std::exception& error)
                {
                    throw std::runtime_error(path.generic_string() + ":" + std::to_string(lineNumber)
                        + ": " + error.what());
                }
            }
        };
    }

    std::string Compile(const std::string& module, const std::vector<fs::path>& headers, bool strip)
    {
        Require(Identifier(module) && !headers.empty(), "Expected a module and public headers");
        Parser parser;
        parser.strip = strip;
        std::ostringstream result;
        result << "// Generated by AceReflect. Edit the annotated declarations.\n"
               << "#include <Reflection/Registry.h>\n";
        for (const auto& header : headers)
        {
            const auto path = fs::absolute(header).generic_string();
            const auto pos = path.rfind("/Public/");
            Require(pos != path.npos && path.find_first_of("<>\"\n\r") == path.npos, "Expected a Public header " + path);
            parser.File(header);
            result << "#include <" << path.substr(pos + 8) << ">\n";
        }
        result << "\nnamespace Ace::Reflect\n{\n    void Register" << module << "(Registry& destination)\n    {\n"
               << "    auto registry = destination;\n" << parser.body.str()
               << "    destination = std::move(registry);\n    }\n}\n";
        return result.str();
    }
}
