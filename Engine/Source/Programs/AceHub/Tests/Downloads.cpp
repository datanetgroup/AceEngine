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

        void CheckCatalog()
        {
            const auto entry = [](std::string tag, std::string version, std::string flag = "false",
                                  std::string platform = "Windows-x64", std::string digest = std::string(64, 'a')) {
                return R"({"tag_name":")" + tag + R"(","draft":false,"prerelease":)" + flag +
                    R"(,"assets":[{"state":"uploaded","size":70,"name":"Ace-)" + version + "-" + platform +
                    R"(.zip","digest":"sha256:)" + digest + R"("}]})";
            };
            Releases list;
            AppendReleases(list, "[]");
            Require(list.empty(), "Empty GitHub feed produced releases.");
            AppendReleases(list, "[" + entry("v0.4.0", "0.4.0") + "," + entry("0.4.1", "0.4.1") + ","
                + entry("v0.4.10", "0.4.10") + "," + entry("v1.0.0", "1.0.1") + ","
                + entry("v0.4.2", "0.4.2", "true") + "," + entry("v0.4.3", "0.4.3", "false", "Linux-x64") + ","
                + entry("v0.4.4", "0.4.4", "false", "Windows-x64", "missing") + ","
                + entry("v0.4.5-rc", "0.4.5-rc") + "," + entry("v../6", "../6") + ","
                + entry("v01.0.0", "01.0.0") + R"(,{"draft":true},{},null])");
            AppendReleases(list, "[" + entry("v0.4.1", "0.4.1") + "," + entry("v0.4.9", "0.4.9") + "]");
            Require(list.size() == 5 && list.at(0).version == "0.4.10" && list.at(1).version == "0.4.9"
                && list.at(2).version == "0.4.2" && list.at(2).prerelease && list.at(3).tag == "v0.4.1"
                && list.at(4).version == "0.4.0", "Wrong release filtering or order.");

            Releases channels;
            AppendReleases(channels, "[" + entry("0.4.0", "0.4.0", "true") + "]");
            Require(channels.size() == 1 && channels.front().prerelease && channels.front().tag == "0.4.0",
                "A numeric prerelease should appear as Beta and retain its download tag.");
            AppendReleases(channels, "[" + entry("v0.4.0", "0.4.0") + "," + entry("0.4.1", "0.4.1") + "]");
            AppendReleases(channels, "[" + entry("v0.4.1", "0.4.1", "true") + ","
                + entry("0.5.0", "0.5.0", "true") + "," + entry("0.5.1", "0.5.1", "null") + "]");
            Require(channels.size() == 3 && channels[0].prerelease && channels[0].version == "0.5.0"
                && !channels[1].prerelease && channels[1].tag == "0.4.1"
                && !channels[2].prerelease && channels[2].tag == "v0.4.0", "Stable SDKs must win duplicate versions.");
        }
    }

    void Window::WaitForRelease(bool expectFailure)
    {
        using namespace std::chrono_literals;
        const auto deadline = std::chrono::steady_clock::now() + 10min;
        while (Transferring())
        {
            if (std::chrono::steady_clock::now() >= deadline)
            {
                transfer.cancelled = true;
                throw std::runtime_error("Hub download timed out.");
            }
            PollRelease();
            std::this_thread::sleep_for(10ms);
        }
        if (problem && !expectFailure)
            throw std::runtime_error(fs::path(notice).string());
        Require(problem == expectFailure, "Unexpected release operation status.");
    }

    // Explicit online smoke test. Use the real feed, WinHTTP download and
    // install controls, with a fresh library separate from the user's SDKs.
    void Window::CheckInstall(const fs::path& directory, const std::string& version)
    {
        checking = true;
        Require(library.engines.empty(), "Expected an isolated standalone Hub.");
        Go(Page::Available);
        WaitForRelease();
        const auto sdk = std::ranges::find(releases, version, &Release::version);
        if (sdk == releases.end())
            throw std::runtime_error("No installable Windows SDK for Ace " + version + " on GitHub.");
        const auto index = static_cast<size_t>(sdk - releases.begin());
        first = index;
        Capture(directory / "Available.png");
        const Control action{Command::Install, index};
        Require(std::ranges::find(zones, action, &Zone::control) != zones.end(), "Missing Install button.");
        Invoke(action);
        WaitForRelease();
        Capture(directory / "Installed.png");
        const auto root = library.EnginesFolder() / version;
        Require(library.engines.size() == 1 && Same(library.Current().root, root)
            && Build::EngineVersion(root) == version, "Incorrect SDK after installation.");
        Require(std::ranges::find(zones, action, &Zone::control) == zones.end(), "Install still offered after success.");
        Library saved;
        saved.Load(library.directory, directory / "AceHub.exe", library.projectsFolder);
        Require(saved.engines.size() == 1 && Same(saved.Current().root, root), "SDK lost on restart.");
        std::cout << "Installed " << sdk->tag << (sdk->prerelease ? " Beta" : " Stable") << " from GitHub, "
            << sdk->bytes << " bytes, SHA-256 " << sdk->digest << "\n";
    }

    void Window::CheckDownloads(const fs::path& directory, const fs::path& feed)
    {
        using namespace std::chrono_literals;
        checking = true;
        CheckCatalog();
        Require(library.engines.empty(), "Expected an isolated standalone Hub.");
        const auto activate = [&](Control item) {
            Require(std::ranges::find(zones, item, &Zone::control) != zones.end(), "Missing release control.");
            Invoke(item);
            WaitForRelease();
        };

        // Only the two network operations are replaced. Run the normal UI
        // actions, asynchronous installer, ZIP reader and inventory checks.
        listVersions = [](Transfer&) { return Releases{}; };
        downloadFile = [folder = feed.parent_path()](const Release& release, const fs::path& file, Transfer& state) {
            fs::copy_file(folder / release.FileName(), file);
            state.received = release.bytes;
        };
        Capture(directory / "Welcome.png");
        activate({Command::Page, static_cast<size_t>(Page::Available)});
        Capture(directory / "Empty.png");
        listVersions = [feed](Transfer&) {
            std::ifstream input(feed, std::ios::binary);
            const std::string json(std::istreambuf_iterator<char>{input}, {});
            Releases catalog;
            AppendReleases(catalog, json);
            return catalog;
        };
        activate({Command::ListReleases});
        Require(!releases.empty() && releases.size() <= 2, "Expected one or two local SDKs.");
        Capture(directory / "Available.png");
        const auto count = releases.size();
        const auto feedReader = listVersions;
        listVersions = [](Transfer&) -> Releases { throw std::runtime_error("Offline"); };
        Invoke({Command::ListReleases});
        WaitForRelease(true);
        Require(releases.size() == count && releaseError == L"Offline", "Lost the previous catalog when offline.");
        Capture(directory / "Offline.png");
        listVersions = feedReader;
        activate({Command::ListReleases});
        Require(releaseError.empty(), "Release retry did not recover.");

        const auto engines = library.EnginesFolder();
        const auto oldest = releases.back();
        const auto firstRoot = engines / oldest.version;
        // Hold the worker at the first network read until Cancel is clicked.
        const auto local = downloadFile;
        downloadFile = [](const Release&, const fs::path& file, Transfer& state) {
            std::ofstream(file) << "partial";
            state.received = 1;
            const auto deadline = std::chrono::steady_clock::now() + 5s;
            while (!state.cancelled && std::chrono::steady_clock::now() < deadline)
                std::this_thread::sleep_for(10ms);
            state.Check();
        };
        Invoke({Command::Install, releases.size() - 1});
        Capture(directory / "Downloading.png");
        activate({Command::Cancel});
        Require(!fs::exists(firstRoot) && (!fs::exists(engines) || fs::is_empty(engines)), "Cancelled download leaked.");
        downloadFile = local;

        for (size_t i = releases.size(); i-- > 0;)
        {
            Capture(directory / ("Before-" + releases[i].version + ".png"));
            activate({Command::Install, i});
            Require(Same(library.Current().root, firstRoot), "Installing a patch silently changed the active engine.");
            Require(Build::EngineVersion(engines / releases[i].version) == releases[i].version, "Wrong SDK published.");
        }
        Capture(directory / "Installed.png");
        Require(std::ranges::none_of(zones, [](const Zone& zone) { return zone.control.command == Command::Install; }),
            "The Hub offered to replace an installed release.");
        const auto manifest = Build::HashFile(firstRoot / "Ace.install");
        bool refused{};
        try
        {
            Transfer state;
            InstallRelease(oldest, engines, state, local);
        }
        catch (const std::runtime_error&) { refused = true; }
        Require(refused && manifest == Build::HashFile(firstRoot / "Ace.install"), "Replaced an existing SDK.");
        Library saved;
        saved.Load(library.directory, directory / "AceHub.exe", library.projectsFolder);
        Require(saved.engines.size() == releases.size() && Same(saved.Current().root, firstRoot), "SDK lost on restart.");
        if (releases.size() == 2)
        {
            activate({Command::Engine, 1});
            Require(library.Current().version == releases.front().version, "Could not select the new patch.");
            Capture(directory / "Selected.png");
        }
        activate({Command::Installed});
        Capture(directory / "Library.png");
        std::cout << "Verified " << releases.size() << " offline SDK install(s), cancellation, selection and restart\n";
    }
}
