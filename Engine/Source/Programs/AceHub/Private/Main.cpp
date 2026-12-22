#include "Window.h"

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
    const bool check = !args.empty() && (args.front() == L"--check-hub" || args.front() == L"--check-sdk");
    try
    {
        Services services;
        if (check)
        {
            if (args.size() != 2)
                throw std::runtime_error("Use --check-hub NEW_DIR or --check-sdk NEW_DIR.");
            const auto directory = fs::absolute(args[1]).lexically_normal();
            if (!fs::create_directories(directory))
                throw std::runtime_error("Choose a new test directory.");
            Window test(directory / "Settings", Executable(), directory / "My Projects");
            test.Check(directory, args.front() == L"--check-sdk");
            return 0;
        }
        if (args.size() > 1)
            throw std::runtime_error("Open Ace Hub with an optional .aceproject path.");
        Window window(KnownFolder(FOLDERID_LocalAppData) / "Ace/Hub", Executable(),
            KnownFolder(FOLDERID_Profile) / "Ace Projects");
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
