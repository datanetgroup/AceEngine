#include <Core/Diagnostics.h>
#include <Projects/Host.h>

#ifdef _WIN32
#ifndef NOMINMAX
#define NOMINMAX
#endif
#include <windows.h>
#endif

#include <iostream>
#include <stdexcept>

namespace
{
    namespace fs = std::filesystem;

    fs::path BinaryDirectory(const fs::path& executable)
    {
        auto binary = fs::absolute(executable).parent_path();
#ifdef _WIN32
        std::wstring name(32768, L'\0');
        const auto size = GetModuleFileNameW(nullptr, name.data(), static_cast<DWORD>(name.size()));
        if (size && size < name.size())
            binary = fs::path(name.substr(0, size)).parent_path();
#endif
        return binary;
    }
}

int main(int argc, char** argv)
{
    using namespace Ace::Projects;
    try
    {
        const auto composition = LinkedProject();
        const Session session(composition.modules);
        const auto& game = session.Selected();
        fs::path descriptor;
        Names overrides, args;
        bool describe = false;
        for (int i = 1; i < argc; ++i)
        {
            const std::string arg = argv[i];
            const auto value = [&]() {
                if (++i >= argc || !*argv[i] || std::string_view(argv[i]).starts_with("--"))
                    throw std::invalid_argument("Missing value for " + arg);
                return argv[i];
            };
            if (arg == "--help")
            {
                std::cout << "AceLauncher (" << composition.linked.name << ") [--project FILE] "
                             "[--set Key=Value] [--describe] " << game.usage << '\n';
                return 0;
            }
            if (arg == "--project" && descriptor.empty())
                descriptor = value();
            else if (arg == "--set")
                overrides.emplace_back(value());
            else if (arg == "--describe")
                describe = true;
            else
                args.push_back(arg);
        }
        const auto [root, external] = Locate(BinaryDirectory(argv[0]));
        if (descriptor.empty())
            descriptor = external.empty() ? root / composition.descriptor : external;
        auto project = Load(descriptor, root / "Engine/Config/BaseEngine.ini",
            composition.linked, game.settings, overrides);
        project.staged = fs::is_regular_file(root / "Ace.manifest");
        if (project.staged)
            for (const auto& path : composition.packs)
                project.packs.push_back(project.root / path);
        if (describe)
        {
            if (!args.empty())
                throw std::invalid_argument("--describe cannot be combined with game actions");
            std::cout << composition.linked.name << " scene=" << project.map << " modules=";
            for (const auto& module : composition.modules)
                std::cout << ' ' << module.name;
            std::cout << '\n';
            return 0;
        }
        return game.run(project, args);
    }
    catch (const std::exception& error)
    {
        Ace::Log(Ace::LogLevel::Error, "AceLauncher", error.what());
        return 1;
    }
}
