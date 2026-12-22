#include <Projects/Descriptor.h>

#include <algorithm>
#include <fstream>
#include <set>
#include <stdexcept>

namespace Ace::Projects
{
    namespace
    {
        void Expect(std::istream& in, char ch)
        {
            in >> std::ws;
            if (in.get() != ch)
                throw std::runtime_error(std::string("Expected '") + ch + "'");
        }

        // Use forward slashes in relative paths. No escapes or nested objects in v1.
        std::string String(std::istream& in)
        {
            Expect(in, '"');
            std::string value;
            for (int c = in.get(); c != '"'; c = in.get())
            {
                if (c < 32 || c == '\\' || value.size() == 512)
                    throw std::runtime_error("Invalid string");
                value.push_back(static_cast<char>(c));
            }
            if (value.empty())
                throw std::runtime_error("Empty descriptor value");
            return value;
        }

        Names Array(std::istream& in)
        {
            Names values;
            std::set<std::string> seen;
            Expect(in, '[');
            in >> std::ws;
            if (in.peek() != ']')
                for (;;)
                {
                    auto value = String(in);
                    if (!seen.insert(value).second)
                        throw std::runtime_error("Duplicate reference " + value);
                    values.push_back(std::move(value));
                    in >> std::ws;
                    if (in.peek() != ',')
                        break;
                    in.get();
                }
            Expect(in, ']');
            return values;
        }
    }

    Descriptor::Descriptor(const std::filesystem::path& path) : source(path.string())
    {
        std::ifstream in(path);
        if (!in || !std::filesystem::is_regular_file(path))
            throw std::runtime_error("Cannot open descriptor " + source);
        try
        {
            bool schema = false;
            Expect(in, '{');
            for (;;)
            {
                const auto key = String(in);
                if (strings.contains(key) || arrays.contains(key) || (schema && key == "schema"))
                    throw std::runtime_error("Duplicate field " + key);
                Expect(in, ':');
                in >> std::ws;
                if (key == "schema")
                {
                    if (in.get() != '1')
                        throw std::runtime_error("Unsupported schema, expected 1");
                    schema = true;
                }
                else if (in.peek() == '[')
                    arrays.emplace(key, Array(in));
                else
                    strings.emplace(key, String(in));
                in >> std::ws;
                if (in.peek() != ',')
                    break;
                in.get();
            }
            Expect(in, '}');
            in >> std::ws;
            if (!schema || !in.eof() || in.bad())
                throw std::runtime_error("Missing schema or trailing data");
        }
        catch (const std::runtime_error& error)
        {
            throw std::runtime_error(source + ": " + error.what());
        }
    }

    std::string Descriptor::Take(const std::string& key)
    {
        auto item = strings.extract(key);
        if (!item)
            throw std::runtime_error(source + ": expected string " + key);
        return std::move(item.mapped());
    }

    Names Descriptor::List(const std::string& key)
    {
        auto item = arrays.extract(key);
        if (!item)
            throw std::runtime_error(source + ": expected array " + key);
        return std::move(item.mapped());
    }

    void Descriptor::Finish() const
    {
        if (!strings.empty() || !arrays.empty())
            throw std::runtime_error(source + ": unknown field "
                + (strings.empty() ? arrays.begin()->first : strings.begin()->first));
    }

    void RequireName(const std::string& name)
    {
        const auto letter = [](char c) { return (c >= 'A' && c <= 'Z') || (c >= 'a' && c <= 'z'); };
        if (name.empty() || !letter(name.front()) || !std::ranges::all_of(name, [&](char c) {
            return letter(c) || c == '_' || (c >= '0' && c <= '9');
        }))
            throw std::runtime_error("Invalid identifier " + name);
    }

    void RequireRelative(const std::filesystem::path& path)
    {
        if (path.empty() || path.has_root_path() || path.string().find_first_of(":;\"$<>|\r\n") != std::string::npos
            || std::ranges::find(path, "..") != path.end() || std::ranges::find(path, ".") != path.end())
            throw std::runtime_error("Expected relative project path: " + path.string());
    }

    Definition ReadProject(const std::filesystem::path& path)
    {
        Descriptor data(path);
        Definition result{data.Take("name"), data.Take("engine"), data.List("plugins"),
            data.List("modules"), data.List("contentRoots"), data.Take("startupMap")};
        if (data.Has("editorModules"))
            result.editorModules = data.List("editorModules");
        if (data.Has("developmentModules"))
            result.developmentModules = data.List("developmentModules");
        if (data.Has("cook"))
            result.cook = data.Take("cook");
        if (data.Has("catalog"))
            result.catalog = data.Take("catalog");
        data.Finish();
        if (result.cook != "Map" && result.cook != "Scene" && result.cook != "Rule")
            throw std::runtime_error(path.string() + ": cook must be Map, Scene or Rule");
        if (result.cook != "Map" && result.editorModules.empty())
            throw std::runtime_error(path.string() + ": scene or rule cooking needs an editor extension");
        if (!result.catalog.empty())
        {
            const std::filesystem::path catalog(result.catalog);
            RequireRelative(catalog);
            if (catalog.extension() != ".acecatalog" || (*catalog.begin() != "Engine" && *catalog.begin() != "Content"))
                throw std::runtime_error(path.string() + ": expected Engine or Content catalog path");
        }
        RequireName(result.name);
        for (const auto& module : result.developmentModules)
            RequireName(module);
        for (const auto& module : result.editorModules)
            RequireName(module);
        for (const auto& module : result.modules)
            RequireName(module);
        for (const auto& plugin : result.plugins)
            RequireName(plugin);
        for (const auto& root : result.contentRoots)
            RequireRelative(root);
        RequireRelative(result.startupMap);
        if (result.modules.empty() || result.contentRoots.empty())
            throw std::runtime_error(path.string() + ": expected game modules and content roots");
        return result;
    }
}
