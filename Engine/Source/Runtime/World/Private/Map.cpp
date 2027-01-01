#include <World/Map.h>

#include <algorithm>
#include <cmath>
#include <limits>
#include <fstream>
#include <iomanip>
#include <set>
#include <sstream>
#include <stdexcept>
#include <utility>

namespace Ace::Scene
{
    namespace
    {
        constexpr std::size_t MaxBytes = 32 * 1024 * 1024;

        void Check(bool success, const char* message)
        {
            if (!success)
                throw std::invalid_argument(message);
        }

        void Label(const std::string& label)
        {
            Check(!label.empty() && label.size() <= 128 && std::ranges::none_of(label, [](unsigned char ch) {
                return ch < 32;
            }), "Invalid scene label");
        }

        void Folder(const std::string& path)
        {
            Label(path);
            Check(path.front() != '/' && path.back() != '/' && path.find('\\') == path.npos,
                "Use / between folder names");
            std::istringstream parts(path);
            std::string part;
            while (std::getline(parts, part, '/'))
                Check(!part.empty() && part != "." && part != ".." && part.front() != ' ' && part.back() != ' ',
                    "Invalid folder name");
        }

        void WriteRecord(std::ostream& out, const char* name, const auto& value)
        {
            std::ostringstream text;
            value.Save(text);
            out << name << ' ' << text.view().size() << '\n' << text.view();
        }

        std::istringstream Record(std::istream& in, const char* name)
        {
            std::string token;
            std::size_t count{};
            Check(bool(in >> token >> count) && token == name && count <= MaxBytes && in.get() == '\n',
                "Invalid scene record");
            std::string data(count, '\0');
            Check(bool(in.read(data.data(), static_cast<std::streamsize>(count))), "Truncated scene record");
            return std::istringstream(std::move(data));
        }
    }

    const Organization& Map::Info(Id actor) const
    {
        static const Organization empty;
        const auto it = outliner.find(actor);
        return it == outliner.end() ? empty : it->second;
    }

    std::string Map::Name(Id actor) const
    {
        if (const auto it = actorNames.find(actor); it != actorNames.end())
            return it->second;
        return prefabNames.at(At(actor).prefab) + " " + std::to_string(actor);
    }

    const Placement& Map::At(Id actor) const
    {
        const auto it = std::ranges::find(level.placements, actor, &Placement::id);
        if (it == level.placements.end())
            throw std::invalid_argument("Unknown actor " + std::to_string(actor));
        return *it;
    }

    Placement& Map::At(Id actor)
    {
        return const_cast<Placement&>(std::as_const(*this).At(actor));
    }

    CookedLevel Map::Bake() const
    {
        const auto magnitude = Dot(settings.sun, settings.sun);
        Check(std::isfinite(magnitude) && magnitude > .000001f && settings.intensity >= 0
            && settings.intensity <= 100, "Invalid level sunlight settings");
        Check(prefabNames.size() == library.size() && library.size() <= 4096, "Expected a name for each prefab");
        for (const auto& [id, prefab] : library)
        {
            Check(prefab.id == id && prefabNames.contains(id), "Invalid prefab entry");
            Label(prefabNames.at(id));
            prefab.Validate();
        }
        auto resolved = level.Bake(library);
        std::set<Id> linked;
        for (const auto& [prefab, asset] : classes)
            Check(library.contains(prefab) && asset && linked.insert(asset).second, "Invalid visual class link");
        for (const auto& [actor, name] : actorNames)
        {
            At(actor);
            Label(name);
        }
        for (const auto& [id, bytes] : scripts)
            Check(library.contains(id) && !bytes.empty() && bytes.size() <= 2 * 1024 * 1024, "Invalid script asset");
        if (!agentTrees.empty() || !treePrograms.empty())
        {
            std::set<Id> used;
            std::size_t bound{};
            for (const auto& actor : level.placements)
                if (const auto it = agentTrees.find(actor.id); it != agentTrees.end())
                {
                    Check(it->second != 0, "Invalid State Tree reference");
                    used.insert(it->second);
                    ++bound;
                }
            Check(bound == agentTrees.size() && bound <= 100000, "Missing State Tree owner");
            Check(treePrograms.empty() || used.size() == treePrograms.size(), "Incomplete State Tree programs");
            for (const auto& [id, bytes] : treePrograms)
                Check(used.contains(id) && !bytes.empty() && bytes.size() <= 512 * 1024, "Invalid State Tree program");
        }
        Check(arguments.size() <= 100000, "Too many script arguments");
        for (const auto& [key, value] : arguments)
            Check(scripts.contains(At(key.first).prefab) && key.second && value.size() <= 1024, "Invalid script argument");
        if (!outliner.empty())
        {
            std::size_t count{};
            for (const auto& actor : level.placements)
            {
                const auto& info = Info(actor.id);
                if (info.Empty())
                    continue;
                ++count;
                if (!info.folder.empty())
                {
                    Check(!actor.parent, "Attached actors inherit their parent's folder");
                    Folder(info.folder);
                }
                if (!info.group.empty())
                {
                    Label(info.group);
                    Check(info.group.front() != ' ' && info.group.back() != ' ', "Invalid group name");
                }
            }
            Check(count == outliner.size() && count <= 100000, "Empty or orphaned Outliner record");
        }
        return resolved;
    }

    std::string Map::Encode() const
    {
        Bake();
        std::ostringstream output;
        const bool builtins = std::ranges::any_of(level.placements, [](const auto& actor) {
            return std::ranges::any_of(actor.changes, [](const auto& entry) { return entry.second.type == 0; });
        });
        const auto boxes = std::ranges::any_of(library, [](const auto& pair) {
            return std::ranges::any_of(pair.second.components, [](const auto& part) {
                return std::holds_alternative<Volume>(part.data);
            });
        });
        const bool custom = settings != WorldSettings{};
        const auto version = !agentTrees.empty() ? 5 : !classes.empty() ? 4
            : builtins || boxes || custom || !outliner.empty() ? 3 : scripts.empty() ? 1 : 2;
        output << "AceScene " << version << ' ' << library.size() << ' ' << actorNames.size();
        if (version >= 2)
            output << ' ' << scripts.size() << ' ' << arguments.size();
        if (version >= 3)
            output << ' ' << outliner.size();
        if (version >= 4)
            output << ' ' << classes.size();
        if (version >= 5)
            output << ' ' << agentTrees.size() << ' ' << treePrograms.size();
        output << '\n';
        for (const auto& [id, prefab] : library)
        {
            output << "asset " << std::quoted(prefabNames.at(id)) << '\n';
            WriteRecord(output, "prefab", prefab);
        }
        for (const auto& [id, name] : actorNames)
            output << "label " << id << ' ' << std::quoted(name) << '\n';
        for (const auto& [id, bytes] : scripts)
            output << "script " << id << " body " << bytes.size() << '\n' << bytes << '\n';
        for (const auto& [key, value] : arguments)
            output << "arg " << key.first << ' ' << key.second << ' ' << std::quoted(value) << '\n';
        for (const auto& [id, info] : outliner)
            output << "organization " << id << ' ' << std::quoted(info.folder) << ' ' << std::quoted(info.group)
                << ' ' << info.hidden << ' ' << info.locked << '\n';
        for (const auto& [prefab, asset] : classes)
            output << "class " << prefab << ' ' << asset << '\n';
        for (const auto& [actor, tree] : agentTrees)
            output << "agent " << actor << ' ' << tree << '\n';
        for (const auto& [tree, program] : treePrograms)
            output << "tree " << tree << " body " << program.size() << '\n' << program << '\n';
        if (custom)
            output << "sun " << std::setprecision(std::numeric_limits<float>::max_digits10) << settings.sun.x
                << ' ' << settings.sun.y << ' ' << settings.sun.z << ' ' << settings.intensity << '\n';
        WriteRecord(output, "level", level);
        output << "end\n";
        Check(output.good() && output.view().size() <= MaxBytes, "Scene too large");
        return output.str();
    }

    Map Map::Decode(const std::string& data, const Reflect::Registry& registry)
    {
        Check(data.size() <= MaxBytes, "Scene too large");
        std::istringstream input(data);
        std::string token, label;
        unsigned version{}, assets{}, labels{};
        Check(bool(input >> token >> version >> assets >> labels) && token == "AceScene" && version >= 1 && version <= 5
            && assets <= 4096 && labels <= 100000, "Incompatible scene header");
        unsigned scriptCount{}, argumentCount{}, organized{}, links{}, agents{}, programs{};
        if (version >= 2)
            Check(bool(input >> scriptCount >> argumentCount) && (version >= 3 || scriptCount) && scriptCount <= assets
                && argumentCount <= 100000, "Invalid script table");
        if (version >= 3)
            Check(bool(input >> organized) && organized <= 100000, "Invalid Outliner table");
        if (version >= 4)
            Check(bool(input >> links) && (links || version == 5) && links <= assets, "Invalid visual class table");
        if (version >= 5)
            Check(bool(input >> agents >> programs) && agents && agents <= 100000 && programs <= agents,
                "Invalid State Tree table");
        Map map;
        for (unsigned i = 0; i < assets; ++i)
        {
            Check(bool(input >> token >> std::quoted(label)) && token == "asset", "Expected prefab label");
            auto record = Record(input, "prefab");
            auto prefab = Prefab::Load(record, registry);
            const auto id = prefab.id;
            Check(map.library.emplace(id, std::move(prefab)).second, "Duplicate prefab ID");
            map.prefabNames.emplace(id, label);
        }
        for (unsigned i = 0; i < labels; ++i)
        {
            Id actor{};
            Check(bool(input >> token >> actor >> std::quoted(label)) && token == "label"
                && map.actorNames.emplace(actor, label).second, "Invalid actor label");
        }
        for (unsigned i = 0; i < scriptCount; ++i)
        {
            Id prefab{};
            Check(bool(input >> token >> prefab) && token == "script", "Expected a script asset");
            auto body = Record(input, "body");
            Check(map.scripts.emplace(prefab, std::move(body).str()).second, "Duplicate script asset");
        }
        for (unsigned i = 0; i < argumentCount; ++i)
        {
            Id actor{};
            Reflect::Id variable{};
            std::string value;
            Check(bool(input >> token >> actor >> variable >> std::quoted(value)) && token == "arg"
                && map.arguments.emplace(std::pair{actor, variable}, std::move(value)).second, "Invalid argument entry");
        }
        for (unsigned i = 0; i < organized; ++i)
        {
            Id actor{};
            Organization info;
            Check(bool(input >> token >> actor >> std::quoted(info.folder) >> std::quoted(info.group)
                >> info.hidden >> info.locked) && token == "organization"
                && map.outliner.emplace(actor, std::move(info)).second, "Invalid Outliner entry");
        }
        for (unsigned i = 0; i < links; ++i)
        {
            Id prefab{}, asset{};
            Check(bool(input >> token >> prefab >> asset) && token == "class"
                && map.classes.emplace(prefab, asset).second, "Invalid visual class record");
        }
        for (unsigned i = 0; i < agents; ++i)
        {
            Id actor{}, tree{};
            Check(bool(input >> token >> actor >> tree) && token == "agent" && map.agentTrees.emplace(actor, tree).second,
                "Invalid State Tree assignment");
        }
        for (unsigned i = 0; i < programs; ++i)
        {
            Id tree{};
            Check(bool(input >> token >> tree) && token == "tree", "Expected a State Tree");
            auto body = Record(input, "body");
            Check(map.treePrograms.emplace(tree, std::move(body).str()).second, "Duplicate State Tree program");
        }
        input >> std::ws;
        if (version >= 3 && input.peek() == 's')
        {
            auto& settings = map.settings;
            Check(bool(input >> token >> settings.sun.x >> settings.sun.y >> settings.sun.z >> settings.intensity)
                && token == "sun", "Invalid level settings");
        }
        auto level = Record(input, "level");
        map.level = Level::Load(level);
        Check(bool(input >> token) && token == "end", "Missing scene end");
        input >> std::ws;
        Check(input.eof() && !input.bad(), "Trailing scene data");
        map.Bake();
        return map;
    }

    Map Map::Load(const std::filesystem::path& path, const Reflect::Registry& registry)
    {
        try
        {
            std::ifstream input(path, std::ios::binary | std::ios::ate);
            const auto count = input.tellg();
            Check(input.good() && count > 0 && count <= std::streamoff(MaxBytes), "Cannot read scene");
            std::string data(static_cast<std::size_t>(count), '\0');
            input.seekg(0);
            Check(bool(input.read(data.data(), count)), "Incomplete scene");
            return Decode(data, registry);
        }
        catch (const std::exception& error)
        {
            throw std::runtime_error(path.string() + " - " + error.what());
        }
    }
}
