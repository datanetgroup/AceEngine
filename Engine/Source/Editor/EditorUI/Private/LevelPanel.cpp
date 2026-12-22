#include "Workspace.h"
#include "PanelStyle.h"

namespace Ace::Edit
{
    using namespace Style;

    void Workspace::DrawLevelTabs(Canvas& c)
    {
        const int shown = std::min(int(levels.tabs.size()), (width - 51) / 148);
        const int size = std::min(205, (width - 52) / shown);
        levels.offset = std::clamp(levels.offset, 0, int(levels.tabs.size()) - shown);
        c.Fill({0, 57, width, 31}, Deep);
        for (int i = 0; i < shown; ++i)
        {
            const auto key = std::size_t(levels.offset + i);
            const auto& name = levels.tabs[key];
            const bool active = name == levels.active;
            const auto& doc = active ? *document : *levels.inactive.at(name).doc;
            const Rect tab{6 + size * i, 57, size - 2, 31};
            c.Fill(tab, active ? Tile : tab.Has(cursor) ? Edge : Top);
            c.Mark(Icon::Folder, {tab.x + 5, 58, 24, 28}, active ? Mint : Dim);
            c.Text({tab.x + 34, 57, tab.w - 65, 30}, name, active ? Text : Subtle, 12, true);
            if (active)
                c.Fill({tab.x, 86, tab.w, 2}, Mint);
            if (!Playing())
                Zone(tab, Action::SwitchLevel, "Switch to " + name + "    Wheel scrolls open tabs", key);
            if (doc.Dirty())
                c.Dot({tab.x + tab.w - 16, 72}, 4, Orange);
            else
                Tool(c, {tab.x + tab.w - 28, 60, 25, 24}, Action::CloseLevel, Icon::Close, "Close " + name, key,
                    false, !Playing());
        }
        Tool(c, {width - 41, 58, 32, 29}, Action::NewLevel, Icon::Plus, "New level    Ctrl+N", 0, false, !Playing());
    }

    void Workspace::DrawLevels(Canvas& c, int top, int w, int h)
    {
        const auto button = [&](int x, int y, int length, Action action, const std::string& label,
                                const std::string& hint, bool enabled = true, Color color = Text) {
            const Rect r{x, y, length, 28};
            Pill(c, r, label, r.Has(cursor) && enabled ? Edge : Tile, enabled && !Playing() ? color : Dim);
            if (enabled && !Playing())
                Zone(r, action, hint);
        };
        if (!levels.pending.empty())
        {
            const auto mid = top + h / 2;
            c.Text({12, mid - 65, w - 24, 32}, "Save changes to " + levels.active + " before opening " + levels.pending + "?",
                Text, 16, true, Align::Center);
            c.Text({12, mid - 31, w - 24, 24}, "Keep open preserves this tab and its undo history.",
                Subtle, 13, false, Align::Center);
            button(w / 2 - 206, mid + 15, 151, Action::SaveSwitch, "Save and switch", "Save changes and continue", true, Mint);
            button(w / 2 - 46, mid + 15, 134, Action::KeepSwitch, "Keep open", "Keep this document in memory");
            button(w / 2 + 97, mid + 15, 109, Action::CancelSwitch, "Cancel", "Stay on this level    Esc");
            return;
        }

        const bool valid = !savedError;
        const int split = w - std::clamp(w / 3, 315, 408);
        if (typing && typing->action >= Action::NewLevel && typing->action <= Action::SaveLevelAs)
        {
            const auto label = typing->action == Action::NewLevel ? "New level" :
                typing->action == Action::CopyLevel ? "Duplicate as" : "Save as";
            c.Text({13, top, 102, 28}, label, Mint, 13, true);
            InputBox(c, {116, top, w - 345, 28}, typing->action, {});
            c.Text({w - 217, top, 202, 28}, "Enter to save    /    Esc to cancel", Subtle, 12);
        }
        else
        {
            button(12, top, 94, Action::NewLevel, "+ New level", "Create a blank level    Ctrl+N", true, Mint);
            button(112, top, 90, Action::SaveLevelAs, "Save As", "Save under a new name    Ctrl+Shift+S", valid);
            button(208, top, 92, Action::CopyLevel, "Duplicate", "Save a separate copy and keep editing this level", valid);
            button(306, top, 116, Action::ImportLevel, "Import scene", "Copy a saved .acescene into this project");
            button(428, top, 82, Action::SaveAll, "Save all", "Save changes in all open levels", valid);
            if (hasRecovery)
                button(516, top, 92, Action::Recover, "Recover", "Restore the autosave as an undoable edit", valid, Orange);
            if (project.standalone)
                button(w - 146, top, 132, Action::LaunchStartup, "Launch startup", "Run the saved startup map in the game", valid);
        }
        const int y = top + 44, body = h - 44;
        Rule(c, 0, y - 7, w);
        Separator(c, split, y - 7, body + 9);
        c.Text({14, y, split - 28, 22}, "LEVELS     /     " + project.name, Dim, 11, true);
        const int rows = std::max(1, (body - 25) / 30), count = int(levels.names.size());
        levels.scroll = std::clamp(levels.scroll, 0, std::max(0, count - rows));
        for (int i = 0; i < rows && i + levels.scroll < count; ++i)
        {
            const auto key = std::size_t(i + levels.scroll);
            const auto& name = levels.names[key];
            const bool active = name == levels.active;
            const bool dirty = active ? document->Dirty() :
                levels.inactive.contains(name) && levels.inactive.at(name).doc->Dirty();
            const Rect row{9, y + 25 + i * 30, split - 18, 28};
            if (active || row.Has(cursor))
                c.Fill(row, active ? Active : Tile, 4);
            c.Mark(Icon::Folder, {14, row.y, 26, 28}, active ? Mint : Dim);
            c.Text({46, row.y, split - 203, 28}, name, active ? Mint : Text, 13, true);
            if (dirty)
                c.Text({split - 153, row.y, 68, 28}, "Unsaved", Orange, 12);
            if (name == levels.startup)
                c.Text({split - 85, row.y, 63, 28}, "Startup", Mint, 12, true, Align::Right);
            if (!Playing())
                Zone(row, Action::OpenLevel, name == project.level ? "Original project level" : "Content/Levels/" + name + ".acescene", key);
        }
        Scrollbar(c, {0, y + 25, split, body - 25}, levels.scroll, rows, count);

        const int x = split + 13, span = w - x - 13;
        c.Text({x, y, span, 22}, "WORLD SETTINGS     /     " + levels.active, Dim, 11, true);
        c.Text({x, y + 27, 128, 28}, "Sun intensity", Subtle, 12);
        InputBox(c, {x + 118, y + 27, span - 118, 28}, Action::WorldSun, Decimal(document->Map().settings.intensity));
        c.Text({x, y + 60, 128, 28}, "Sun direction", Subtle, 12);
        button(x + 118, y + 60, 44, Action::RotateSun, "-45", "Rotate sun by -45 degrees", valid);
        const Rect turn{x + 166, y + 60, 44, 28};
        Pill(c, turn, "+45");
        if (valid && !Playing())
            Zone(turn, Action::RotateSun, "Rotate sun by 45 degrees", 1);
        button(x + 214, y + 60, span - 214, Action::ResetWorld, "Reset", "Reset world lighting", valid);
        button(x, y + 95, span, Action::StartupLevel, levels.active == levels.startup ? "Startup level" : "Set as startup",
            "Use this saved map on startup", valid && !document->Dirty() && levels.active != levels.startup, Mint);
        if (body >= 159)
            c.Text({x, y + 131, span, 24}, "Startup    " + levels.startup, Subtle, 12);
    }
}
