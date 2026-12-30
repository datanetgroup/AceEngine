#include "Window.h"
#include "Releases.h"

#include <iostream>
#include <shellapi.h>
#include <shlobj.h>
#include <stdexcept>

namespace
{
    namespace fs = std::filesystem;

    struct Services
    {
        ULONG_PTR graphics{};
        Services()
        {
            SetProcessDpiAwarenessContext(DPI_AWARENESS_CONTEXT_PER_MONITOR_AWARE_V2);
            if (FAILED(CoInitializeEx(nullptr, COINIT_APARTMENTTHREADED)))
                throw std::runtime_error("Unable to initialize the Windows shell.");
            Gdiplus::GdiplusStartupInput input;
            if (Gdiplus::GdiplusStartup(&graphics, &input, nullptr) != Gdiplus::Ok)
            {
                CoUninitialize();
                throw std::runtime_error("Unable to initialize graphics.");
            }
        }
        ~Services()
        {
            Gdiplus::GdiplusShutdown(graphics);
            CoUninitialize();
        }
    };

    fs::path KnownFolder(REFKNOWNFOLDERID id)
    {
        PWSTR raw{};
        if (FAILED(SHGetKnownFolderPath(id, 0, nullptr, &raw)))
            throw std::runtime_error("Windows could not locate the user folder.");
        const fs::path path(raw);
        CoTaskMemFree(raw);
        return path;
    }

    fs::path Executable()
    {
        std::wstring name(32768, L'\0');
        const auto count = GetModuleFileNameW(nullptr, name.data(), static_cast<DWORD>(name.size()));
        if (!count || count >= name.size())
            throw std::runtime_error("Cannot locate Ace Hub.");
        name.resize(count);
        return name;
    }
}

int WINAPI WinMain(HINSTANCE, HINSTANCE, LPSTR, int show)
{
    using namespace Ace::Hub;
    int count{};
    auto raw = CommandLineToArgvW(GetCommandLineW(), &count);
    if (!raw)
        return 1;
    const std::vector<std::wstring> args(raw + 1, raw + count);
    LocalFree(raw);
    const bool live = args.size() == 1 && args.front() == L"--check-releases";
    const bool offline = !args.empty() && args.front() == L"--check-downloads";
    const bool install = !args.empty() && args.front() == L"--check-install";
    const bool check = live || offline || install || (!args.empty() && (args.front() == L"--check-hub" || args.front() == L"--check-sdk"));
    try
    {
        if (live)
        {
            Transfer transfer;
            const auto releases = ListReleases(transfer);
            std::cout << releases.size() << " installable Windows x64 releases\n";
            for (const auto& release : releases)
                std::cout << release.tag << (release.prerelease ? "  Beta  " : "  Stable  ")
                    << release.FileName() << "  " << release.bytes << " bytes\n";
            return 0;
        }
        Services services;
        if (check)
        {
            if (args.size() != (offline || install ? 3u : 2u))
                throw std::runtime_error("Use --check-hub NEW_DIR, --check-sdk NEW_DIR, "
                    "--check-downloads NEW_DIR FEED or --check-install NEW_DIR VERSION.");
            const auto directory = fs::absolute(args[1]).lexically_normal();
            if (!fs::create_directories(directory))
                throw std::runtime_error("Choose a new test directory.");
            Window test(directory / "Settings", offline || install ? directory / "AceHub.exe" : Executable(),
                directory / "My Projects");
            if (install)
                test.CheckInstall(directory, fs::path(args[2]).string());
            else if (offline)
                test.CheckDownloads(directory, fs::absolute(args[2]));
            else
                test.Check(directory, args.front() == L"--check-sdk");
            return 0;
        }
        if (args.size() > 1)
            throw std::runtime_error("Open Ace Hub with --available or an optional .aceproject path.");
        Window window(KnownFolder(FOLDERID_LocalAppData) / "Ace/Hub", Executable(),
            KnownFolder(FOLDERID_Profile) / "Ace Projects");
        if (!args.empty() && args.front() == L"--available")
            return window.Show(show, {}, true);
        return window.Show(show, args.empty() ? fs::path{} : fs::absolute(args.front()));
    }
    catch (const std::exception& e)
    {
        if (check)
            std::cerr << "AceHub: " << e.what() << '\n';
        else
            MessageBoxW(nullptr, Display(e.what()).c_str(), L"Ace Hub", MB_OK | MB_ICONERROR);
        return 1;
    }
}
