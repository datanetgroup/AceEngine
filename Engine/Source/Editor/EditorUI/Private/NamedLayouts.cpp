#include "Workspace.h"

#include <algorithm>
#include <stdexcept>

namespace Ace::Edit
{
    namespace
    {
        bool ValidName(const std::string& name)
        {
            return !name.empty() && name.size() <= 40 && name.front() != ' ' && name.back() != ' '
                && std::ranges::all_of(name, [](char c) {
                    return (c >= 'A' && c <= 'Z') || (c >= 'a' && c <= 'z') || (c >= '0' && c <= '9')
                        || c == ' ' || c == '-' || c == '_';
                });
        }
    }

    void Workspace::ListLayouts()
    {
        savedLayouts.clear();
        std::error_code error;
        for (fs::directory_iterator it(folder / "Layouts", error), end; !error && it != end; it.increment(error))
        {
            const auto& file = it->path();
            if (file.extension() != ".ini" || !it->is_regular_file(error) || it->is_symlink(error))
                continue;
            const auto stem = file.stem().u8string();
            if (!stem.starts_with(u8"Layout-"))
                continue;
            const std::string name(stem.begin() + 7, stem.end());
            if (ValidName(name))
                savedLayouts.push_back(name);
        }
        std::ranges::sort(savedLayouts);
        if (layoutName.empty() && !savedLayouts.empty())
            layoutName = savedLayouts.front();
    }

    void Workspace::ApplyLayout(Layout next)
    {
        next.autosave = layout.autosave;
        if (next.page == Shelf::Tools && project.panels.empty())
            next.ResumeShelf();
        layout = next;
        graphOpen = false;
        pressed.reset();
        typing.reset();
        rebuildWindows = true;
        canvasFocus = true;
    }

    void Workspace::NamedLayout(Action action, Id value)
    {
        if (action == Action::CycleLayout)
        {
            if (savedLayouts.empty())
                throw std::invalid_argument("No saved layouts yet. Enter a name and choose Save layout.");
            auto i = std::ranges::find(savedLayouts, layoutName) - savedLayouts.begin();
            const auto count = std::ptrdiff_t(savedLayouts.size());
            if (i == count && value)
                i = -1;
            layoutName = savedLayouts[std::size_t((i + (value ? 1 : -1) + count) % count)];
            return;
        }
        if (!ValidName(layoutName))
            throw std::invalid_argument("Use 1 to 40 letters, numbers, spaces, underscores or dashes for a layout.");
        const auto path = folder / "Layouts" / ("Layout-" + layoutName + ".ini");
        if (fs::is_symlink(path) || fs::is_symlink(path.parent_path()))
            throw std::invalid_argument("Choose a local layout file.");
        if (action == Action::SaveLayout)
        {
            RememberWindows();
            auto snapshot = layout;
            if (snapshot.page == Shelf::Preferences || snapshot.page == Shelf::Commands)
                snapshot.ResumeShelf();
            fs::create_directories(path.parent_path());
            snapshot.Save(path, views);
            ListLayouts();
            Log("Saved layout " + layoutName);
            return;
        }
        if (!fs::is_regular_file(path))
            throw std::invalid_argument("Choose a saved layout with the arrow buttons.");
        Layout next;
        next.Restore(path, views);
        ApplyLayout(next);
        Log("Opened layout " + layoutName);
    }
}
