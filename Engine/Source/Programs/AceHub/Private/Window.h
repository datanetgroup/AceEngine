#pragma once

#include "Canvas.h"
#include "Releases.h"
#include "Tasks.h"

#include <functional>
#include <future>

namespace Ace::Hub
{
    enum class Page { Projects, Create, Engines, Available, Plugins, Log };

    enum class Command
    {
        None, Page, New, Browse, Select, Template, Folder, Create, Open, ShowFolder, Forget, Link, Upgrade,
        Engine, AddEngine, Verify, Compiler, ResetCompiler, TogglePlugin, AddPlugin, Retry, Logs,
        Edit, ScrollUp, ScrollDown, Previous, More, Installed, ListReleases, Install, Cancel
    };

    struct Control
    {
        Command command{};
        size_t index{};
        bool operator==(const Control&) const = default;
    };

    struct Zone
    {
        Box area;
        Control control;
    };

    struct Tile
    {
        Project project;
        Picture picture;
        bool builtIn{};
    };

    class Window
    {
    public:
        Window(const fs::path& home, const fs::path& executable, const fs::path& defaultFolder);
        ~Window();
        Window(const Window&) = delete;
        Window& operator=(const Window&) = delete;
        int Show(int show, const fs::path& project, bool available = false);
        void Check(const fs::path& directory, bool integration);
        void CheckDownloads(const fs::path& directory, const fs::path& feed);
        void CheckInstall(const fs::path& directory, const std::string& version);

    private:
        static LRESULT CALLBACK Dispatch(HWND handle, UINT message, WPARAM wParam, LPARAM lParam);
        LRESULT Handle(UINT message, WPARAM wParam, LPARAM lParam);
        bool Key(UINT key, bool input);
        void Paint(HDC target, const fs::path& capture = {});
        void Draw(Canvas& canvas);
        void ProjectsView(Canvas& canvas);
        void CreateView(Canvas& canvas);
        void EnginesView(Canvas& canvas);
        void AvailableView(Canvas& canvas);
        void PluginsView(Canvas& canvas);
        void LogView(Canvas& canvas);
        void Templates(Canvas& canvas, int y);
        void Button(Canvas& canvas, Box area, Command command, const std::wstring& label,
            Icon icon = Icon::None, bool primary = false, size_t index = 0);
        bool ZoneFor(Canvas& canvas, Box area, Control control);
        void Field(Canvas& canvas, Box area, size_t index, bool readOnly = false);
        void UpdateInputs();
        void ScaleFonts();
        void Go(Page next);
        void Invoke(Control item);
        void Start(const Request& request);
        void Poll();
        void FetchReleases();
        void Install(const Release& release);
        void PollRelease();
        void WaitForRelease(bool expectFailure = false);
        bool Transferring() const { return listing.valid() || installing.valid(); }
        std::wstring TransferStatus() const;
        void Import(const fs::path& file);
        void Refresh(const fs::path& prefer = {});
        void Scroll(int delta);
        void Notify(const std::wstring& message, bool failure = false);
        void Redraw();
        Control Hit(int x, int y) const;
        const Project& Selected() const;
        std::wstring Input(size_t index) const;
        fs::path Pick(bool folder, const wchar_t* title, const fs::path& initial = {}) const;
        void OpenFolder(const fs::path& folder) const;
        bool Confirm(const std::wstring& message) const;
        void Capture(const fs::path& path);

        HWND handle{};
        HWND inputs[3]{};
        HFONT font{}, mono{};
        HBRUSH fieldBrush{};
        Box fields[3]{};
        Library library;
        Runner runner;
        Request retry;
        Releases releases;
        std::function<Releases(Transfer&)> listVersions{ListReleases};
        Download downloadFile{DownloadRelease};
        Release download;
        Transfer transfer;
        std::future<Releases> listing;
        std::future<fs::path> installing;
        bool listed{};
        std::wstring releaseError;
        Page page{};
        std::vector<Tile> tiles;
        Paths examples;
        std::vector<Plugin> plugins;
        size_t selected{}, choice{}, first{}, shown{}, total{}, firstTemplate{};
        std::vector<Zone> zones;
        Control hover, pressed, focus;
        std::wstring notice;
        bool problem{}, checking{}, closeAfter{};
        int width{}, height{};
        float scale{1.f};
    };
}
