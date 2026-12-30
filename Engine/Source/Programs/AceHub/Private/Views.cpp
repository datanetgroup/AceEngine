#include "Window.h"

#include <algorithm>
#include <array>

namespace Ace::Hub
{
    namespace
    {
        using namespace Palette;
        constexpr int Left = 226, Margin = 32;
        constexpr int Footer = 108;

        Art Type(const fs::path& file)
        {
            if (file.stem() == L"Workshop")
                return Art::Room;
            if (file.stem() == L"SandboxRTS")
                return Art::Landscape;
            return Art::Blank;
        }

        void Heading(Canvas& c, const wchar_t* title, const std::wstring& sub, int available)
        {
            c.Text(title, {Left, 19, available, 39}, 28, Text, true);
            c.Text(sub, {Left, 58, available, 23}, 14, Secondary);
        }

        void Empty(Canvas& c, Box area, const std::wstring& title, const std::wstring& info)
        {
            c.Fill(area, Rail, 10, Border);
            const int y = area.y + area.h / 2;
            c.Text(title, {area.x + 14, y - 28, area.w - 28, 26}, 17, Text, true, true);
            c.Text(info, {area.x + 14, y + 1, area.w - 28, 23}, 14, Secondary, false, true);
        }
    }

    bool Window::ZoneFor(Canvas& c, Box area, Control control)
    {
        zones.push_back({area, control});
        if (focus == control && GetFocus() == handle)
            c.Line(area.x + 7, area.y + area.h + 3, area.x + area.w - 7, area.y + area.h + 3, Palette::Accent, 2.f);
        return hover == control;
    }

    void Window::Button(Canvas& c, Box area, Command command, const std::wstring& label,
                        Icon icon, bool primary, size_t index)
    {
        using namespace Palette;
        const bool over = ZoneFor(c, area, {command, index});
        const auto color = primary ? Dark : Text;
        c.Fill(area, primary ? (over ? AccentHover : Accent) : (over ? Hover : Card), 7,
            primary ? 0 : (over ? Muted : Border));
        if (icon != Icon::None)
        {
            c.Glyph(icon, area.x + (label.empty() ? (area.w - 18) / 2 : 13), area.y + (area.h - 18) / 2, color);
            area.x += 26;
            area.w -= 26;
        }
        c.Text(label, area, 14, color, true, true);
    }

    void Window::Field(Canvas& c, Box area, size_t index, bool readOnly)
    {
        using namespace Palette;
        const bool over = ZoneFor(c, area, {Command::Edit, index});
        c.Fill(area, Palette::Field, 6, GetFocus() == inputs[index] ? Accent : over ? Muted : Border);
        fields[index] = {area.x + 11, area.y + 10, area.w - 22, area.h - 17};
        if (index < 2 && ((GetWindowLongPtrW(inputs[index], GWL_STYLE) & ES_READONLY) != 0) != readOnly)
            SendMessageW(inputs[index], EM_SETREADONLY, readOnly, 0);
    }

    void Window::Templates(Canvas& c, int y)
    {
        using namespace Palette;
        const int right = width - Margin;
        const size_t count = 1 + examples.size();
        const int gap = 14, tile = (right - Left - 2 * gap) / 3;
        c.Text(L"Templates", {Left, y, 170, 24}, 16, Text, true);
        if (count > 3)
        {
            if (firstTemplate)
                Button(c, {right - 162, y - 3, 80, 29}, Command::Previous, L"Previous");
            if (firstTemplate + 3 < count)
                Button(c, {right - 74, y - 3, 74, 29}, Command::More, L"Next");
        }
        for (size_t i = firstTemplate; i < (std::min)(count, firstTemplate + 3); ++i)
        {
            const bool chosen = page == Page::Create && i == choice;
            const auto title = i ? examples[i - 1].stem().wstring() : L"Blank 3D";
            const auto art = i ? Type(examples[i - 1]) : Art::Blank;
            const int x = Left + static_cast<int>(i - firstTemplate) * (tile + gap);
            const Box card{x, y + 35, tile, 155};
            const bool hot = ZoneFor(c, card, {Command::Template, i});
            c.Fill(card, chosen ? Palette::Selected : hot ? Hover : Card, 9, chosen || hot ? Accent : Border);
            c.Cover({x + 7, card.y + 7, tile - 14, 96}, art);
            c.Text(title, {x + 12, card.y + 105, tile - 49, 26}, 16, Text, true);
            c.Text(i ? L"Editable example" : L"Empty scene with a floor", {x + 12, card.y + 128, tile - 22, 21}, 12, Secondary);
            c.Glyph(chosen ? Icon::Check : Icon::Arrow, x + tile - 34, card.y + 116, chosen ? Accent : Secondary);
        }
        if (examples.empty())
        {
            c.Text(L"Using the source checkout", {Left + tile + 36, y + 78, tile * 2 - 40, 30}, 17, Text, true);
            c.Text(L"Open a bundled project from the list or select an installed SDK",
                {Left + tile + 36, y + 112, tile * 2 - 38, 22}, 13, Secondary);
            c.Text(L"under Engines to create editable copies of the examples.",
                {Left + tile + 36, y + 134, tile * 2 - 38, 22}, 13, Secondary);
        }
    }

    void Window::ProjectsView(Canvas& c)
    {
        using namespace Palette;
        const int right = width - Margin, span = right - Left, bar = height - Footer;
        Heading(c, L"Projects", L"Create a project or open an existing workspace.", span - 300);
        if (library.engines.empty())
        {
            Button(c, {right - 114, 30, 114, 40}, Command::Browse, L"Browse", Icon::Folder);
            Empty(c, {Left, 100, span, 165}, L"Install your first engine",
                L"Choose a Windows SDK from GitHub Releases or add an existing installation.");
            Button(c, {Left, 284, 192, 40}, Command::Page, L"Available engines", Icon::Engines, true,
                static_cast<size_t>(Page::Available));
            Button(c, {Left + 204, 284, 150, 40}, Command::AddEngine, L"Add engine", Icon::Folder);
            return;
        }
        Button(c, {right - 274, 30, 114, 40}, Command::Browse, L"Browse", Icon::Folder);
        Button(c, {right - 148, 30, 148, 40}, Command::New, L"New project", Icon::Add, true);
        Templates(c, 97);
        total = tiles.size();
        shown = static_cast<size_t>((std::max)(1, (bar - 345) / 72));
        if (first + shown > total)
            first = total > shown ? total - shown : 0;
        c.Text(library.Current().installed ? L"Recent projects" : L"Project library",
            {Left, 300, 240, 32}, 17, Text, true);
        if (tiles.empty())
        {
            Empty(c, {Left, 341, span, bar - 358}, L"No recent projects",
                L"Drop an .aceproject here, browse your files or choose a template above.");
            return;
        }
        for (size_t i = first; i < (std::min)(total, first + shown); ++i)
        {
            const auto& tile = tiles[i];
            const auto& project = tile.project;
            const auto& file = project.file;
            const int y = 341 + static_cast<int>(i - first) * 72;
            const Box row{Left, y, span, 63};
            const bool hot = ZoneFor(c, row, {Command::Select, i});
            const bool selectedRow = selected == i;
            c.Fill(row, selectedRow ? Palette::Selected : hot ? Hover : Rail, 7, selectedRow ? Accent : Border);
            c.Cover({Left + 10, y + 9, 88, 45}, Type(file), tile.picture);
            c.Text(file.stem().wstring(), {Left + 110, y + 6, span - 293, 25}, 16, Text, true);
            c.Text(file.parent_path().wstring(), {Left + 110, y + 30, span - 293, 23}, 13, Secondary, false, false, true);
            const auto& current = library.Current();
            const bool linked = project.Matches(current);
            const auto tag = !project.Ready() ? L"Unavailable" : !linked ? L"Check engine"
                : tile.builtIn ? L"In checkout" : L"Ace " + Display(project.settings.engine);
            c.Text(tag, {right - 153, y, 114, 63}, 13, !project.Ready() || !linked ? Issue : Secondary, true, true);
            c.Glyph(Icon::Arrow, right - 34, y + 22, selectedRow ? Accent : Muted);
        }
        const auto& project = Selected();
        const auto& current = library.Current();
        if (!tiles[selected].builtIn)
            Button(c, {Left, bar + 14, 86, 38}, Command::Forget, L"Forget");
        if (!project.Ready())
        {
            c.Text(Display(project.error), {Left + 98, bar + 14, span - 98, 38}, 13, Issue);
            return;
        }
        Button(c, {Left + (tiles[selected].builtIn ? 0 : 96), bar + 14, 130, 38},
            Command::ShowFolder, L"Show files", Icon::Folder);
        if (project.settings.engine != current.Series())
        {
            c.Text(L"Requires Ace " + Display(project.settings.engine), {Left + 241, bar + 14, span - 435, 38}, 14, Issue);
            Button(c, {right - 180, bar + 14, 180, 39}, Command::Upgrade, L"Upgrade a copy", Icon::Link, true);
        }
        else if (!project.Matches(current))
            Button(c, {right - 171, bar + 14, 171, 39}, Command::Link, L"Repair link", Icon::Link, true);
        else if (project.settings.editorModules.empty())
            c.Text(L"No editor extension", {right - 172, bar + 14, 172, 39}, 14, Muted);
        else
            Button(c, {right - 173, bar + 14, 173, 39}, Command::Open,
                project.association.empty() && !tiles[selected].builtIn ? L"Link and open" : L"Open editor", Icon::Play, true);
    }

    void Window::CreateView(Canvas& c)
    {
        using namespace Palette;
        const int right = width - Margin, span = right - Left, bar = height - Footer;
        Heading(c, L"New project", L"Choose a template and a location for its files.", span - 150);
        Button(c, {right - 110, 30, 110, 40}, Command::Page, L"Back", Icon::Back);
        Templates(c, 97);
        c.Text(choice ? L"Example name" : L"Project name", {Left, 300, span, 26}, 14, Text, true);
        Field(c, {Left, 331, (std::min)(365, span - 282), 42}, 0, choice != 0);
        const int offset = (std::min)(365, span - 282) + 22;
        c.Text(choice ? L"Copies the example into a new folder." : L"Use letters, numbers and underscores.",
            {Left + offset, 331, span - offset, 42}, 14, Secondary);
        c.Text(L"Parent folder", {Left, 387, span, 26}, 14, Text, true);
        Field(c, {Left, 418, span - 127, 42}, 1);
        Button(c, {right - 115, 418, 115, 42}, Command::Folder, L"Browse", Icon::Folder);
        const auto output = fs::path(Input(1)) / Input(0);
        c.Text(output.wstring(), {Left, 470, span, 24}, 13, Secondary, false, false, true);
        const auto compiler = CompilerDirectory(library);
        c.Text(L"Ace " + Display(library.Current().version) + L"    /    "
            + (compiler.empty() ? L"Set up MinGW under Engines" : compiler.wstring()),
            {Left, bar + 14, span - 229, 40}, 13, Secondary, false, false, true);
        Button(c, {right - 209, bar + 14, 209, 40}, Command::Create, L"Create and open", Icon::Play, true);
    }

    void Window::EnginesView(Canvas& c)
    {
        using namespace Palette;
        const int right = width - Margin, span = right - Left, bar = height - Footer;
        const bool available = page == Page::Available;
        Heading(c, L"Engines", available ? L"Windows x64 SDKs from datanetgroup/AceEngine on GitHub."
            : L"Choose which engine builds and opens your projects.", span - 175);
        const Box local{Left, 92, 102, 34}, remote{Left + 111, 92, 166, 34};
        const bool localHot = ZoneFor(c, local, {Command::Installed});
        const bool remoteHot = ZoneFor(c, remote, {Command::Page, static_cast<size_t>(Page::Available)});
        c.Text(L"Installed", local, 15, !available ? Accent : localHot ? Text : Secondary, true, true);
        c.Text(L"Available engines", remote, 15, available ? Accent : remoteHot ? Text : Secondary, true, true);
        const auto tab = available ? remote : local;
        c.Line(Left, 128, right, 128, Border);
        c.Line(tab.x, 128, tab.x + tab.w, 128, Accent, 2.f);
        if (available)
        {
            AvailableView(c);
            return;
        }
        Button(c, {right - 154, 30, 154, 40}, Command::AddEngine, L"Add engine", Icon::Add, true);
        total = library.engines.size();
        shown = static_cast<size_t>((std::max)(1, (bar - 258) / 82));
        if (!total)
        {
            Empty(c, {Left, 145, span, 175}, L"No engines registered",
                L"Choose Available engines to download an SDK or add the folder containing Ace.install.");
            return;
        }
        if (first + shown > total)
            first = total > shown ? total - shown : 0;
        for (size_t i = first; i < (std::min)(total, first + shown); ++i)
        {
            const auto& engine = library.engines[i];
            const int y = 141 + static_cast<int>(i - first) * 82;
            const Box row{Left, y, span, 72};
            const bool hot = ZoneFor(c, row, {Command::Engine, i});
            const bool active = i == library.active;
            c.Fill(row, active ? Palette::Selected : hot ? Hover : Rail, 8, active ? Accent : Border);
            c.Glyph(Icon::Engines, Left + 20, y + 26, active ? Accent : Secondary);
            c.Text(L"Ace " + Display(engine.version) + (engine.installed ? L"   /   Installed SDK" : L"   /   Source checkout"),
                {Left + 54, y + 7, span - 200, 28}, 16, Text, true);
            c.Text(engine.root.wstring(), {Left + 54, y + 36, span - 200, 22}, 13, Secondary, false, false, true);
            c.Text(active ? L"Selected" : L"Use engine", {right - 122, y, 108, 72}, 14, active ? Accent : Text, true, true);
        }
        const int top = bar - 107;
        c.Line(Left, top, right, top, Border);
        c.Text(L"MinGW compiler", {Left, top + 16, span, 26}, 16, Text, true);
        const auto compiler = CompilerDirectory(library);
        c.Text(compiler.empty() ? L"Choose the matching MinGW bin folder to build projects." : compiler.wstring(),
            {Left, top + 49, span - 255, 35}, 14, compiler.empty() ? Issue : Secondary, false, false, true);
        if (library.Current().installed)
        {
            if (!library.compiler.empty())
                Button(c, {right - 243, top + 47, 86, 38}, Command::ResetCompiler, L"Reset");
            Button(c, {right - 147, top + 47, 147, 38}, Command::Compiler, L"Choose bin", Icon::Folder);
            Button(c, {right - 157, bar + 14, 157, 38}, Command::Verify, L"Verify SDK", Icon::Check, true);
        }
        else
            c.Text(L"Set by the CMake preset", {right - 180, top + 49, 180, 35}, 13, Muted);
        Button(c, {Left, bar + 14, 137, 38}, Command::ShowFolder, L"Show files", Icon::Folder);
    }

    void Window::AvailableView(Canvas& c)
    {
        using namespace Palette;
        const int right = width - Margin, span = right - Left, base = height - 144;
        if (Transferring())
            Button(c, {right - 125, 30, 125, 40}, Command::Cancel, L"Cancel", Icon::Close);
        else
            Button(c, {right - 120, 30, 120, 40}, Command::ListReleases, L"Refresh");

        total = releases.size();
        shown = static_cast<size_t>((std::max)(1, (base - 141) / 82));
        if (first + shown > total)
            first = total > shown ? total - shown : 0;
        if (!total)
        {
            const Box area{Left, 145, span, 172};
            if (listing.valid())
                Empty(c, area, L"Checking GitHub Releases...", L"Installed engines are available while you wait.");
            else if (!releaseError.empty())
                Empty(c, area, L"Could not refresh releases", releaseError);
            else
                Empty(c, area, L"No Windows SDKs published yet",
                    L"Stable and Beta releases appear once the Windows SDK ZIP is uploaded. Choose Refresh to check again.");
        }
        const auto stable = std::ranges::find(releases, false, &Release::prerelease);
        for (size_t i = first; i < (std::min)(total, first + shown); ++i)
        {
            const auto& sdk = releases[i];
            const bool latest = i == static_cast<size_t>(stable - releases.begin());
            const bool primary = latest || (stable == releases.end() && !i);
            const int y = 141 + static_cast<int>(i - first) * 82;
            const auto path = library.EnginesFolder() / sdk.version;
            const auto it = std::ranges::find(library.engines, path, &Engine::root);
            const bool busy = installing.valid() && sdk.version == download.version;
            c.Fill({Left, y, span, 72}, busy ? Palette::Selected : Rail, 8, busy ? Accent : Border);
            c.Glyph(Icon::Engines, Left + 20, y + 26, primary || busy ? Accent : Secondary);
            if (sdk.prerelease)
            {
                const Box badge{right - 227, y + 23, 60, 26};
                c.Fill(badge, Card, 7, Issue);
                c.Text(L"Beta", badge, 13, Issue, true, true);
            }
            const int labelWidth = span - (sdk.prerelease ? 294 : 214);
            c.Text(L"Ace " + Display(sdk.version), {Left + 54, y + 7, labelWidth, 28}, 16, Text, true);
            const auto size = (static_cast<unsigned long long>(sdk.bytes) * 10 + 524288) / 1048576;
            const auto sizeLabel = size ? std::to_wstring(size / 10) + L"." + std::to_wstring(size % 10) + L" MiB"
                : std::to_wstring((sdk.bytes + 1023) / 1024) + L" KiB";
            const auto description = L"Windows x64    /    " + sizeLabel + (latest ? L"    /    Latest stable" : L"");
            c.Text(description, {Left + 54, y + 36, labelWidth, 22}, 13, Secondary);
            const Box action{right - 146, y + 17, 128, 38};
            if (it != library.engines.end())
            {
                const auto index = static_cast<size_t>(it - library.engines.begin());
                if (index == library.active)
                    c.Text(L"Selected", action, 14, Accent, true, true);
                else
                    Button(c, action, Command::Engine, L"Use engine", Icon::Check, false, index);
            }
            else if (!Transferring())
                Button(c, action, Command::Install, L"Install", Icon::Add, primary, i);
            else if (busy)
                c.Text(L"Installing...", action, 14, Accent, true, true);
        }
        c.Line(Left, base, right, base, Border);
        c.Text(L"Install location", {Left, base + 10, span, 23}, 14, Text, true);
        const bool setup = !Transferring() && !library.engines.empty() && library.Current().installed
            && CompilerDirectory(library).empty();
        c.Text(library.EnginesFolder().wstring(), {Left, base + 35, span - (setup ? 170 : 0), 23}, 13, Secondary,
            false, false, true);
        if (setup)
            Button(c, {right - 147, base + 16, 147, 38}, Command::Compiler, L"Choose bin", Icon::Folder);
        if (installing.valid())
        {
            c.Fill({Left, base + 71, span, 5}, Border, 2);
            const auto filled = static_cast<int>(static_cast<std::uint64_t>(span) * transfer.received / download.bytes);
            if (filled > 0)
                c.Fill({Left, base + 71, filled, 5}, Accent, 2);
        }
        else
            c.Text(!releaseError.empty() && total ? L"Refresh failed. Showing the previous list."
                : setup ? L"Choose the MinGW bin folder before building your first project."
                : L"Each version has its own folder. Existing projects keep their engine links.",
                {Left, base + 61, span, 23}, 13, !releaseError.empty() && total ? Issue : Muted);
    }

    void Window::PluginsView(Canvas& c)
    {
        using namespace Palette;
        const int right = width - Margin, span = right - Left, bar = height - Footer;
        Heading(c, L"Plugins", tiles.empty() ? L"Select a project to see its plugins."
            : L"Manage extensions for " + Selected().file.stem().wstring() + L". Reopen the editor to apply changes.", span);
        if (tiles.empty() || !Selected().Ready() || library.engines.empty() || !Selected().Matches(library.Current()))
        {
            Empty(c, {Left, 115, span, 160}, L"Select a compatible project",
                L"Open Projects and check that the project uses the selected engine.");
            Button(c, {right - 158, bar + 14, 158, 38}, Command::Page, L"Projects", Icon::Back, true);
            return;
        }
        total = plugins.size();
        shown = static_cast<size_t>((std::max)(1, (bar - 203) / 66));
        if (first + shown > total)
            first = total > shown ? total - shown : 0;
        c.Text(L"Project and engine plugins", {Left, 99, span, 28}, 16, Text, true);
        if (plugins.empty())
            Empty(c, {Left, 141, span, 133}, L"No plugins found", L"Create a project plugin below.");
        for (size_t i = first; i < (std::min)(total, first + shown); ++i)
        {
            const auto& plugin = plugins[i];
            const int y = 141 + static_cast<int>(i - first) * 66;
            c.Fill({Left, y, span, 58}, Rail, 7, Border);
            c.Glyph(Icon::Plugins, Left + 17, y + 18, plugin.enabled ? Accent : Muted);
            c.Text(Display(plugin.name), {Left + 49, y + 5, span - 309, 25}, 16, Text, true);
            const auto label = !plugin.available ? L"Missing descriptor" :
                (plugin.local ? L"Project  /  " : L"Engine  /  ") + Display(plugin.version);
            c.Text(label, {Left + 49, y + 28, span - 309, 23}, 13, plugin.available ? Secondary : Issue);
            c.Text(plugin.enabled ? L"Enabled" : L"Disabled", {right - 217, y, 94, 58},
                14, plugin.enabled ? Accent : Muted, true, true);
            if (plugin.available)
                Button(c, {right - 113, y + 10, 100, 38}, Command::TogglePlugin,
                    plugin.enabled ? L"Disable" : L"Enable", Icon::None, false, i);
        }
        if (Selected().settings.cook == "Scene")
        {
            c.Text(L"Create a local signal plugin", {Left, bar - 49, span, 24}, 15, Text, true);
            c.Text(L"Adds a component, a panel, a graph and a cooked mesh to this project.",
                {Left, bar - 26, span, 22}, 13, Secondary);
            Field(c, {Left, bar + 13, span - 165, 42}, 0);
            Button(c, {right - 152, bar + 13, 152, 42}, Command::AddPlugin, L"Add plugin", Icon::Add, true);
        }
    }

    void Window::LogView(Canvas& c)
    {
        using namespace Palette;
        const int right = width - Margin, span = right - Left, bar = height - Footer;
        Heading(c, L"Build log", runner.Status(), span - 150);
        if (!runner.Task().steps.empty())
        {
            Button(c, {right - 137, 30, 137, 40}, Command::Logs, L"Log folder", Icon::Folder);
            Field(c, {Left, 100, span, bar - 114}, 2, true);
            if (!runner.Busy() && !runner.Succeeded())
            {
                if (runner.Task().engine.installed && Input(2).find(L"ACE_MINGW_BIN") != std::wstring::npos)
                    Button(c, {right - 298, bar + 14, 162, 38}, Command::Compiler, L"Choose bin", Icon::Folder);
                Button(c, {right - 124, bar + 14, 124, 38}, Command::Retry, L"Retry", Icon::Play, true);
            }
        }
        else
            Empty(c, {Left, 100, span, 190}, L"No activity yet", L"Build output and compiler diagnostics will appear here.");
        if (!runner.Busy())
            Button(c, {Left, bar + 14, 136, 38}, Command::Page, L"Projects", Icon::Back);
    }

    void Window::Draw(Canvas& c)
    {
        using namespace Palette;
        zones.clear();
        total = shown = 0;
        for (auto& field : fields)
            field = {};
        c.Fill({0, 0, 194, height}, Rail);
        c.Line(194, 0, 194, height, Border);
        c.Logo(25, 30);
        c.Text(L"Ace Hub", {69, 21, 119, 43}, 23, Text, true);
        constexpr std::array labels{L"Projects", L"Engines", L"Plugins", L"Build log"};
        constexpr std::array icons{Icon::Projects, Icon::Engines, Icon::Plugins, Icon::Log};
        constexpr std::array pages{Page::Projects, Page::Engines, Page::Plugins, Page::Log};
        for (size_t i = 0; i < labels.size(); ++i)
        {
            const int y = 101 + static_cast<int>(i) * 51;
            const Box box{14, y, 166, 42};
            const bool hot = !runner.Busy() && ZoneFor(c, box, {Command::Page, static_cast<size_t>(pages[i])});
            const bool active = page == pages[i] || (page == Page::Create && !i)
                || (page == Page::Available && pages[i] == Page::Engines);
            if (active || hot)
                c.Fill(box, active ? Palette::Selected : Hover, 7);
            const auto ink = active ? Accent : hot ? Text : Secondary;
            c.Glyph(icons[i], 29, y + 12, ink);
            c.Text(labels[i], {60, y, 116, 42}, 15, ink, true);
        }
        c.Line(22, height - 99, 171, height - 99, Border);
        if (!library.engines.empty())
        {
            const auto& engine = library.Current();
            c.Text(engine.installed ? L"INSTALLED SDK" : L"SOURCE CHECKOUT",
                {22, height - 82, 155, 20}, 11, Muted, true);
            c.Text(L"Ace " + Display(engine.version), {22, height - 60, 154, 28}, 17, Text, true);
        }
        switch (page)
        {
        case Page::Projects: ProjectsView(c); break;
        case Page::Create: CreateView(c); break;
        case Page::Engines:
        case Page::Available: EnginesView(c); break;
        case Page::Plugins: PluginsView(c); break;
        case Page::Log: LogView(c); break;
        }
        if (total > shown && shown)
        {
            const int y = page == Page::Projects ? 299 : 95;
            const int right = width - Margin;
            c.Text(std::to_wstring(first + 1) + L" – " + std::to_wstring(first + shown) + L" of "
                + std::to_wstring(total), {right - 194, y, 110, 30}, 13, Secondary, false, true);
            if (first)
                Button(c, {right - 76, y, 34, 30}, Command::ScrollUp, L"‹");
            if (first + shown < total)
                Button(c, {right - 34, y, 34, 30}, Command::ScrollDown, L"›");
        }
        const int base = height - 39;
        c.Line(195, base, width, base, Border);
        c.Fill({Left, base + 16, 8, 8}, problem ? Error : runner.Busy() || Transferring() ? Issue : Accent, 4);
        const auto info = runner.Busy() ? runner.Status() : Transferring() ? TransferStatus() : notice.empty()
            ? L"Ready" : notice;
        c.Text(info, {Left + 15, base, width - Left - 42, 39}, 13, problem ? Error : Secondary, false, false, true);
    }
}
