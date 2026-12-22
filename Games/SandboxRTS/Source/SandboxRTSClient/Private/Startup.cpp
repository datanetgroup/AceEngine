#include <SandboxRTSClient/Client.h>

#include <filesystem>
#include <fstream>
#include <iostream>
#include <stdexcept>

namespace Ace::Sandbox
{
    void CheckArmies(const std::filesystem::path& directory);
    void CheckRates(const Project& project);

    static int Run(const Projects::Project& input, std::span<const std::string> args)
    {
#ifndef ACE_SHIPPING
        if (!input.staged && args.size() == 1 && args[0] == "--check-armies")
        {
            CheckArmies(input.scene.parent_path());
            return 0;
        }
#endif
        auto project = LoadProject(input);
        if (input.staged)
        {
            // A packaged match always has a cooked objective. Silently falling
            // back to the unscripted range would change the replay rules.
            auto rule = input.scene;
            rule.replace_extension(".acecode");
            project.objectiveCode = RTS::ReadObjective(rule);
        }
        if (!args.empty() && args.front() == "--hold")
        {
            if (args.size() < 2)
                throw std::invalid_argument("Expected --hold FILE.acecode");
            project.objectiveCode = RTS::ReadObjective(args[1]);
            args = args.subspan(2);
            if (!args.empty() && args.front() != "--exercise" && args.front() != "--replay"
                && args.front() != "--capture" && args.front() != "--check-rates")
                throw std::invalid_argument("Use --hold with the Pass level");
        }
        if (args.empty())
            Play(project, false);
#ifndef ACE_SHIPPING
        else if (args.size() == 1 && args[0] == "--march")
            Play(project, true);
        else if (args.size() == 1 && args[0] == "--check-march")
            CheckMarch();
#endif
        else if (args.size() == 1 && args[0] == "--check-rates" && !project.objectiveCode.empty())
            CheckRates(project);
        else if (args.size() == 1 && args[0] == "--check-viewport")
            CheckViewport(project);
        else if (args.size() == 2 && args[0] == "--capture")
            Capture(project, args[1]);
        else if (args.size() == 2 && args[0] == "--exercise")
            Exercise(project, args[1]);
        else if (args.size() == 2 && args[0] == "--replay")
        {
            std::ifstream file(args[1]);
            if (!file)
                throw std::runtime_error("Cannot open replay " + args[1]);
            const auto result = Session::Replay(project, file);
            std::cout << "Replay verified hash=" << result << '\n';
        }
        else
            throw std::invalid_argument("Invalid SandboxRTS arguments. Use --help");
        return 0;
    }
}

namespace Ace::Projects
{
    void StartSandboxRTSClient(Services& services)
    {
        services.Register({"[--hold FILE.acecode] ["
#ifndef ACE_SHIPPING
            "--march | --check-march | --check-armies | "
#endif
            "--check-rates | --exercise FILE | --capture FILE.bmp | --replay FILE | --check-viewport]",
            Sandbox::Settings(), Sandbox::Run});
    }

    void StopSandboxRTSClient() noexcept {}
}
