#include "Workspace.h"
#include "PanelStyle.h"

namespace Ace::Edit
{
    using namespace Style;
    namespace
    {
        Action Request(AssetsUI::Preview request)
        {
            using AssetsUI::Preview;
            switch (request)
            {
            case Preview::Mip: return Action::AssetMip;
            case Preview::Sampling: return Action::AssetSampling;
            case Preview::ColorSpace: return Action::AssetLinear;
            case Preview::Compression: return Action::AssetCompress;
            case Preview::SelectSlot: return Action::AssetSlot;
            case Preview::Isolate: return Action::AssetIsolate;
            case Preview::Frame: return Action::AssetFrame;
            }
            return Action::None;
        }

        int RowHeight(const AssetsUI::Row& row)
        {
            if (std::holds_alternative<AssetsUI::Heading>(row))
                return 42;
            if (std::holds_alternative<AssetsUI::Sample>(row))
                return 56;
            if (std::holds_alternative<AssetsUI::Controls>(row))
                return 39;
            return 25;
        }

        AssetsUI::Snapshot DescribeAsset(const AssetView& view, const std::string& path)
        {
            AssetsUI::Snapshot info;
            info.subject = view.Mesh() ? AssetsUI::Subject::Mesh : AssetsUI::Subject::Texture;
            info.id = view.id;
            info.name = AssetsUI::DisplayPath(path);
            if (view.Mesh())
            {
                info.selected = view.slot;
                info.vertices = view.vertices;
                info.triangles = view.triangles;
                info.isolated = view.isolate;
                for (const auto& [name, id] : view.slots)
                {
                    const auto& surface = view.model.Surface(id);
                    info.slots.push_back({name, surface.texture, surface.color, surface.cutoff});
                }
            }
            else
            {
                info.width = view.texture.width;
                info.height = view.texture.height;
                info.previewWidth = view.Level().width;
                info.previewHeight = view.Level().height;
                info.bytes = view.storedBytes;
                info.mip = view.mip;
                info.lastMip = view.maxMip;
                info.texelX = view.texel.x;
                info.texelY = view.texel.y;
                info.pixel = view.sample;
                info.nearest = view.nearest;
                info.linear = view.linear;
                info.compressed = view.compress;
            }
            return info;
        }
    }

    bool Workspace::DrawInspectorPage(Canvas& c, Rect& panel)
    {
        auto& view = assetView;
        const auto& providers = project.inspectors;
        const bool mesh = view.Mesh();
        const auto keys = providers.Keys(mesh ? AssetsUI::Subject::Mesh : AssetsUI::Subject::Texture);
        const auto count = keys.size() + (mesh ? 1u : 0u);
        if (!count)
            return false;
        view.inspectorPage %= count;
        const auto page = view.inspectorPage;
        const bool geometry = mesh && !page;
        const auto* provider = geometry ? nullptr : &providers.At(keys.at(mesh ? page - 1 : page));
        if (count > 1)
        {
            const auto next = (page + 1) % count;
            const auto name = mesh && !next ? "Mesh" : providers.At(keys.at(mesh ? next - 1 : next)).name;
            c.Text({panel.x, panel.y, panel.w - 153, 30}, provider ? provider->name : "Mesh", Text, 14, true);
            AssetButton(c, {panel.x + panel.w - 145, panel.y, 145, 30}, Action::AssetInspector, next,
                name + "   >", "Switch inspector to " + name);
            panel.y += 40;
            panel.h -= 40;
        }
        if (!provider)
            return false;

        view.choices = {};
        view.inspectorArea = panel;
        AssetsUI::Panel rows;
        try
        {
            rows = providers.Build(provider->key, DescribeAsset(view, browser.library.At(view.id).path));
        }
        catch (const std::exception& e)
        {
            c.Text({panel.x, panel.y, panel.w, 28}, "Inspector unavailable", Red, 14, true);
            c.Text({panel.x, panel.y + 32, panel.w, 25}, e.what(), Subtle, 12);
            return true;
        }

        int total = 0;
        for (const auto& row : rows)
            total += RowHeight(row);
        view.inspectorOffset = std::clamp(view.inspectorOffset, 0, std::max(0, total - panel.h));
        const int x = panel.x, w = panel.w - 6;
        int y = panel.y - view.inspectorOffset;
        const auto start = buttons.size();
        c.Clip(panel);
        for (const auto& row : rows)
        {
            const auto advance = RowHeight(row);
            if (y + advance < panel.y || y >= panel.y + panel.h)
            {
                y += advance;
                continue;
            }
            if (const auto* heading = std::get_if<AssetsUI::Heading>(&row))
            {
                if (&row != &rows.front())
                    Rule(c, x, y + 5, w);
                c.Text({x, y + 9, w, 26}, heading->title, Mint, 14, true);
            }
            else if (const auto* property = std::get_if<AssetsUI::Property>(&row))
            {
                c.Text({x, y, 106, 24}, property->label, Subtle, 12);
                c.Text({x + 106, y, w - 106, 24}, property->value, Text, 12, true, Align::Right);
            }
            else if (const auto* note = std::get_if<AssetsUI::Note>(&row))
                c.Text({x, y, w, 24}, note->text, Subtle, 12);
            else if (const auto* sample = std::get_if<AssetsUI::Sample>(&row))
            {
                c.Fill({x, y + 4, 47, 47}, sample->color, 5);
                c.Text({x + 61, y, w - 61, 24}, sample->position, Subtle, 12);
                c.Text({x + 61, y + 26, w - 61, 24}, sample->channels, Text, 13, true);
            }
            else if (const auto* group = std::get_if<AssetsUI::Controls>(&row))
            {
                const auto n = int(group->buttons.size());
                const int step = (w + 8) / (n + int(!group->caption.empty()));
                for (int i = 0; i < n; ++i)
                {
                    const auto& button = group->buttons[std::size_t(i)];
                    AssetButton(c, {x + i * step, y + 4, step - 8, 30}, Request(button.request), button.value,
                        button.label, button.hint, button.active, button.enabled);
                }
                if (!group->caption.empty())
                    c.Text({x + n * step, y + 4, step - 8, 30}, group->caption, Text, 13, true, Align::Right);
            }
            y += advance;
        }
        c.Unclip();
        ClipZones(start, panel);
        Scrollbar(c, panel, view.inspectorOffset, panel.h, total);
        return true;
    }
}
