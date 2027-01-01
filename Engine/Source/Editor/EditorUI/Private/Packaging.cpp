#include "Workspace.h"

#include <AssetTools/Cook.h>
#include <Projects/Descriptor.h>

#ifndef NOMINMAX
#define NOMINMAX
#endif
#include <windows.h>

#include <algorithm>
#include <fstream>
#include <iomanip>
#include <iostream>
#include <sstream>
#include <stdexcept>
#include <thread>

namespace Ace::Edit
{
    namespace
    {
        std::string Label(const std::string& project, bool shipping)
        {
            SYSTEMTIME now{};
            GetLocalTime(&now);
            std::ostringstream result;
            result << project << (shipping ? "-Shipping-" : "-Development-") << std::setfill('0')
                   << now.wYear << std::setw(2) << now.wMonth << std::setw(2) << now.wDay << '-'
                   << std::setw(2) << now.wHour << std::setw(2) << now.wMinute << std::setw(2) << now.wSecond
                   << '-' << std::setw(3) << now.wMilliseconds;
            return result.str();
        }

        // All arguments here are file names or validated project identifiers.
        std::wstring Quoted(const fs::path& path) { return L"\"" + path.wstring() + L"\""; }
    }

    Workspace::Stage::~Stage()
    {
        if (process)
            CloseHandle(process);
    }

    void Workspace::StartPackage()
    {
        if (stage.process || Playing())
            throw std::runtime_error("Stop play and wait for any active package to finish");
        if (savedError)
            throw std::runtime_error("Resolve the scene load failure before packaging");
        if (!document->Validate(knownMeshes).empty())
        {
            Report();
            return;
        }
        project.CheckClient(document->Map());
        const auto tool = bin / "AceBuild.exe";
        if (!fs::is_regular_file(tool))
            throw std::runtime_error("Build AceBuild beside AceEditor before packaging");
        const auto packages = folder / "Packages";
        fs::create_directories(packages);
        const auto destination = packages / Label(project.name, stage.shipping);
        const fs::path snapshot = destination.string() + ".acescene";
        const fs::path report = destination.string() + ".log";
        if (fs::exists(destination) || fs::exists(snapshot) || fs::exists(report))
            throw std::runtime_error("Package name in use, try again");
        // Preserve the graph source and component overrides exactly as they
        // were at click time. The tool validates and cooks its own copy.
        const auto data = document->Map().Encode();
        AssetTools::Publish(snapshot, Assets::Bytes(data.begin(), data.end()));
        std::wstring command = Quoted(tool) + L" package --root " + Quoted(root)
            + L" --project " + Quoted(project.external.empty() ? project.descriptor : project.external) + L" --profile "
            + (stage.shipping ? L"shipping" : L"development")
            + L" --scene " + Quoted(snapshot) + L" --output " + Quoted(destination);
        SECURITY_ATTRIBUTES security{sizeof(SECURITY_ATTRIBUTES), nullptr, TRUE};
        HANDLE file = CreateFileW(report.c_str(), GENERIC_WRITE, FILE_SHARE_READ | FILE_SHARE_WRITE, &security,
            CREATE_NEW, FILE_ATTRIBUTE_NORMAL, nullptr);
        if (file == INVALID_HANDLE_VALUE)
            throw std::runtime_error("Cannot write package log " + report.string());
        STARTUPINFOW startup{};
        startup.cb = sizeof(startup);
        startup.dwFlags = STARTF_USESTDHANDLES;
        startup.hStdError = startup.hStdOutput = file;
        startup.hStdInput = GetStdHandle(STD_INPUT_HANDLE);
        PROCESS_INFORMATION process{};
        const auto ok = CreateProcessW(tool.c_str(), command.data(), nullptr, nullptr, TRUE, CREATE_NO_WINDOW,
            nullptr, root.c_str(), &startup, &process);
        CloseHandle(file);
        if (!ok)
            throw std::runtime_error("Cannot start AceBuild");
        CloseHandle(process.hThread);
        stage.process = process.hProcess;
        stage.ready = false;
        stage.directory = destination;
        stage.log = report;
        stage.poll = {};
        stage.progress = "Resolving project dependencies";
        Log("Packaging " + destination.filename().string() + " from revision " + std::to_string(document->Revision()));
    }

    void Workspace::PollPackage()
    {
        if (!stage.process || stage.poll > Clock::now())
            return;
        stage.poll = Clock::now() + std::chrono::milliseconds(250);
        const bool finished = WaitForSingleObject(stage.process, 0) != WAIT_TIMEOUT;
        std::ifstream input(stage.log);
        std::string latest;
        for (std::string line; std::getline(input, line);)
        {
            if (!line.empty() && line.back() == '\r')
                line.pop_back();
            if (!line.empty())
                latest = line;
        }
        if (!finished)
        {
            if (!latest.empty())
                stage.progress = latest;
            return;
        }
        DWORD code{};
        stage.ready = GetExitCodeProcess(stage.process, &code) && !code
            && fs::is_regular_file(stage.directory / "Game/Ace.manifest");
        CloseHandle(stage.process);
        stage.process = nullptr;
        stage.progress = stage.ready ? "Verified   /   " + stage.directory.filename().string() : "Build failed. See Output.";
        if (!stage.ready)
            Log(latest);
        Log(stage.ready ? "Package verified. " + stage.directory.generic_string() : "Build failed. " + stage.log.string());
    }

    void Workspace::ExercisePackage(const std::string& level)
    {
        // Drive the same hit regions as the interactive panel.
        const auto press = [&](Action action, Id id = 0) {
            Draw(1440, 900, 1);
            for (const auto& button : buttons)
                if (button.action == action && button.value == id)
                {
                    const auto p = button.rect.Center();
                    const std::array events{App::Event{App::Input::Down, p.x, p.y},
                        App::Event{App::Input::Up, p.x, p.y}, App::Event{App::Input::Cancel}};
                    Input({true, false, false, .016f, {}, Render::Pixel{float(p.x), float(p.y)}, events});
                    return;
                }
            throw std::runtime_error("Missing package panel control");
        };

        // For a Hub project, open the saved level through the Levels panel.
        // The original blank-scene test still packages an in-flight edit.
        if (!level.empty())
        {
            press(Action::ShowLevels);
            const auto found = std::ranges::find(levels.names, level);
            if (found == levels.names.end())
                throw std::runtime_error("Missing level " + level);
            if (levels.active != level)
                press(Action::OpenLevel, Id(found - levels.names.begin()));
            if (levels.active != level || savedError || document->Dirty())
                throw std::runtime_error("Failed to load saved level " + level);
        }
        const auto before = document->Map().Encode();
        if (level.empty())
        {
            document->Translate({.25f, 0, 0});
            if (document->Map().Encode() == before)
                throw std::runtime_error("Missing unsaved package edit");
        }
        const auto cooked = document->Cook(&created.library);
        press(Action::ShowPackage);
        press(Action::Profile);
        if (stage.shipping)
            throw std::runtime_error("Development profile did not activate");
        press(Action::Profile, 1);
        press(Action::Package);
        if (!stage.process)
            throw std::runtime_error("Package task did not start");
        if (level.empty())
            document->Undo();
        while (stage.process)
        {
            Draw(1440, 900, 1);
            std::this_thread::sleep_for(std::chrono::milliseconds(80));
        }
        if (!stage.ready || !stage.shipping || document->Map().Encode() != before || document->Dirty())
            throw std::runtime_error("Package failed or changed the edit history. See " + stage.log.string());
        if (project.standalone)
        {
            const auto descriptor = stage.directory / "Game" / project.descriptor;
            const auto map = Projects::ReadProject(descriptor).startupMap;
            const auto staged = Scene::Map::Load(descriptor.parent_path() / "Content" / map, registry);
            if (staged.Encode() != cooked.Encode())
                throw std::runtime_error("Package did not preserve the editor scene");
        }
        std::cout << "Editor package verified " << stage.directory.generic_string() << '\n';
    }
}
