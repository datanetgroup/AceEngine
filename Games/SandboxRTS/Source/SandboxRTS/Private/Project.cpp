#include <SandboxRTS/Project.h>

#include <algorithm>
#include <cstdlib>
#include <fstream>
#include <sstream>
#include <stdexcept>

namespace Ace::Sandbox
{
    namespace
    {
        using RTS::Footprint;

        Footprint Area(std::istream& in, const Level& level)
        {
            Footprint a{};
            if (!(in >> a.x >> a.z >> a.width >> a.height) || a.x < 0 || a.z < 0
                || a.width < 1 || a.height < 1 || a.width > level.width - a.x || a.height > level.height - a.z)
                throw std::runtime_error("Map rectangle outside ground");
            return a;
        }
    }

    Level ReadMap(std::istream& input)
    {
        Level level;
        level.digest = 14695981039346656037ULL;
        int stage = 0;
        std::vector<bool> occupied;
        std::size_t count = 0;
        for (std::string line; std::getline(input, line);)
        {
            std::istringstream in(line);
            std::string key;
            if (!(in >> key) || key.starts_with('#'))
                continue;
            for (const char c : line + '\n')
                level.digest = (level.digest ^ static_cast<unsigned char>(c)) * 1099511628211ULL;
            if (stage == 0 && key == "AceMap")
            {
                int version{};
                if (!(in >> version) || version != 1)
                    throw std::runtime_error("Unsupported AceMap version");
                ++stage;
            }
            else if (stage == 1 && key == "ground")
            {
                if (!(in >> level.width >> level.height) || level.width < 1 || level.height < 1
                    || level.width > 1024 || level.height > 1024)
                    throw std::runtime_error("Invalid ground dimensions");
                occupied.resize(level.width * level.height);
                ++stage;
            }
            else if (stage == 2 && key == "camera")
            {
                level.camera = Area(in, level);
                ++stage;
            }
            else if (stage == 3 && (key == "spawn" || key == "blocker"))
            {
                unsigned team{};
                if (key == "spawn" && (!(in >> team) || (team != 1 && team != 2)))
                    throw std::runtime_error("Unknown spawn team");
                const auto area = Area(in, level);
                for (int z = area.z; z < area.z + area.height; ++z)
                    for (int x = area.x; x < area.x + area.width; ++x)
                    {
                        const int cell = z * level.width + x;
                        if (occupied[cell])
                            throw std::runtime_error("Overlapping map placement " + line);
                        occupied[cell] = true;
                    }
                if (team)
                {
                    count += area.width * area.height;
                    if (count > RTS::MaxUnits)
                        throw std::runtime_error("Too many spawn cells");
                    level.spawns.push_back({team, area});
                }
                else
                    level.blockers.push_back(area);
            }
            else if (stage == 3 && key == "end")
                ++stage;
            else
                throw std::runtime_error("Unexpected map record " + key);
            std::string extra;
            if (in >> extra)
                throw std::runtime_error("Trailing map data " + extra);
        }
        if (input.bad() || stage != 4 || !std::ranges::any_of(level.spawns, [](Marker m) { return m.team == 1; }))
            throw std::runtime_error("Incomplete map or missing player spawn");
        return level;
    }

    std::vector<Projects::Setting> Settings()
    {
        return {{"Speed", 1, RTS::StepLimit}, {"NodeBudget", 1, 1000000},
                {"ViewSpan", 8, 4096}, {"EdgeScroll", 0, 1}};
    }

    Project LoadProject(const Projects::Project& input)
    {
        if (input.scene.extension() != ".acemap")
            throw std::runtime_error("Expected an AceMap scene: " + input.map);
        std::ifstream file(input.scene);
        if (!file)
            throw std::runtime_error("Cannot open " + input.scene.string());
        auto storage = input.root;
        if (input.staged)
        {
            // A verified game directory can be read-only. Never add mutable
            // replay data to the files covered by its manifest.
            const auto local = std::getenv("LOCALAPPDATA");
            if (!local || !std::filesystem::path(local).is_absolute())
                throw std::runtime_error("Expected an absolute LOCALAPPDATA path for SandboxRTS saves");
            storage = std::filesystem::path(local) / "Ace/SandboxRTS";
        }
        return {storage, input.map, input.values.at("Speed"), input.values.at("NodeBudget"),
                input.values.at("ViewSpan"), input.values.at("EdgeScroll") != 0, ReadMap(file)};
    }
}
