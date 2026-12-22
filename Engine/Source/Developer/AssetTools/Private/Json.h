#pragma once

#include <cstdint>
#include <map>
#include <string>
#include <string_view>
#include <variant>
#include <vector>

namespace Ace::AssetTools
{
    // Nested source data stays in the offline importer. The build descriptor
    // parser has a deliberately smaller grammar and no importer dependencies.
    struct Json
    {
        using List = std::vector<Json>;
        using Object = std::map<std::string, Json, std::less<>>;
        std::variant<std::monostate, bool, double, std::string, List, Object> value;

        static Json Parse(std::string_view text);
        const Object& Fields() const;
        const List& Items() const;
        const Json* Find(std::string_view key) const;
        const Json& At(std::string_view key) const;
        const Json& Index(std::size_t index) const;
        std::string String() const;
        float Number() const;
        std::uint32_t Uint() const;
        std::uint32_t Optional(std::string_view key, std::uint32_t fallback) const;
    };
}
