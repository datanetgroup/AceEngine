#include "Json.h"

#include <algorithm>
#include <charconv>
#include <cmath>
#include <limits>
#include <stdexcept>

namespace Ace::AssetTools
{
    namespace
    {
        class Parser
        {
        public:
            explicit Parser(std::string_view input) : text(input) {}

            Json Run()
            {
                auto result = Read(0);
                Space();
                if (pos != text.size())
                    Error("Unexpected trailing JSON data");
                return result;
            }

        private:
            std::string_view text;
            std::size_t pos{}, nodes{};

            [[noreturn]] void Error(const char* reason) const
            {
                const auto before = text.substr(0, pos);
                const auto line = std::ranges::count(before, '\n') + 1;
                const auto last = before.rfind('\n');
                const auto column = last == before.npos ? pos + 1 : pos - last;
                throw std::invalid_argument("JSON " + std::to_string(line) + ":" + std::to_string(column)
                    + " - " + reason);
            }

            void Space()
            {
                while (pos < text.size() && std::string_view(" \t\r\n").find(text[pos]) != text.npos)
                    ++pos;
            }

            bool Take(char c)
            {
                if (pos == text.size() || text[pos] != c)
                    return false;
                ++pos;
                return true;
            }

            unsigned Hex()
            {
                unsigned value{};
                for (int i = 0; i < 4; ++i)
                {
                    if (pos == text.size())
                        Error("Short Unicode escape");
                    const char c = text[pos++];
                    value *= 16;
                    if (c >= '0' && c <= '9')
                        value += unsigned(c - '0');
                    else if (c >= 'a' && c <= 'f')
                        value += unsigned(c - 'a') + 10;
                    else if (c >= 'A' && c <= 'F')
                        value += unsigned(c - 'A') + 10;
                    else
                        Error("Invalid Unicode escape");
                }
                return value;
            }

            void Unicode(std::string& out)
            {
                unsigned code = Hex();
                if (code >= 0xd800 && code < 0xdc00)
                {
                    if (!Take('\\') || !Take('u'))
                        Error("Missing surrogate");
                    const auto low = Hex();
                    if (low < 0xdc00 || low > 0xdfff)
                        Error("Invalid low surrogate");
                    code = 0x10000 + ((code - 0xd800) << 10) + low - 0xdc00;
                }
                else if (code >= 0xdc00 && code <= 0xdfff)
                    Error("Unexpected low surrogate");
                if (code < 128)
                {
                    out += char(code);
                    return;
                }
                const unsigned extra = code < 2048 ? 1u : code < 65536 ? 2u : 3u;
                const auto first = extra == 1 ? 0xc0u : extra == 2 ? 0xe0u : 0xf0u;
                out += char(first | (code >> (6 * extra)));
                for (unsigned i = extra; i > 0; --i)
                    out += char(0x80 | ((code >> (6 * (i - 1))) & 63));
            }

            std::string String()
            {
                if (!Take('"'))
                    Error("Expected a string");
                std::string result;
                while (pos < text.size())
                {
                    const char c = text[pos++];
                    if (c == '"')
                        return result;
                    if (static_cast<unsigned char>(c) < 32)
                        Error("Control character in string");
                    if (c != '\\')
                    {
                        result += c;
                        continue;
                    }
                    if (Take('u'))
                    {
                        Unicode(result);
                        continue;
                    }
                    constexpr std::string_view escaped = "\"\\/bfnrt";
                    const auto index = pos == text.size() ? escaped.npos : escaped.find(text[pos++]);
                    if (index == escaped.npos)
                        Error("Invalid string escape");
                    result += "\"\\/\b\f\n\r\t"[index];
                }
                Error("Unterminated string");
            }

            void Digits()
            {
                const auto start = pos;
                while (pos < text.size() && text[pos] >= '0' && text[pos] <= '9')
                    ++pos;
                if (start == pos)
                    Error("Expected decimal digits");
            }

            Json Number()
            {
                const auto begin = pos;
                Take('-');
                if (!Take('0'))
                    Digits();
                if (Take('.'))
                    Digits();
                if (Take('E') || Take('e'))
                {
                    if (!Take('+'))
                        Take('-');
                    Digits();
                }
                Json result;
                auto& number = result.value.emplace<double>();
                const auto conversion = std::from_chars(text.data() + begin, text.data() + pos, number);
                if (conversion.ec != std::errc{} || conversion.ptr != text.data() + pos || !std::isfinite(number))
                    Error("Invalid number");
                return result;
            }

            Json Read(unsigned depth)
            {
                if (depth > 64 || ++nodes > 500000)
                    Error("JSON exceeds importer limits");
                Space();
                Json result;
                if (Take('{'))
                {
                    auto& fields = result.value.emplace<Json::Object>();
                    Space();
                    if (Take('}'))
                        return result;
                    do
                    {
                        Space();
                        auto key = String();
                        Space();
                        if (!Take(':'))
                            Error("Expected ':'");
                        if (!fields.emplace(std::move(key), Read(depth + 1)).second)
                            Error("Duplicate object key");
                        Space();
                    } while (Take(','));
                    if (!Take('}'))
                        Error("Unterminated object");
                }
                else if (Take('['))
                {
                    auto& list = result.value.emplace<Json::List>();
                    Space();
                    if (Take(']'))
                        return result;
                    do
                    {
                        list.push_back(Read(depth + 1));
                        Space();
                    } while (Take(','));
                    if (!Take(']'))
                        Error("Unterminated array");
                }
                else if (pos < text.size() && text[pos] == '"')
                    result.value = String();
                else if (text.substr(pos, 4) == "null")
                    pos += 4;
                else if (text.substr(pos, 4) == "true")
                {
                    result.value = true;
                    pos += 4;
                }
                else if (text.substr(pos, 5) == "false")
                {
                    result.value = false;
                    pos += 5;
                }
                else
                    return Number();
                return result;
            }
        };

        template<class T>
        const T& As(const Json& item, const char* type)
        {
            if (const auto* result = std::get_if<T>(&item.value))
                return *result;
            throw std::invalid_argument(std::string("Expected JSON ") + type);
        }
    }

    Json Json::Parse(std::string_view text) { return Parser(text).Run(); }
    const Json::Object& Json::Fields() const { return As<Object>(*this, "object"); }
    const Json::List& Json::Items() const { return As<List>(*this, "array"); }

    const Json* Json::Find(std::string_view key) const
    {
        const auto& fields = Fields();
        const auto it = fields.find(key);
        return it == fields.end() ? nullptr : &it->second;
    }

    const Json& Json::At(std::string_view key) const
    {
        if (const auto* item = Find(key))
            return *item;
        throw std::invalid_argument("Missing JSON field " + std::string(key));
    }

    const Json& Json::Index(std::size_t index) const
    {
        const auto& list = Items();
        if (index >= list.size())
            throw std::invalid_argument("Bad source index " + std::to_string(index));
        return list[index];
    }

    std::string Json::String() const { return As<std::string>(*this, "string"); }

    float Json::Number() const
    {
        const auto number = As<double>(*this, "number");
        if (std::abs(number) > std::numeric_limits<float>::max())
            throw std::invalid_argument("Expected a finite float");
        return static_cast<float>(number);
    }

    std::uint32_t Json::Uint() const
    {
        const auto number = As<double>(*this, "number");
        if (number < 0 || number > std::numeric_limits<std::uint32_t>::max() || std::trunc(number) != number)
            throw std::invalid_argument("Expected an unsigned integer");
        return static_cast<std::uint32_t>(number);
    }

    std::uint32_t Json::Optional(std::string_view key, std::uint32_t fallback) const
    {
        const auto* item = Find(key);
        return item ? item->Uint() : fallback;
    }
}
