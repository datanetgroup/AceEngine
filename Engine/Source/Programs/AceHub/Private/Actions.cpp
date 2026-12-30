#include "Window.h"

#include <Core/Path.h>
#include <algorithm>
#include <shellapi.h>
#include <shobjidl.h>
#include <stdexcept>

namespace Ace::Hub
{
    namespace
    {
        template<class T> struct ComPtr
        {
            T* value{};
            ~ComPtr() { if (value) value->Release(); }
        };
    }

    fs::path Window::Pick(bool folder, const wchar_t* title, const fs::path& initial) const
    {
        ComPtr<IFileOpenDialog> dialog;
        if (FAILED(CoCreateInstance(CLSID_FileOpenDialog, nullptr, CLSCTX_INPROC_SERVER, IID_PPV_ARGS(&dialog.value))))
            throw std::runtime_error("Windows file selection is unavailable.");
        FILEOPENDIALOGOPTIONS flags{};
        dialog.value->GetOptions(&flags);
        if (folder)
            flags |= FOS_PICKFOLDERS;
        else
        {
            const COMDLG_FILTERSPEC types[]{{L"Ace project", L"*.aceproject"}};
            dialog.value->SetFileTypes(1, types);
            flags |= FOS_FILEMUSTEXIST;
        }
        dialog.value->SetOptions(flags | FOS_FORCEFILESYSTEM | FOS_PATHMUSTEXIST | FOS_NOCHANGEDIR);
        dialog.value->SetTitle(title);
        ComPtr<IShellItem> start;
        if (!initial.empty() && SUCCEEDED(SHCreateItemFromParsingName(initial.c_str(), nullptr, IID_PPV_ARGS(&start.value))))
            dialog.value->SetFolder(start.value);
        const auto result = dialog.value->Show(handle);
        if (result == HRESULT_FROM_WIN32(ERROR_CANCELLED))
            return {};
        ComPtr<IShellItem> selection;
        PWSTR path{};
        if (FAILED(result) || FAILED(dialog.value->GetResult(&selection.value))
            || FAILED(selection.value->GetDisplayName(SIGDN_FILESYSPATH, &path)))
            throw std::runtime_error("Windows could not read the selected path.");
        const fs::path selectedPath(path);
        CoTaskMemFree(path);
        return selectedPath;
    }

    void Window::OpenFolder(const fs::path& folder) const
    {
        if (!fs::is_directory(folder) ||
            reinterpret_cast<INT_PTR>(ShellExecuteW(handle, L"open", folder.c_str(), nullptr, nullptr, SW_SHOWNORMAL)) <= 32)
            throw std::runtime_error("Could not open this folder.");
    }

    bool Window::Confirm(const std::wstring& message) const
    {
        return !checking && MessageBoxW(handle, message.c_str(), L"Ace Hub",
            MB_ICONQUESTION | MB_YESNO | MB_DEFBUTTON2) == IDYES;
    }

    const Project& Window::Selected() const
    {
        if (selected >= tiles.size())
            throw std::runtime_error("Select a project first.");
        return tiles[selected].project;
    }

    void Window::Refresh(const fs::path& prefer)
    {
        const auto previous = prefer.empty() && selected < tiles.size() ? Selected().file : prefer;
        examples = library.Examples();
        if (choice > examples.size())
            choice = firstTemplate = 0;
        tiles.clear();
        selected = 0;
        for (const auto& file : library.Projects())
        {
            auto project = Inspect(file);
            const bool checkout = !library.engines.empty() && project.InCheckout(library.Current());
            if (Same(previous, file))
                selected = tiles.size();
            tiles.push_back({std::move(project), LoadPicture(file), checkout});
        }
        plugins.clear();
        if (!tiles.empty() && Selected().Ready() && !library.engines.empty())
            plugins = Plugins(library.Current(), Selected());
    }

    void Window::Go(Page next)
    {
        if (runner.Busy() && next != Page::Log)
            return;
        first = 0;
        page = next;
        hover = pressed = focus = {};
        if (page == Page::Projects || page == Page::Plugins)
        {
            Refresh();
            if (page == Page::Projects)
                first = selected;
            else
            {
                std::string name = "Lantern";
                for (int i = 2; std::ranges::find(plugins, name, &Plugin::name) != plugins.end(); ++i)
                    name = "Lantern" + std::to_string(i);
                SetWindowTextW(inputs[0], Display(name).c_str());
            }
        }
        if (page == Page::Create)
        {
            const auto name = choice ? examples.at(choice - 1).stem().wstring() : L"MyProject";
            SetWindowTextW(inputs[0], name.c_str());
            SetWindowTextW(inputs[1], library.projectsFolder.c_str());
        }
        if (page == Page::Engines)
            first = library.active;
        if (page == Page::Available && !listed && !Transferring())
            FetchReleases();
        SetFocus(handle);
        Redraw();
    }

    void Window::Import(const fs::path& file)
    {
        if (runner.Busy())
            return;
        const auto project = Inspect(file);
        if (!project.Ready())
            throw std::runtime_error(project.error);
        for (size_t i = 0; i < library.engines.size(); ++i)
        {
            const auto& engine = library.engines[i];
            if (engine.installed && Within(project.file, engine.root))
                throw std::runtime_error("Select this SDK under Engines and use New project to copy its example.");
            if (project.InCheckout(engine) || Same(project.association, engine.root))
                library.active = i;
        }
        library.Remember(project.file);
        library.Save();
        choice = firstTemplate = 0;
        Refresh(project.file);
        Go(Page::Projects);
        Notify(L"Project added. Open the editor to build it with the selected engine.");
    }

    void Window::Start(const Request& request)
    {
        auto plan = Prepare(library, request);
        retry = request;
        runner.Start(std::move(plan));
        notice.clear();
        problem = false;
        Go(Page::Log);
        SetWindowTextW(inputs[2], runner.Output().c_str());
        SetTimer(handle, 1, 150, nullptr);
        Redraw();
    }

    void Window::Poll()
    {
        if (!runner.Busy())
            return;
        const bool finished = runner.Poll();
        const auto text = runner.Output();
        if (text != Input(2))
        {
            SetWindowTextW(inputs[2], text.c_str());
            SendMessageW(inputs[2], EM_SETSEL, text.size(), static_cast<LPARAM>(text.size()));
            SendMessageW(inputs[2], EM_SCROLLCARET, 0, 0);
        }
        Redraw();
        if (!finished)
            return;
        KillTimer(handle, 1);
        const auto& job = runner.Task();
        if ((job.action == Action::Blank || job.action == Action::Example) && runner.CompletedSteps() > 0)
        {
            // A compiler failure after 'new' must retry just the build.
            retry = {Action::Open, job.project, {}, {}};
            library.projectsFolder = job.project.parent_path().parent_path();
            library.Remember(job.project);
            library.Save();
        }
        if (!runner.Succeeded())
            Notify(text.find(L"ACE_MINGW_BIN") != std::wstring::npos
                ? L"Choose the matching MinGW bin folder, then retry."
                : L"Check the output above. Correct the problem and retry.", true);
        else if (job.action == Action::Verify)
            Notify(L"SDK verified. All installed files match the inventory.");
        else
        {
            library.Remember(job.project);
            library.Save();
            Refresh(job.project);
            if (!job.editor.empty())
            {
                if (!closeAfter)
                    LaunchEditor(job, checking ? job.logs / "Launch.bmp" : fs::path{});
                Go(Page::Projects);
                Notify(L"Editor ready for " + job.project.stem().wstring() + L". See Build log for details.");
            }
            else if (job.action == Action::AddPlugin || job.action == Action::Enable || job.action == Action::Disable)
            {
                Go(Page::Plugins);
                Notify(L"Plugin settings saved. Open the editor again to rebuild.");
            }
            else
            {
                Go(Page::Projects);
                Notify(job.action == Action::Associate ? L"Engine link updated. Open the editor to rebuild."
                    : L"Upgraded a copy. Inspect Saved\\Upgrade\\Report.txt before switching projects.");
            }
        }
        if (closeAfter)
            DestroyWindow(handle);
    }

    void Window::Scroll(int delta)
    {
        if (total <= shown || !shown)
            return;
        first = static_cast<size_t>(std::clamp(static_cast<int>(first) + delta, 0, static_cast<int>(total - shown)));
        focus = hover = {};
        Redraw();
    }

    void Window::Invoke(Control item)
    {
        if (runner.Busy() && item.command != Command::Logs && item.command != Command::Edit)
            return;
        const auto index = item.index;
        switch (item.command)
        {
        case Command::Page:
            Notify({});
            Go(static_cast<Page>(index));
            break;
        case Command::ListReleases:
            FetchReleases();
            break;
        case Command::Installed:
            Go(Page::Engines);
            break;
        case Command::Install:
            Install(releases.at(index));
            break;
        case Command::Cancel:
            transfer.cancelled = true;
            break;
        case Command::Browse:
            if (const auto file = Pick(false, L"Select an Ace project"); !file.empty())
                Import(file);
            break;
        case Command::Engine:
            library.active = index;
            library.Save();
            choice = firstTemplate = 0;
            Refresh();
            Notify(L"Selected Ace " + Display(library.Current().version) + L" at " + library.Current().root.wstring());
            break;
        case Command::AddEngine:
            if (const auto path = Pick(true, L"Select an engine folder containing Ace.install"); !path.empty())
            {
                library.active = library.Register(path);
                library.Save();
                choice = firstTemplate = 0;
                Refresh();
                Go(Page::Engines);
                Notify(L"Engine added. Verify the SDK or open Projects to begin.");
            }
            break;
        case Command::Verify:
            Start({Action::Verify, {}, {}, {}});
            break;
        case Command::Compiler:
        case Command::ResetCompiler:
        {
            fs::path directory;
            if (item.command == Command::Compiler)
            {
                directory = Pick(true, L"Select the matching MinGW bin folder", CompilerDirectory(library));
                if (directory.empty())
                    return;
                if (!fs::is_regular_file(directory / "c++.exe") || !fs::is_regular_file(directory / "ld.exe"))
                    throw std::runtime_error("Choose a bin folder with c++.exe and ld.exe.");
            }
            library.compiler = directory;
            library.Save();
            Notify(L"Compiler selection saved. The SDK will check compatibility at build time.");
            break;
        }
        case Command::New:
        case Command::Template:
            choice = item.command == Command::New ? 0 : index;
            if (page == Page::Create)
            {
                const auto name = choice ? examples.at(choice - 1).stem().wstring() : L"MyProject";
                SetWindowTextW(inputs[0], name.c_str());
            }
            else
                Go(Page::Create);
            Notify(L"Choose a location outside the engine. A new project folder will be created.");
            UpdateWindow(handle);
            if (!choice)
            {
                SetFocus(inputs[0]);
                SendMessageW(inputs[0], EM_SETSEL, 0, -1);
            }
            break;
        case Command::Folder:
            if (const auto path = Pick(true, L"Choose a parent folder", Input(1)); !path.empty())
                SetWindowTextW(inputs[1], path.c_str());
            break;
        case Command::Create:
        {
            const auto name = choice ? examples.at(choice - 1).stem().string() : Identifier(Input(0));
            const fs::path parent(Input(1));
            Start({choice ? Action::Example : Action::Blank, {}, parent / name, name});
            break;
        }
        case Command::Select:
            selected = index;
            Notify(Selected().Ready() ? Selected().file.wstring() : Display(Selected().error), !Selected().Ready());
            break;
        case Command::Open:
            Start({Action::Open, Selected().file, {}, {}});
            break;
        case Command::ShowFolder:
            OpenFolder(page == Page::Engines ? library.Current().root : Selected().file.parent_path());
            break;
        case Command::Forget:
            if (Confirm(L"Remove this project from Recents? Its files will stay on disk.\n\n" + Selected().file.wstring()))
            {
                library.Forget(Selected().file);
                library.Save();
                Go(Page::Projects);
                Notify(L"Removed from Recents.");
            }
            break;
        case Command::Link:
            if (Confirm(L"Associate this project with the selected engine?\n\n" + Selected().file.wstring()
                         + L"\n\n" + library.Current().root.wstring() + L"\n\nRebuild before opening the editor."))
                Start({Action::Associate, Selected().file, {}, {}});
            break;
        case Command::Upgrade:
        {
            const auto& project = Selected();
            const auto& engine = library.Current();
            const auto parent = Pick(true, L"Choose a parent folder for the upgraded copy", project.file.parent_path().parent_path());
            if (parent.empty())
                break;
            const auto output = parent / (project.file.stem().wstring() + L"-Ace-" + Display(engine.version));
            if (Confirm(L"Upgrade " + project.file.stem().wstring() + L" from Ace " + Display(project.settings.engine)
                + L" to " + Display(engine.version) + L"?\n\nCreate a separate copy at\n" + output.wstring()
                + L"\n\nThe original stays in place. The copy includes a report and backups under Saved\\Upgrade."))
                Start({Action::Upgrade, project.file, output, {}});
            break;
        }
        case Command::AddPlugin:
            Start({Action::AddPlugin, Selected().file, {}, Identifier(Input(0))});
            break;
        case Command::TogglePlugin:
        {
            const auto& plugin = plugins.at(index);
            const auto name = plugin.name;
            if (Confirm(std::wstring(plugin.enabled ? L"Disable " : L"Enable ") + Display(name) + L" for "
                + Selected().file.stem().wstring() + L"?\n\nThis updates the project descriptor. Existing assets stay in place."))
                Start({plugin.enabled ? Action::Disable : Action::Enable, Selected().file, {}, name});
            break;
        }
        case Command::Retry:
            Start(retry);
            break;
        case Command::Logs:
            OpenFolder(runner.Task().logs);
            break;
        case Command::Edit:
            SetFocus(inputs[index]);
            break;
        case Command::ScrollUp: Scroll(-1); break;
        case Command::ScrollDown: Scroll(1); break;
        case Command::Previous:
            if (firstTemplate)
                --firstTemplate;
            break;
        case Command::More:
            if (firstTemplate + 3 <= examples.size())
                ++firstTemplate;
            break;
        case Command::None: break;
        }
        Redraw();
    }
}
