#include "Tasks.h"

#include "Executor.h"
#include <Core/Path.h>
#include <windows.h>

#include <chrono>
#include <fstream>
#include <stdexcept>

namespace Ace::Hub
{
    namespace
    {
        void CheckProject(const Library& library, const Project& project)
        {
            if (!project.Ready())
                throw std::runtime_error(project.error);
            for (const auto& engine : library.engines)
                if (engine.installed && Within(project.file, engine.root))
                    throw std::runtime_error("SDK examples are read-only. Choose New project to create an editable copy.");
        }

        fs::path Destination(const Library& library, const fs::path& output)
        {
            if (!output.is_absolute() || !output.has_filename())
                throw std::runtime_error("Choose a new project folder with an absolute path.");
            const auto directory = output.lexically_normal();
            if (fs::exists(directory))
                throw std::runtime_error("This folder already exists. Choose a new project name or location.");
            for (const auto& engine : library.engines)
                if (engine.installed && Within(directory, engine.root))
                    throw std::runtime_error("Choose a project folder outside the SDK.");
            return directory;
        }

        void SetCompiler(const fs::path& bin)
        {
            // The Hub has one active job. Keep its compiler selection local to
            // this process so a launched editor inherits it for packaging too.
            if (!SetEnvironmentVariableW(L"ACE_MINGW_BIN", bin.empty() ? nullptr : bin.c_str()))
                throw std::runtime_error("Cannot set the compiler directory.");
        }
    }

    Plan Prepare(const Library& library, const Request& request)
    {
        Plan plan;
        plan.engine = library.Current();
        plan.action = request.action;
        const auto& engine = plan.engine;
        if (!fs::is_regular_file(engine.host))
            throw std::runtime_error("AceBuild is missing. Locate the engine again under Engines.");
        if (engine.installed)
            plan.compiler = CompilerDirectory(library);

        const auto id = std::to_string(GetCurrentProcessId()) + "-"
            + std::to_string(std::chrono::steady_clock::now().time_since_epoch().count());
        plan.logs = library.directory / "Logs" / id;
        const auto add = [&](const wchar_t* label, Projects::Names args) {
            args.insert(args.begin(), engine.host.string());
            if (!engine.installed)
                args.insert(args.end(), {"--root", engine.root.string()});
            const auto log = plan.logs / (std::to_string(plan.steps.size() + 1) + "-" + args[1] + ".log");
            plan.steps.push_back({label, std::move(args), log});
        };
        bool checkoutProject = false;
        const auto job = request.action;
        if (job == Action::Verify)
        {
            if (!engine.installed)
                throw std::runtime_error("Select an installed SDK to verify its inventory.");
            add(L"Checking installed files", {"verify-install"});
            return plan;
        }
        if (job == Action::Blank || job == Action::Example)
        {
            const auto& name = request.name;
            ValidateName(name);
            const auto output = Destination(library, request.output);
            plan.project = output / (name + ".aceproject");
            if (job == Action::Blank)
                add(L"Creating blank project", {"new", "--project", name, "--template", "blank", "--output", output.string()});
            else
            {
                if (!engine.installed || !fs::is_regular_file(engine.root / "Examples" / name / (name + ".aceproject")))
                    throw std::runtime_error("Select an example from the active SDK.");
                add(L"Copying example", {"example", "--project", name, "--output", output.string()});
            }
        }
        else
        {
            const auto project = Inspect(request.file);
            CheckProject(library, project);
            plan.project = project.file;
            checkoutProject = project.InCheckout(engine);
            if (job == Action::Upgrade)
            {
                const auto output = Destination(library, request.output);
                if (Within(output, project.file.parent_path()))
                    throw std::runtime_error("Choose a folder outside the original project for the upgraded copy.");
                plan.project = output / project.file.filename();
                add(L"Upgrading a separate copy", {"upgrade", "--project", project.file.string(), "--output", output.string()});
                return plan;
            }
            if (engine.Series() != project.settings.engine)
                throw std::runtime_error("Requires Ace " + project.settings.engine + ". Switch engines or upgrade a copy.");
            if (job == Action::Associate)
            {
                if (checkoutProject)
                    throw std::runtime_error("A built-in project uses its own checkout.");
                add(L"Updating engine association", {"associate", "--project", project.file.string()});
                return plan;
            }
            if (!project.Matches(engine))
                throw std::runtime_error("This project points to another installation. Switch engines or repair its link.");
            if (!checkoutProject && project.association.empty())
                add(L"Linking project to engine", {"associate", "--project", project.file.string()});
            if (job != Action::Open)
            {
                ValidateName(request.name);
                const std::string action = job == Action::AddPlugin ? "add-plugin"
                    : job == Action::Enable ? "enable-plugin" : "disable-plugin";
                add(L"Validating plugin changes", {action, "--project",
                    checkoutProject ? project.settings.name : project.file.string(), "--name", request.name});
                return plan;
            }
            if (project.settings.editorModules.empty())
                throw std::runtime_error("This project has no editor extension. Choose a project with an editor.");
        }

        const auto name = plan.project.stem().string();
        add(L"Building editor", {"build", "--project", checkoutProject ? name : plan.project.string(),
            "--profile", "editor", "--jobs", "6"});
        Build::Request build;
        build.root = engine.root;
        build.configuration = "Debug";
        build.platform = "Windows";
        build.tests = false;
        build.targets = {"AceEditor", "AceLauncher"};
        plan.external = !checkoutProject;
        if (plan.external)
            build.external = plan.project;
        plan.editor = Build::Layout(build, name, true).binaries / "AceEditor.exe";
        return plan;
    }

    std::wstring ReadLog(const fs::path& path)
    {
        std::ifstream input(path, std::ios::binary | std::ios::ate);
        if (!input)
            return {};
        constexpr std::streamoff limit = 64 * 1024;
        const std::streamoff size = input.tellg();
        if (size <= 0)
            return {};
        const auto length = (std::min)(limit, size);
        input.seekg(size - length);
        std::string log(static_cast<size_t>(length), '\0');
        input.read(log.data(), length);
        log.resize(static_cast<size_t>(input.gcount()));
        return Display(log);
    }

    void LaunchEditor(const Plan& plan, const fs::path& capture)
    {
        if (plan.editor.empty() || !fs::is_regular_file(plan.editor))
            throw std::runtime_error("The editor executable is missing after build. Check the build log.");
        auto text = L"\"" + plan.editor.wstring() + L"\"";
        if (!capture.empty())
            text += L" --capture \"" + capture.wstring() + L"\"";
        STARTUPINFOW startup{};
        startup.cb = sizeof(startup);
        PROCESS_INFORMATION process{};
        if (!CreateProcessW(plan.editor.c_str(), text.data(), nullptr, nullptr, FALSE, CREATE_NO_WINDOW,
                nullptr, plan.project.parent_path().c_str(), &startup, &process))
            throw std::runtime_error("Could not start the editor. Windows error " + std::to_string(GetLastError()));
        CloseHandle(process.hThread);
        if (!capture.empty())
        {
            DWORD status{};
            const bool ok = WaitForSingleObject(process.hProcess, 90000) == WAIT_OBJECT_0
                && GetExitCodeProcess(process.hProcess, &status) && !status;
            CloseHandle(process.hProcess);
            if (!ok || !fs::is_regular_file(capture))
                throw std::runtime_error("Offscreen editor launch failed.");
            return;
        }
        CloseHandle(process.hProcess);
    }

    void Runner::Start(Plan job)
    {
        if (Busy() || job.steps.empty())
            throw std::logic_error("A valid operation requires an idle Hub.");
        fs::create_directories(job.logs.parent_path());
        if (!fs::create_directory(job.logs))
            throw std::runtime_error("Log location already in use.");
        SetCompiler(job.compiler);
        task = std::move(job);
        stage = 0;
        error.clear();
        Next();
    }

    void Runner::Next()
    {
        pending = std::async(std::launch::async, [step = task.steps.at(stage), root = task.engine.root] {
            return Build::Run(step.arguments, root, false, step.log);
        });
    }

    bool Runner::Poll()
    {
        if (!Busy() || pending.wait_for(std::chrono::seconds(0)) != std::future_status::ready)
            return false;
        try
        {
            const int code = pending.get();
            if (code != 0)
                error = L"AceBuild failed (exit " + std::to_wstring(code) + L")";
            else if (++stage < task.steps.size())
                Next();
            else if (!task.editor.empty() && !fs::is_regular_file(task.editor))
                error = L"Build finished without an editor executable.";
            else if (!task.editor.empty() && task.external)
            {
                std::ifstream workspace(task.editor.parent_path() / "Ace.workspace");
                std::string schema, root, file, extra;
                if (!std::getline(workspace, schema) || schema != "AceWorkspace 1" || !std::getline(workspace, root)
                    || !std::getline(workspace, file) || std::getline(workspace, extra)
                    || !Same(root, task.engine.root) || !Same(file, task.project))
                    error = L"The built editor points to a different engine or project. Rebuild before opening.";
            }
        }
        catch (const std::exception& e) { error = Display(e.what()); }
        return !Busy();
    }

    std::wstring Runner::Status() const
    {
        if (!error.empty())
            return error;
        if (Busy())
            return task.steps.at(stage).label + L"   " + std::to_wstring(stage + 1)
                + L" / " + std::to_wstring(task.steps.size());
        return Succeeded() ? L"Completed" : L"Ready";
    }

    std::wstring Runner::Output() const
    {
        std::wstring lines;
        for (size_t i = 0; i <= stage && i < task.steps.size(); ++i)
        {
            const auto& step = task.steps[i];
            lines += L"> " + Display(Build::CommandLine(step.arguments)) + L"\r\n" + ReadLog(step.log) + L"\r\n";
        }
        if (!error.empty())
            lines += error + L"\r\n";
        return lines;
    }
}
