#include <Reflection/Registry.h>

#include <algorithm>
#include <charconv>
#include <cmath>
#include <iomanip>
#include <locale>
#include <set>
#include <sstream>

namespace Ace::Reflect
{
    namespace
    {
        constexpr std::string_view Tags[]{"bool", "int", "float", "text", "object", "asset"};

        template<class T>
        T Number(std::string_view text)
        {
            T value{};
            const auto end = text.data() + text.size();
            const auto [pos, error] = std::from_chars(text.data(), end, value);
            if (error != std::errc{} || pos != end)
                throw std::runtime_error("Invalid number " + std::string(text));
            return value;
        }

        std::string Line(std::istream& input)
        {
            std::string line;
            if (!std::getline(input, line) || line.size() > 132096)
                throw std::runtime_error("Missing or oversized archive record");
            if (!line.empty() && line.back() == '\r')
                line.pop_back();
            return line;
        }

        std::string Token(std::istringstream& stream)
        {
            std::string token;
            if (!(stream >> token))
                throw std::runtime_error("Missing archive value");
            return token;
        }

        void End(std::istringstream& stream)
        {
            std::string extra;
            if (stream >> extra)
                throw std::runtime_error("Unexpected archive data " + extra);
        }
    }

    std::string Format(const Value& value)
    {
        if (const auto* boolean = std::get_if<bool>(&value))
            return *boolean ? "true" : "false";
        if (const auto* number = std::get_if<int>(&value))
            return std::to_string(*number);
        if (const auto* number = std::get_if<float>(&value))
        {
            char buffer[64];
            const auto [end, error] = std::to_chars(buffer, buffer + sizeof(buffer), *number);
            if (!std::isfinite(*number) || error != std::errc{})
                throw std::runtime_error("Invalid floating point value");
            return {buffer, end};
        }
        if (const auto* text = std::get_if<std::string>(&value))
            return *text;
        if (const auto* object = std::get_if<ObjectRef>(&value))
            return std::to_string(object->id);
        return std::to_string(std::get<AssetRef>(value).id);
    }

    Value Parse(const Value& example, std::string_view text)
    {
        if (std::holds_alternative<bool>(example))
        {
            if (text == "true" || text == "false")
                return text == "true";
            throw std::runtime_error("Expected true or false");
        }
        if (std::holds_alternative<int>(example))
            return Number<int>(text);
        if (std::holds_alternative<float>(example))
            return Number<float>(text);
        if (std::holds_alternative<std::string>(example))
            return std::string(text);
        if (std::holds_alternative<ObjectRef>(example))
            return ObjectRef{Number<std::uint64_t>(text), 0};
        return AssetRef{Number<std::uint64_t>(text), 0};
    }

    void Object::Save(std::ostream& out) const
    {
        std::ostringstream data;
        data.imbue(std::locale::classic());
        data << "AceProperties 1 " << record->type.id << ' ' << record->type.version << '\n';
        for (const auto& property : record->type.properties)
        {
            if (!property.info.save)
                continue;
            const auto value = record->fields.at(property.info.id).get(state);
            data << property.info.id << ' ' << Tags[value.index()] << ' ';
            if (const auto* text = std::get_if<std::string>(&value))
                data << std::quoted(*text);
            else
                data << Format(value);
            data << '\n';
        }
        data << "end\n";
        if (!(out << data.str()))
            throw std::runtime_error("Property archive write failed");
    }

    void Object::Load(std::istream& in, const References& references)
    {
        const auto& type = record->type;
        std::istringstream header(Line(in));
        if (Token(header) != "AceProperties" || Token(header) != "1" || Number<Id>(Token(header)) != type.id)
            throw std::runtime_error("Incompatible property archive or type");
        const auto version = Number<unsigned>(Token(header));
        if (!version || version > type.version)
            throw std::runtime_error("Unsupported schema for " + type.name);
        End(header);

        Object next(record);
        std::set<Id> assigned;
        for (;;)
        {
            const auto line = Line(in);
            if (line == "end")
                break;
            std::istringstream row(line);
            const auto id = Number<Id>(Token(row));
            const auto property = std::ranges::find_if(type.properties, [&](const Property& item) {
                return item.info.id == id || (id && version < type.version && item.info.previous == id);
            });
            if (property == type.properties.end() || !property->info.save)
                throw std::runtime_error("Unknown or unsaved field " + std::to_string(id));
            if (!assigned.insert(property->info.id).second)
                throw std::runtime_error("Duplicate field " + property->info.name);
            if (Token(row) != Tags[property->initial.index()])
                throw std::runtime_error("Incompatible type for " + property->info.name);
            std::string text;
            if (std::holds_alternative<std::string>(property->initial))
            {
                row >> std::ws;
                if (row.peek() != '"' || !(row >> std::quoted(text)))
                    throw std::runtime_error("Invalid quoted string for " + property->info.name);
            }
            else
                text = Token(row);
            End(row);
            next.Assign(*property, Parse(property->initial, text), references);
        }
        if (in.peek() != std::char_traits<char>::eof() || in.bad())
            throw std::runtime_error("Trailing archive data or read failure");
        state = std::move(next.state);
    }
}
