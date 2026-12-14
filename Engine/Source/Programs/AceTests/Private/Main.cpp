#include <Core/BuildInfo.h>

#include <iostream>
#include <stdexcept>

void RunSimulationTests();
void RunUnitsTests();
void RunMatchTests();
void RunSpatialGridTests();
void RunReplayTests();

static void CheckBuild()
{
    const auto build = Ace::GetBuildIdentifier();
    if (!build.starts_with("Ace Engine ") || build.find(" |  | ") != std::string_view::npos)
        throw std::runtime_error("Missing engine name or build configuration");
}

int main(int argc, char** argv)
{
    const struct { std::string_view name; void (*run)(); } suites[] = {
        {"Core.BuildIdentifier", CheckBuild},
        {"Simulation.Basics", RunSimulationTests},
        {"RTSSim.Units", RunUnitsTests},
        {"RTSSim.Commands", RunMatchTests},
        {"RTSSim.SpatialGrid", RunSpatialGridTests},
        {"ReplayLab.Determinism", RunReplayTests},
    };
    bool ran = false;
    for (const auto& suite : suites)
    {
        if (argc != 1 && (argc != 2 || suite.name != argv[1]))
            continue;
        try
        {
            suite.run();
            ran = true;
            std::cout << suite.name << " passed\n";
        }
        catch (const std::exception& error)
        {
            std::cerr << suite.name << ": " << error.what() << '\n';
            return 1;
        }
    }
    if (!ran)
    {
        std::cerr << "Expected zero arguments or a single test suite name\n";
        return 1;
    }
    return 0;
}
