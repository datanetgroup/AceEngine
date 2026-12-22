#include "Workspace.h"
#include "PanelStyle.h"

#ifndef NOMINMAX
#define NOMINMAX
#endif
#include <windows.h>

#include <algorithm>
#include <charconv>
#include <fstream>
#include <sstream>
#include <stdexcept>

namespace Ace::Edit
{
    Preferences::Preferences() : keys{
        {Action::Save, "save", "Save level", 'S'},
        {Action::SaveLevelAs, "saveAs", "Save level as", Shift + 'S'},
        {Action::ShowLevels, "levels", "Open Levels", 'O'},
        {Action::NewLevel, "new", "New level", 'N'},
        {Action::ShowActors, "place", "Place Actors", Shift + 'A'},
        {Action::ShowAssets, "assets", "Content Browser", 'B'},
        {Action::ActorFilter, "filter", "Find in Outliner", 'F'},
        {Action::Search, "commands", "Search commands", 'K'},
        {Action::Duplicate, "duplicate", "Duplicate actors", 'D'},
        {Action::Undo, "undo", "Undo", 'Z'},
        {Action::Redo, "redo", "Redo", 'Y'},
        {Action::SplitViews, "split", "Split view", VK_SPACE},
        {Action::GraphTab, "graph", "Open AceGraph", 'G'},
        {Action::ShowProjects, "projects", "Show projects", 'P'},
        {Action::ShowLog, "output", "Show output", 'L'},
    } {}

    std::string Shortcut::Describe(int chord)
    {
        const auto key = chord & 255;
        const auto prefix = chord & Preferences::Shift ? "Ctrl+Shift+" : "Ctrl+";
        return prefix + (key == VK_SPACE ? std::string("Space") : std::string(1, char(key)));
    }

    void Preferences::Validate() const
    {
        if (theme >= Style::Themes.size() || interval < 1 || interval > 3600 || !(orbit >= .1f && orbit <= 5.f))
            throw std::invalid_argument("Invalid preference. Recovery uses 1 to 3600 seconds and look sensitivity uses 0.1 to 5.");
        std::map<int, std::string> used{{'C', "Copy"}, {'V', "Paste"}, {'A', "Select all"}, {Shift + 'Z', "Redo"}};
        for (auto digit : {'0', '6', '7', '8', '9'})
            used.emplace(digit, "Camera bookmark");
        for (const auto& shortcut : keys)
        {
            const auto code = shortcut.binding;
            const auto key = code & 255;
            if (code < 0 || code >= Shift * 2 || !(key == VK_SPACE || (key >= 'A' && key <= 'Z')
                || (key >= '0' && key <= '9')))
                throw std::invalid_argument("Use Ctrl with a letter, digit or Space. Shift is optional.");
            if (const auto [it, ok] = used.emplace(code, shortcut.label); !ok)
                throw std::invalid_argument(Shortcut::Describe(code) + " is assigned to " + it->second + " and " + shortcut.label);
        }
    }

    void Preferences::Load(const fs::path& path)
    {
        if (!fs::exists(path))
            return;
        if (fs::is_symlink(path) || !fs::is_regular_file(path) || fs::file_size(path) > 32768)
            throw std::invalid_argument("Invalid editor preferences file");
        std::ifstream input(path);
        Preferences draft;
        std::string tag;
        int version{};
        if (!(input >> tag >> version >> draft.theme >> draft.autosave >> draft.interval >> draft.orbit
            >> draft.invertY >> draft.reverseZoom) || tag != "AcePreferences" || version != 1)
            throw std::invalid_argument("Incompatible editor preferences");
        std::set<std::string> seen;
        while (input >> tag && tag != "end")
        {
            auto found = std::ranges::find(draft.keys, tag, &Shortcut::name);
            if (found == draft.keys.end() || !seen.insert(tag).second || !(input >> found->binding))
                throw std::invalid_argument("Invalid editor shortcut " + tag);
        }
        if (tag != "end" || !(input >> std::ws).eof())
            throw std::invalid_argument("Incomplete or trailing editor preferences");
        draft.Validate();
        *this = std::move(draft);
    }

    void Preferences::Save(const fs::path& path) const
    {
        Validate();
        if (fs::exists(path))
        {
            // A newer or unrecognized file should survive a downgrade.
            Preferences previous;
            previous.Load(path);
        }
        std::ostringstream data;
        data.precision(9);
        data << "AcePreferences 1 " << theme << ' ' << autosave << ' ' << interval << ' ' << orbit << ' '
            << invertY << ' ' << reverseZoom << '\n';
        for (const auto& shortcut : keys)
            data << shortcut.name << ' ' << shortcut.binding << '\n';
        data << "end\n";
        const auto bytes = data.str();
        AssetTools::Publish(path, Assets::Bytes(bytes.begin(), bytes.end()));
    }

    Action Preferences::Resolve(int key, bool shifted) const
    {
        if (key == 'Z' && shifted)
            return Action::Redo;
        const auto it = std::ranges::find(keys, key + (shifted ? Shift : 0), &Shortcut::binding);
        return it == keys.end() ? Action::None : it->action;
    }

    std::string Preferences::KeyName(Action action) const
    {
        const auto it = std::ranges::find(keys, action, &Shortcut::action);
        return it == keys.end() ? std::string{} : Shortcut::Describe(it->binding);
    }

    std::string Preferences::Hint(Action action, std::string hint) const
    {
        if (hint.find("Ctrl+") == hint.npos)
            return hint;
        const auto it = std::ranges::find(keys, action, &Shortcut::action);
        if (it == keys.end() || it->binding == it->original)
            return hint;
        const auto original = Shortcut::Describe(it->original);
        const auto pos = hint.find(original);
        if (pos != hint.npos)
            hint.replace(pos, original.size(), Shortcut::Describe(it->binding));
        return hint;
    }

    void Workspace::InitPreferences()
    {
        // Tests and captures have no owner. They must never change a real user's preferences.
        preferencesFile = folder / "Preferences.ini";
        if (mainWindow)
        {
            std::wstring path(32768, L'\0');
            const auto size = GetEnvironmentVariableW(L"LOCALAPPDATA", path.data(), DWORD(path.size()));
            if (size && size < path.size())
            {
                path.resize(size);
                preferencesFile = fs::path(path) / "Ace/Editor/Preferences.ini";
            }
        }
        preferences.autosave = layout.autosave;
        try { preferences.Load(preferencesFile); }
        catch (const std::exception& e) { Log(e.what()); }
        ApplyPreferences();
    }

    void Workspace::ApplyPreferences()
    {
        layout.autosave = preferences.autosave;
        for (auto& view : views)
        {
            view.orbitSensitivity = preferences.orbit;
            view.invertY = preferences.invertY;
            view.reverseZoom = preferences.reverseZoom;
        }
        if (pendingRevision)
            autoAt = Clock::now() + std::chrono::seconds(preferences.interval);
    }

    void Workspace::UpdatePreferences(Preferences next)
    {
        next.Save(preferencesFile);
        preferences = std::move(next);
        ApplyPreferences();
        preferenceStatus = "Personal preferences saved";
        conflict = false;
    }

    void Workspace::PreferenceAction(Action action, Id value)
    {
        auto next = preferences;
        shortcutCapture.reset();
        preferenceStatus.clear();
        conflict = false;
        switch (action)
        {
        case Action::PreferenceTab: preferencePage = unsigned(value); return;
        case Action::BindShortcut: shortcutCapture = value; return;
        case Action::ResetShortcut: next.keys.at(value).binding = next.keys.at(value).original; break;
        case Action::AutoSave: next.autosave = value ? Preferences{}.autosave : !layout.autosave; break;
        case Action::Theme: next.theme = value ? 0u : (next.theme + 1) % unsigned(Style::Themes.size()); break;
        case Action::InvertOrbit: next.invertY = !value && !next.invertY; break;
        case Action::ReverseZoom: next.reverseZoom = !value && !next.reverseZoom; break;
        case Action::RecoveryTime:
            if (!value)
            {
                Begin({{}, action, 0, {}}, std::to_string(next.interval));
                return;
            }
            next.interval = Preferences{}.interval;
            break;
        case Action::OrbitSpeed:
            if (!value)
            {
                Begin({{}, action, 0, {}}, Style::Decimal(next.orbit));
                return;
            }
            next.orbit = Preferences{}.orbit;
            break;
        default: return;
        }
        UpdatePreferences(std::move(next));
    }

    void Workspace::PreferenceCommit(Action action)
    {
        auto next = preferences;
        const auto end = text.data() + text.size();
        const auto parsed = action == Action::RecoveryTime ? std::from_chars(text.data(), end, next.interval)
            : std::from_chars(text.data(), end, next.orbit);
        if (parsed.ec != std::errc{} || parsed.ptr != end)
            throw std::invalid_argument("Enter a number");
        UpdatePreferences(std::move(next));
    }

    void Workspace::CaptureShortcut(const App::Event& event)
    {
        if (event.input != App::Input::Key || event.value == VK_CONTROL || event.value == VK_SHIFT)
            return;
        const auto index = *shortcutCapture;
        shortcutCapture.reset();
        if (event.value == VK_ESCAPE)
            return;
        if (!event.control)
            throw std::invalid_argument("Hold Ctrl and press a key. Shift is optional.");
        auto next = preferences;
        next.keys.at(index).binding = event.value + (event.shift ? Preferences::Shift : 0);
        UpdatePreferences(std::move(next));
    }
}
