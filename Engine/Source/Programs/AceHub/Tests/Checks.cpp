#include "Window.h"

#include "Executor.h"

#include <algorithm>
#include <chrono>
#include <fstream>
#include <iostream>
#include <stdexcept>
#include <thread>

namespace Ace::Hub
{
    namespace
    {
        void Require(bool good, const char* message)
        {
            if (!good)
                throw std::runtime_error(message);
        }

        template<typename F> void Reject(F operation)
        {
            try { operation(); }
            catch (const std::runtime_error&) { return; }
            throw std::runtime_error("Expected invalid input to be rejected.");
        }
    }

    void Window::Capture(const fs::path& path)
    {
        Paint(nullptr, path);
        Require(fs::file_size(path) > 1024, "Missing Hub render.");
        for (const auto& zone : zones)
        {
            const auto& box = zone.area;
            Require(box.w > 0 && box.h > 0 && box.x >= 0 && box.y >= 0
                && box.x + box.w <= width && box.y + box.h <= height, "Hub control outside the window.");
        }
    }

    void Window::Check(const fs::path& directory, bool integration)
    {
        checking = true;
        const auto initial = library.Current();
        const auto resize = [&](int w, int h, float factor) {
            scale = factor;
            ScaleFonts();
            RECT box{0, 0, static_cast<int>(static_cast<float>(w) * scale), static_cast<int>(static_cast<float>(h) * scale)};
            AdjustWindowRectExForDpi(&box, WS_OVERLAPPEDWINDOW, FALSE, 0, GetDpiForWindow(handle));
            SetWindowPos(handle, nullptr, 0, 0, box.right - box.left, box.bottom - box.top, SWP_NOACTIVATE | SWP_NOZORDER);
        };
        const auto click = [&](Control control) {
            const auto it = std::ranges::find(zones, control, &Zone::control);
            Require(it != zones.end(), "Missing expected control.");
            const int x = it->area.x + it->area.w / 2, y = it->area.y + it->area.h / 2;
            const auto point = MAKELPARAM(static_cast<int>(static_cast<float>(x) * scale),
                static_cast<int>(static_cast<float>(y) * scale));
            SendMessageW(handle, WM_LBUTTONDOWN, MK_LBUTTON, point);
            SendMessageW(handle, WM_LBUTTONUP, 0, point);
            if (problem)
                throw std::runtime_error("Hub action failed: " + fs::path(notice).string());
        };
        resize(1152, 720, 1.f);
        Capture(directory / "Projects.png");
        click({Command::New});
        Require(page == Page::Create, "New project did not open.");
        SetWindowTextW(inputs[0], L"Studio");
        Capture(directory / "Create.png");
        Require(Input(0) == L"Studio" && Input(1) == library.projectsFolder.wstring(), "Unexpected project fields.");
        Reject([&] { Identifier(L"bad name"); });
        Reject([&] { Identifier(L"com1"); });
        Reject([&] { Prepare(library, {Action::Blank, {}, directory, "Studio"}); });
        const auto project = library.projectsFolder / "Studio/Studio.aceproject";
        const auto prepared = Prepare(library, {Action::Blank, {}, project.parent_path(), "Studio"});
        Require(prepared.steps.size() == 2 && prepared.steps.front().arguments[1] == "new"
            && prepared.steps.back().arguments[1] == "build" && Same(project, prepared.project), "Bad create and open plan.");
        Require(!fs::exists(project), "Planning modified the project.");
        Require(Key(VK_ESCAPE, true) && page == Page::Projects, "Escape did not leave the form.");
        resize(940, 620, 1.5f);
        Capture(directory / "Compact.png");
        click({Command::Page, static_cast<size_t>(Page::Engines)});
        Capture(directory / "Engines.png");
        Require(page == Page::Engines, "High DPI navigation failed.");
        resize(1152, 720, 1.f);
        library.Remember(directory / "Moved project/Old.aceproject");
        library.Remember(directory / "Moved project/Old.aceproject");
        library.Save();
        Library saved;
        saved.Load(library.directory, initial.host.parent_path() / "AceHub.exe", library.projectsFolder);
        Require(saved.recent.size() == 1 && !Inspect(saved.recent.front()).Ready(), "Recent project recovery failed.");
        library.Forget(saved.recent.front());
        library.Save();
        Require(library.recent.empty(), "Project was not forgotten.");
        std::cout << "Ace Hub views, DPI, navigation, validation and local settings passed\n";
        if (!integration)
            return;
        Require(initial.installed, "Run --check-sdk from the Bin folder of a copied installation.");
        const auto finish = [&](bool expected = true) {
            const auto deadline = std::chrono::steady_clock::now() + std::chrono::minutes(12);
            while (runner.Busy())
            {
                Require(std::chrono::steady_clock::now() < deadline, "Hub operation timed out.");
                Poll();
                std::this_thread::sleep_for(std::chrono::milliseconds(30));
            }
            if (runner.Succeeded() != expected)
                throw std::runtime_error("Unexpected Hub result. Check " + runner.Task().logs.string());
        };
        const auto open = [&] {
            Start({Action::Open, project, {}, {}});
            finish();
            Require(Same(runner.Task().editor, project.parent_path() / "Binaries/Windows/Debug/Editor/AceEditor.exe"),
                "Selected the wrong editor.");
        };
        const auto verify = [&] {
            Start({Action::Verify, {}, {}, {}});
            finish();
        };

        verify();
        Go(Page::Projects);
        Capture(directory / "Installed.png");
        click({Command::Template, 0});
        SetWindowTextW(inputs[0], L"Studio");
        Capture(directory / "New.png");
        const auto compiler = CompilerDirectory(library);
        library.compiler = directory / "Missing compiler";
        click({Command::Create});
        finish(false);
        Require(fs::is_regular_file(project) && retry.action == Action::Open
            && runner.Output().find(L"ACE_MINGW_BIN") != std::wstring::npos, "Missing compiler recovery failed.");
        library.compiler = compiler;
        Capture(directory / "BuildFailed.png");
        click({Command::Retry});
        finish();
        const auto editor = runner.Task().editor;
        Require(fs::is_regular_file(editor) && page == Page::Projects && fs::is_regular_file(runner.Task().logs / "Launch.bmp"),
            "Retry did not launch the editor.");
        Reject([&] { Prepare(library, {Action::Blank, {}, project.parent_path(), "Studio"}); });
        Reject([&] { Prepare(library, {Action::Blank, {}, initial.root / "Prohibited", "Prohibited"}); });
        auto another = library;
        another.engines.push_back({project.parent_path(), initial.host, initial.version, true});
        Reject([&] { Prepare(another, {Action::Associate, project, {}, {}}); });

        library.Load(directory / "Settings", initial.host.parent_path() / "AceHub.exe", directory / "My Projects");
        Refresh();
        Require(!tiles.empty() && Same(Selected().file, project), "Project was missing after restart.");
        Capture(directory / "Recent.png");
        click({Command::Open});
        finish();
        Require(runner.Output().find(L"Native actions 0") != std::wstring::npos, "Reopen did extra work.");
        std::cout << "Creation, missing compiler, retry, recents and zero-action reopen passed\n";

        Go(Page::Plugins);
        Capture(directory / "Add.png");
        click({Command::AddPlugin});
        finish();
        Capture(directory / "Plugins.png");
        const auto enabled = [&] {
            const auto item = std::ranges::find(plugins, "Lantern", &Plugin::name);
            return item != plugins.end() && item->enabled && item->available && item->local;
        };
        Require(enabled(), "Plugin not enabled.");
        Start({Action::Disable, project, {}, "Lantern"});
        finish();
        Require(!enabled(), "Disabling the plugin failed.");
        Start({Action::Enable, project, {}, "Lantern"});
        finish();
        Require(enabled(), "Plugin did not come back.");
        open();
        const auto log = directory / "Editor.log";
        Require(Build::Run({editor.string(), "--check-editor", (directory / "Editor check").string()},
            project.parent_path(), false, log) == 0, "Editor session failed.");
        Require(ReadLog(log).find(L"Plugin panel verified") != std::wstring::npos, "Missing plugin UI.");
        const auto thumbnail = project.parent_path() / "Saved/Editor/Thumbnail.bmp";
        fs::copy_file(directory / "Editor check/Thumbnail.bmp", thumbnail);
        Refresh(project);
        Require(tiles.at(selected).picture != nullptr, "Editor save thumbnail not loaded.");
        Capture(directory / "Preview.png");
        fs::rename(thumbnail, directory / "Unlocked.bmp");

        const auto plugin = project.parent_path() / "Plugins/Lantern/Lantern.aceplugin";
        const auto offline = directory / "Unavailable.aceplugin";
        fs::rename(plugin, offline);
        Start({Action::Open, project, {}, {}});
        finish(false);
        Require(page == Page::Log && fs::is_regular_file(editor) && !fs::exists(runner.Task().logs / "Launch.bmp"),
            "A failed build should stay on its log without starting the old editor.");
        fs::rename(offline, plugin);
        const auto link = project.parent_path() / "Saved/AceBuild/Engine.txt";
        std::ofstream(link) << "AceAssociation 1\n" << initial.version << "\n" << (directory / "Moved").string() << "\n";
        Reject([&] { Prepare(library, {Action::Open, project, {}, {}}); });
        Start({Action::Associate, project, {}, {}});
        finish();
        Require(Inspect(project).Matches(initial), "Failed to repair a stale association.");
        open();
        std::cout << "Plugin management, editor inspection, stale binary refusal and association repair passed\n";

        {
            const auto series = initial.Series();
            Require(series == "0.4" || series == "0.5", "Define the previous engine series for the Hub upgrade check.");
            const std::string previous = series == "0.5" ? "0.4" : "0.3";
            const auto original = directory / "Example";
            const auto example = original / "Workshop.aceproject";
            const auto mechanism = original / "Plugins/Mechanisms/Mechanisms.aceplugin";
            Start({Action::Example, {}, original, "Workshop"});
            finish();
            for (const auto& file : {example, mechanism})
            {
                std::ifstream input(file, std::ios::binary);
                std::string source(std::istreambuf_iterator<char>{input}, {});
                input.close();
                const auto field = "\"engine\": \"" + series + "\"";
                const auto pos = source.find(field);
                Require(pos != source.npos, "Unexpected example descriptor.");
                source.replace(pos, field.size(), "\"engine\": \"" + previous + "\"");
                std::ofstream(file, std::ios::binary) << source;
            }
            const auto copy = directory / "Upgraded copy";
            const auto required = original / "Plugins/Mechanisms/Resources/Controls.txt";
            fs::rename(required, directory / "Unavailable.txt");
            Start({Action::Upgrade, example, copy, {}});
            finish(false);
            Require(!fs::exists(copy) && Inspect(example).settings.engine == previous, "Upgrade damaged the original.");
            fs::rename(directory / "Unavailable.txt", required);
            Start({Action::Upgrade, example, copy, {}});
            finish();
            Require(fs::is_regular_file(copy / "Saved/Upgrade/Report.txt")
                && fs::is_regular_file(copy / "Saved/Upgrade/Original/Workshop.aceproject")
                && Inspect(copy / "Workshop.aceproject").Matches(initial)
                && Inspect(example).settings.engine == previous, "Upgrade recovery failed.");
            Capture(directory / "Upgraded.png");
            std::cout << "Example, failed upgrade and separate copy recovery passed\n";
        }
        verify();
        std::cout << "Installed Hub passed. Engine inventory unchanged.\n";
    }
}
