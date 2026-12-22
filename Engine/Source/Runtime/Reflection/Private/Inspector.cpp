#include <Reflection/Registry.h>

#include <algorithm>
#include <charconv>
#include <filesystem>
#include <fstream>
#include <sstream>

namespace Ace::Reflect
{
    namespace
    {
        Id ReadId(const std::string& value)
        {
            Id id{};
            const auto end = value.data() + value.size();
            const auto [pos, error] = std::from_chars(value.data(), end, id);
            if (!id || error != std::errc{} || pos != end)
                throw std::invalid_argument("Expected a positive stable ID, got " + value);
            return id;
        }

        void PrintType(const Type& type, std::ostream& out)
        {
            out << "Type " << type.id << ' ' << type.name << " v" << type.version;
            if (!type.display.empty())
                out << " (" << type.display << ')';
            out << '\n';
            for (const auto& entry : type.values)
                out << "  " << entry.name << '=' << entry.value << '\n';
        }
    }

    void Inspect(const Registry& registry, std::span<const std::string> arguments, std::ostream& output,
                 const References& references)
    {
        if (arguments.empty())
        {
            for (Id id : registry.Types())
                PrintType(registry.Describe(id), output);
            return;
        }
        const auto next = [&]() {
            if (arguments.empty())
                throw std::invalid_argument("Missing inspector argument");
            const auto value = arguments.front();
            arguments = arguments.subspan(1);
            return value;
        };
        const auto& type = registry.Describe(ReadId(next()));
        PrintType(type, output);
        if (type.kind == Kind::Enum && arguments.empty())
            return;
        auto object = registry.Create(type.id);
        std::filesystem::path destination;
        bool first = true;
        while (!arguments.empty())
        {
            const auto action = next();
            if (action == "--load" && first)
            {
                const auto source = next();
                std::ifstream input(source);
                if (!input)
                    throw std::runtime_error("Cannot open property archive " + source);
                object.Load(input, references);
            }
            else if (action == "--edit")
            {
                const auto id = ReadId(next());
                object.Set(id, Parse(object.Get(id), next()), Access::Edit, references);
            }
            else if (action == "--call")
            {
                const auto id = ReadId(next());
                const auto fn = std::ranges::find_if(type.functions, [id](const Function& item) { return item.info.id == id; });
                std::vector<Value> args;
                if (fn != type.functions.end() && fn->parameter)
                    args.push_back(Parse(*fn->parameter, next()));
                object.Call(id, args, references);
            }
            else if (action == "--save" && arguments.size() == 1)
                destination = next();
            else
                throw std::invalid_argument("Expected [--load FILE] [--edit ID VALUE | --call ID [VALUE]]... [--save FILE]");
            first = false;
        }
        for (const auto& property : type.properties)
        {
            const auto& info = property.info;
            if (!info.edit)
                continue;
            output << "  " << info.id << ' ' << info.name << '=' << Format(object.Get(info.id));
            if (!info.units.empty())
                output << ' ' << info.units;
            if (info.range)
                output << " [" << info.range->minimum << ", " << info.range->maximum << "]";
            output << " default=" << Format(property.initial);
            if (!info.category.empty())
                output << " group=" << info.category;
            if (!info.display.empty())
                output << " (" << info.display << ')';
            output << '\n';
        }
        for (const auto& fn : type.functions)
            if (fn.info.script)
                output << "  " << (fn.info.event ? "event" : "call") << ' ' << fn.info.id << ' '
                       << fn.info.name << (fn.parameter ? "(value)" : "()") << '\n';
        if (!destination.empty())
        {
            if (std::filesystem::exists(destination))
                throw std::runtime_error("Choose a new archive file " + destination.string());
            std::ostringstream data;
            object.Save(data);
            std::ofstream file(destination);
            file << data.str();
            file.close();
            if (!file)
                throw std::runtime_error("Cannot write " + destination.string());
        }
    }
}
