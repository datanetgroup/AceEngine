#include "Workspace.h"
#include "PanelStyle.h"
#include "GraphStyle.h"

namespace Ace::Edit
{
    namespace Style
    {
        thread_local Colors editorPalette = Themes.front();
        thread_local const Color &Paper = editorPalette.paper, &Top = editorPalette.top, &Deep = editorPalette.deep,
            &Tile = editorPalette.tile, &Edge = editorPalette.edge, &Text = editorPalette.text, &Subtle = editorPalette.subtle,
            &Dim = editorPalette.dim, &Mint = editorPalette.accent, &Active = editorPalette.active,
            &Orange = editorPalette.orange, &Red = editorPalette.red;
    }

    namespace Ink
    {
        thread_local const Color &Panel = Style::Paper, &Amber = Style::Orange;
    }

    using namespace Style;

    void Workspace::DrawPreferences(Canvas& c, int top, int w, int h)
    {
        constexpr std::array names{"Workspace", "Personal", "Shortcuts"};
        for (std::size_t i = 0; i < names.size(); ++i)
        {
            const Rect tab{13 + int(i) * 112, top, 106, 28};
            const bool active = preferencePage == i;
            Pill(c, tab, names[i], active ? Active : tab.Has(cursor) ? Edge : Tile, active ? Mint : Text);
            Zone(tab, Action::PreferenceTab, names[i], i);
        }
        const auto message = shortcutCapture ? "Press Ctrl and a key    /    Esc to cancel" : preferenceStatus;
        c.Text({357, top, w - 372, 28}, message, conflict ? Red : Mint, 12, true);
        top += 41;
        h -= 41;
        Rule(c, 0, top - 7, w);
        if (!preferencePage)
        {
            DrawLayouts(c, top, w);
            return;
        }

        if (preferencePage == 1)
        {
            const int span = std::min((w - 44) / 2, 490);
            const auto setting = [&](int col, int row, Action action, const std::string& label,
                                     const std::string& value, bool field = false) {
                const int a = 14 + (span + 16) * col, y = top + row * 37;
                const int mid = a + span / 2;
                const Rect control{mid, y, span / 2 - 36, 29};
                c.Text({a, y, span / 2 - 5, 29}, label, Subtle, 13, true);
                if (field)
                    InputBox(c, control, action, value);
                else
                {
                    Pill(c, control, value, control.Has(cursor) ? Edge : Tile, Mint);
                    Zone(control, action, "Change " + label);
                }
                Tool(c, {a + span - 32, y, 29, 29}, action, Icon::Reset, "Reset " + label, 1);
            };
            setting(0, 0, Action::Theme, "Theme", Themes.at(preferences.theme).name);
            setting(0, 1, Action::RecoveryTime, "Autosave delay (s)", std::to_string(preferences.interval), true);
            setting(0, 2, Action::AutoSave, "Recovery copies", layout.autosave ? "On" : "Off");
            setting(1, 0, Action::OrbitSpeed, "Look sensitivity", Decimal(preferences.orbit), true);
            setting(1, 1, Action::InvertOrbit, "Vertical look", preferences.invertY ? "Inverted" : "Normal");
            setting(1, 2, Action::ReverseZoom, "Wheel zoom", preferences.reverseZoom ? "Reversed" : "Normal");
            if (h >= 149)
                c.Text({14, top + 117, w - 28, 26}, "Personal settings apply across projects. Layouts and world settings stay with each project.",
                    Dim, 12);
            return;
        }

        const int rows = std::max(1, h / 34);
        const int length = std::min(425, (w - 45) / 2);
        const int total = (int(preferences.keys.size()) + 1) / 2;
        shortcutScroll = std::clamp(shortcutScroll, 0, std::max(0, total - rows));
        for (int i = 0; i < rows * 2; ++i)
        {
            const auto index = std::size_t(2 * shortcutScroll + i);
            if (index >= preferences.keys.size())
                break;
            const auto& shortcut = preferences.keys[index];
            const int x = 14 + (i % 2) * (length + 16), y = top + i / 2 * 34;
            const auto active = shortcutCapture == index;
            const Rect key{x + length - 190, y, 156, 28};
            c.Text({x, y, length - 194, 28}, shortcut.label, Text, 12, true);
            Pill(c, key, active ? "Press keys..." : Shortcut::Describe(shortcut.binding),
                active ? Active : key.Has(cursor) ? Edge : Tile, active || shortcut.original != shortcut.binding ? Mint : Subtle);
            Zone(key, Action::BindShortcut, "Rebind " + shortcut.label + "    Ctrl with letter, digit or Space", index);
            Tool(c, {x + length - 30, y, 29, 28}, Action::ResetShortcut, Icon::Reset,
                "Restore " + Shortcut::Describe(shortcut.original), index, false, shortcut.original != shortcut.binding);
        }
        Scrollbar(c, {0, top, w, h}, shortcutScroll, rows, total);
    }
}
