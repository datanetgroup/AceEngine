#include <Projects/Host.h>

#include <algorithm>
#include <charconv>
#include <fstream>
#include <set>
#include <stdexcept>

namespace Ace::Projects
{
    namespace fs = std::filesystem;

    Workspace Locate(const fs::path& binaryDirectory)
    {
        if (fs::is_regular_file(binaryDirectory / "Ace.manifest"))
            return {binaryDirectory, {}};
#ifdef ACE_SHIPPING
        throw std::runtime_error("Missing Ace.manifest beside the shipping executable");
#else
        const auto sidecar = binaryDirectory / "Ace.workspace";
        if (fs::exists(sidecar))
        {
            std::ifstream input(sidecar);
            std::string header, root, descriptor, extra;
            if (!std::getline(input, header) || header != "AceWorkspace 1" || !std::getline(input, root)
                || !std::getline(input, descriptor) || std::getline(input, extra) || !input.eof()
                || !fs::path(root).is_absolute() || !fs::path(descriptor).is_absolute()
                || !fs::is_regular_file(fs::path(root) / "Engine/Config/BaseEngine.ini")
                || !fs::is_regular_file(descriptor) || fs::path(descriptor).extension() != ".aceproject")
                throw std::runtime_error("Invalid or relocated " + sidecar.string() + ". Rebuild the project");
            return {root, descriptor};
        }
        for (auto path : {binaryDirectory, fs::current_path()})
            while (path.has_parent_path() && path != path.parent_path())
            {
                if (fs::is_regular_file(path / "Engine/Config/BaseEngine.ini"))
                    return {path, {}};
                path = path.parent_path();
            }
        throw std::runtime_error("Missing engine checkout or Ace.workspace. Rebuild the project");
#endif
    }

    void Validate(const Definition& actual, const Definition& linked)
    {
        if (actual.engine != linked.engine)
            throw std::runtime_error("Project requires engine " + actual.engine + ", built for " + linked.engine);
        if (actual.name != linked.name || !std::ranges::is_permutation(actual.plugins, linked.plugins)
            || !std::ranges::is_permutation(actual.modules, linked.modules))
            throw std::runtime_error("Project " + actual.name + " does not match linked modules for " + linked.name
                + ". Rebuild the project for this descriptor");
    }

    Project Load(const fs::path& descriptor, const fs::path& base, const Definition& linked,
                 std::span<const Setting> schema, std::span<const std::string> overrides)
    {
        const auto definition = ReadProject(descriptor);
        Validate(definition, linked);
        Project result;
        result.root = fs::absolute(descriptor).parent_path();
        result.map = definition.startupMap;

        const auto assign = [&](const std::string& line, std::set<std::string>& seen) {
            const auto split = line.find('=');
            const auto key = line.substr(0, split);
            if (split == std::string::npos || !seen.insert(key).second || line.find_first_of("\r\n") != std::string::npos)
                throw std::runtime_error("Malformed or duplicate setting " + key);
            const auto value = line.substr(split + 1);
            if (key == "Map")
            {
                result.map = value;
                return;
            }
            const auto rule = std::ranges::find(schema, key, &Setting::name);
            if (rule == schema.end())
                throw std::runtime_error("Unknown setting " + key);
            int n{};
            const auto end = value.data() + value.size();
            const auto [pos, error] = std::from_chars(value.data(), end, n);
            if (error != std::errc{} || pos != end || n < rule->minimum || n > rule->maximum)
                throw std::runtime_error("Invalid setting " + line);
            result.values[key] = n;
        };
        const auto layer = [&](const fs::path& file) {
            std::ifstream input(file);
            if (!input || !fs::is_regular_file(file))
                throw std::runtime_error("Cannot read configuration " + file.string());
            std::set<std::string> seen;
            for (std::string line; std::getline(input, line);)
            {
                if (!line.empty() && line.back() == '\r')
                    line.pop_back();
                if (line.empty() || line.front() == '#')
                    continue;
                try { assign(line, seen); }
                catch (const std::runtime_error& error)
                {
                    throw std::runtime_error(file.string() + ": " + error.what());
                }
            }
            if (input.bad())
                throw std::runtime_error("Read failed " + file.string());
        };
        layer(base);
        layer(result.root / "Config/DefaultEngine.ini");
        const auto local = result.root / "Saved/Config/Engine.ini";
        if (fs::exists(local))
            layer(local);
        std::set<std::string> seen;
        for (const auto& line : overrides)
            assign(line, seen);
        for (const auto& rule : schema)
            if (!result.values.contains(rule.name))
                throw std::runtime_error("Missing setting " + rule.name);

        RequireRelative(result.map);
        for (const auto& root : definition.contentRoots)
        {
            const auto scene = result.root / root / result.map;
            if (fs::is_regular_file(scene))
            {
                result.scene = scene;
                return result;
            }
        }
        throw std::runtime_error("Cannot find startup scene " + result.map);
    }

    void Services::Register(Game game)
    {
        if (selected.run || !game.run)
            throw std::logic_error("Expected exactly one game entry");
        std::set<std::string> keys;
        for (const auto& rule : game.settings)
            if (rule.name.empty() || rule.name == "Map" || rule.minimum > rule.maximum || !keys.insert(rule.name).second)
                throw std::logic_error("Invalid setting definition " + rule.name);
        selected = std::move(game);
    }

    const Game& Services::Selected() const
    {
        if (!selected.run)
            throw std::logic_error("No game registered for this target");
        return selected;
    }

    Session::Session(std::span<const Module> modules) : order(modules)
    {
        std::set<std::string> ready;
        for (const auto& module : order)
        {
            for (const auto& dependency : module.dependencies)
                if (!ready.contains(dependency))
                    throw std::logic_error(module.name + " -> " + dependency + ": startup dependency unavailable");
            if (!ready.insert(module.name).second)
                throw std::logic_error("Duplicate module " + module.name);
        }
        try
        {
            for (const auto& module : order)
            {
                if (module.start)
                    module.start(services);
                ++active;
            }
        }
        catch (...)
        {
            Shutdown();
            throw;
        }
    }

    Session::~Session()
    {
        Shutdown();
    }

    void Session::Shutdown() noexcept
    {
        while (active)
            if (auto stop = order[--active].stop)
                stop();
    }
}
