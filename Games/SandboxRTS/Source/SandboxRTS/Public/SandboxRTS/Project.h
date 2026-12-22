#pragma once

#include <RTSSim/Navigation.h>
#include <Projects/Host.h>

#include <filesystem>
#include <istream>
#include <span>
#include <string>
#include <vector>

namespace Ace::Sandbox
{
    struct Marker
    {
        unsigned team;
        RTS::Footprint area;
    };

    struct Level
    {
        int width{}, height{};
        RTS::Footprint camera{};
        std::vector<RTS::Footprint> blockers;
        std::vector<Marker> spawns;
        std::uint64_t digest{};
    };

    struct Project
    {
        std::filesystem::path root;
        std::string map;
        int speed{}, nodeBudget{}, viewSpan{};
        bool edgeScroll{};
        Level level;
        std::string objectiveCode{};
    };

    std::vector<Projects::Setting> Settings();
    Project LoadProject(const Projects::Project& input);
    Level ReadMap(std::istream& input);
}
