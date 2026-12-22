#include "Workspace.h"
#include "PanelStyle.h"

namespace Ace::Edit
{
    using namespace Style;
    namespace
    {
        std::string Triple(Scene::Vec3 p)
        {
            return Decimal(p.x, 3) + "    " + Decimal(p.y, 3) + "    " + Decimal(p.z, 3);
        }

        void Property(Canvas& c, int x, int y, int w, const std::string& label, const std::string& value)
        {
            c.Text({x, y, 106, 24}, label, Subtle, 12);
            c.Text({x + 106, y, w - 106, 24}, value, Text, 12, true, Align::Right);
        }

        std::string Size(std::size_t bytes)
        {
            if (bytes >= 1048576)
                return Decimal(double(bytes) / 1048576) + " MiB";
            if (bytes >= 1024)
                return Decimal(double(bytes) / 1024) + " KiB";
            return std::to_string(bytes) + " B";
        }

        std::string Pixels(const Assets::Texture& t)
        {
            return std::to_string(t.width) + " x " + std::to_string(t.height) + " px";
        }
    }

    void Workspace::AssetButton(Canvas& c, Rect rect, Action action, Id value, const std::string& label,
                                const std::string& hint, bool active, bool enabled)
    {
        Pill(c, rect, label, active && enabled ? Active : enabled && rect.Has(cursor) ? Edge : Tile,
            !enabled ? Dim : active ? Mint : Text);
        if (enabled)
            Zone(rect, action, hint, value);
    }

    void Workspace::DrawAsset(Canvas& c)
    {
        auto& view = assetView;
        const auto mesh = view.Mesh();
        const int rightEdge = width - 350;
        c.Fill({0, 0, width + 2, height + 2}, Paper);
        c.Fill({0, 0, width, 59}, Top);
        AssetButton(c, {16, 14, 88, 30}, Action::ShowAssets, 0, "< Assets", "Back to the Content Browser    Esc");
        Separator(c, 121, 15, 28);
        DrawAssetTabs(c);
        Rule(c, 0, 59, width);
        Separator(c, rightEdge, 60, height - 90);
        const Rect panel{rightEdge + 17, 74, 316, height - 116};
        view.viewport = {14, 114, rightEdge - 28, height - 204};
        const auto area = view.viewport;
        const auto tab = [&](int x, int w, Id mode, const char* label) {
            AssetButton(c, {x, 73, w, 28}, Action::AssetMode, mode, label, label, view.mode == int(mode));
        };
        if (mesh)
        {
            tab(14, 50, 0, "Lit");
            tab(69, 58, 1, "Unlit");
            tab(132, 86, 2, "Wireframe");
            tab(223, 76, 3, "Normals");
            if (view.page == AssetView::Page::Materials)
                tab(304, 55, 4, "UV 0");
            AssetButton(c, {rightEdge - 262, 73, 82, 28}, Action::AssetBounds, 0, "Bounds",
                "Show each part's bounding box", view.boxes, !view.UV());
            AssetButton(c, {rightEdge - 175, 73, 74, 28}, Action::AssetPivot, 0, "Pivot",
                "Show the local XYZ origin", view.pivot, !view.UV());
            AssetButton(c, {rightEdge - 96, 73, 82, 28}, Action::AssetFront, 0, "Front",
                "Look straight down the negative Z axis", false, !view.UV());
            if (view.UV())
            {
                const auto found = browser.images.find(view.Selected().texture);
                view.RenderUV(found == browser.images.end() ? nullptr : &found->second);
            }
            else
                view.RenderMesh(renderer, gallery, target);
            if (view.page == AssetView::Page::Materials)
                DrawMeshSettings(c, panel);
            else
                DrawComparison(c, panel);
        }
        else
        {
            tab(14, 70, 0, "RGBA");
            tab(89, 58, 1, "RGB");
            tab(152, 40, 2, "R");
            tab(197, 40, 3, "G");
            tab(242, 40, 4, "B");
            tab(287, 40, 5, "A");
            c.Text({rightEdge - 275, 73, 261, 28}, Pixels(view.Level()) + "     /     Mip " + std::to_string(view.mip),
                Subtle, 12, true, Align::Right);
            view.RenderTexture();
            view.Probe(cursor);
            DrawTextureSettings(c, panel);
        }
        c.Picture(area, view.image);
        c.Stroke(area, Edge);
        if (!view.UV())
            Zone(area, Action::AssetViewport, mesh ? "Drag to orbit    Wheel to zoom" : "Drag to pan    Wheel to zoom");
        if (mesh && view.pivot && !view.UV())
        {
            if (const auto p = view.camera.Project({}); p && p->x >= 4 && p->y >= 4 &&
                p->x < float(area.w - 4) && p->y < float(area.h - 4))
            {
                const Point point{area.x + int(p->x), area.y + int(p->y)};
                c.Dot(point, 5, Deep);
                c.Dot(point, 3, Orange);
            }
        }
        const int base = height - 78;
        if (view.UV())
            c.Text({16, base, area.w, 30}, "UV 0    /    " + view.slots.at(view.slot).first
                + "    /    The square shows the 0 to 1 range", Subtle, 12);
        else
        {
            AssetButton(c, {14, base, 34, 28}, Action::AssetZoom, 0, "-", "Zoom out");
            AssetButton(c, {54, base, 34, 28}, Action::AssetZoom, 1, "+", "Zoom in");
            AssetButton(c, {94, base, 88, 28}, Action::AssetFrame, 0, "Fit    F", "Reset this preview camera");
            const auto hint = mesh ? Lens(view.camera) + "    /    Drag to orbit" :
                Decimal(view.zoom, 2) + "x fit    /    Drag to pan";
            c.Text({198, base, area.w - 205, 28}, hint + "    /    Wheel to zoom", Subtle, 12);
        }
        c.Fill({0, height - 33, width, 33}, Top);
        const auto hover = Hit(cursor);
        const auto message = Clock::now() < noticeUntil ? notice : !hover.hint.empty() ? hover.hint
            : mesh ? "Inspect local geometry and material slots" : "These comparisons leave the cooked texture unchanged";
        c.Text({16, height - 33, width - 190, 33}, message, Subtle, 12);
        c.Text({width - 167, height - 33, 150, 33}, "Esc    Back to Assets", Mint, 12, true, Align::Right);
    }

    void Workspace::DrawMeshSettings(Canvas& c, Rect panel)
    {
        auto& view = assetView;
        const auto& library = browser.library;
        const auto& entry = library.At(view.id);
        const auto& material = view.Selected();
        const int x = panel.x, y = panel.y, w = panel.w;
        c.Text({x, y, w, 24}, "GEOMETRY", Mint, 12, true);
        Property(c, x, y + 28, w, "XYZ size (m)", Triple(view.bounds.high - view.bounds.low));
        Property(c, x, y + 52, w, "Pivot to min (m)", Triple(view.bounds.low));
        Property(c, x, y + 76, w, "Vertices", std::to_string(view.vertices));
        Property(c, x, y + 100, w, "Triangles", std::to_string(view.triangles));
        Property(c, x, y + 124, w, "Parts", std::to_string(view.model.parts.size()));
        AssetButton(c, {x, y + 151, 152, 32}, Action::AssetCompare, 1, "LODs     " + std::to_string(entry.lods.size() + 1),
            "Compare authored detail levels in the same camera");
        AssetButton(c, {x + 160, y + 151, w - 160, 32}, Action::AssetCompare, 2,
            entry.proxy ? "View collision proxy" : "+ Collision proxy", "Overlay a separate collision mesh");
        Rule(c, x, y + 209, w);
        const auto count = view.slots.size();
        c.Text({x, y + 219, w - 85, 24}, "MATERIAL SLOT     " + std::to_string(view.slot + 1)
            + " / " + std::to_string(count), Mint, 12, true);
        AssetButton(c, {x + w - 74, y + 218, 34, 26}, Action::AssetSlot, (view.slot + count - 1) % count,
            "<", "Previous material slot", false, count > 1);
        AssetButton(c, {x + w - 34, y + 218, 34, 26}, Action::AssetSlot, (view.slot + 1) % count,
            ">", "Next material slot", false, count > 1);
        c.Text({x, y + 251, w - 90, 27}, view.slots.at(view.slot).first, Text, 15, true);
        AssetButton(c, {x + w - 82, y + 251, 82, 27}, Action::AssetIsolate, 0,
            "Isolate", "Show only the selected surface", view.isolate, count > 1 && !view.UV());
        const Rect link{x, y + 281, w, 26};
        if (material.texture)
        {
            const auto& path = library.At(material.texture).path;
            if (link.Has(cursor))
                c.Fill(link, Edge, 4);
            c.Mark(Icon::Link, {x, link.y, 24, 26}, Orange);
            c.Text({x + 28, link.y, w - 28, 26}, path, Orange, 13);
            Zone(link, Action::SelectAssetTab, "Inspect texture   " + path, material.texture);
        }
        else
            c.Text(link, "No texture", Dim, 13);
        view.choices = {};
        if (!entry.path.ends_with(".obj"))
        {
            Property(c, x, y + 312, w, "Alpha cutoff", material.cutoff ? std::to_string(material.cutoff) : "Opaque");
            c.Text({x, y + 353, w, 24}, "glTF supplies the surface and image links.", Subtle, 12);
            c.Text({x, y + 377, w, 24}, "Reimport the linked texture to edit its pixels.", Subtle, 12);
            return;
        }
        AssetButton(c, {x, y + 314, 179, 28}, Action::AssetMask, 0,
            material.cutoff ? "Mask on    /    128" : "Mask off    /    Opaque",
            "Toggle a 50 percent alpha cutoff and save this slot", material.cutoff != 0, material.texture != 0);
        AssetButton(c, {x + 186, y + 314, w - 186, 28}, Action::AssetBind, 0, "Clear texture",
            "Save the slot with a plain white surface", false, material.texture != 0);
        Rule(c, x, y + 356, w);
        c.Text({x, y + 366, w, 22}, "Select a texture to apply and save", Subtle, 12, true);
        InputBox(c, {x, y + 395, w, 28}, Action::AssetQuery, view.filter.empty() ? "Filter project textures" : view.filter, 0, true);
        view.choices = {x, y + 433, w, panel.h - 433};
        const auto matches = library.Find("", "type:texture " + view.filter);
        const int shown = std::max(1, view.choices.h / 45);
        view.scroll = std::clamp(view.scroll, 0, std::max(0, int(matches.size()) - shown));
        if (matches.empty())
            c.Text({x, view.choices.y, w, 30}, view.filter.empty() ? "Import a PNG or TGA in Assets first." :
                "No matching textures", Dim, 12);
        for (int i = 0; i < shown && i + view.scroll < int(matches.size()); ++i)
        {
            const auto id = matches.at(std::size_t(i + view.scroll));
            const Rect row{x, view.choices.y + i * 45, w - 10, 41};
            const auto active = id == material.texture;
            c.Fill(row, active ? Active : row.Has(cursor) ? Edge : Tile, 5);
            c.Picture({x + 4, row.y + 4, 33, 33}, browser.images.at(id));
            c.Text({x + 47, row.y, w - 89, 41}, library.At(id).path, active ? Mint : Text, 12, active);
            if (active)
                c.Mark(Icon::Check, {row.x + row.w - 30, row.y + 7, 24, 25}, Mint);
            else
                Zone(row, Action::AssetBind, "Assign " + library.At(id).path + " and save the mesh", id);
        }
        Scrollbar(c, view.choices, view.scroll, shown, int(matches.size()));
    }

    void Workspace::DrawTextureSettings(Canvas& c, Rect panel)
    {
        const auto& view = assetView;
        const int x = panel.x, y = panel.y, w = panel.w;
        c.Text({x, y, w, 24}, "COOKED TEXTURE", Orange, 12, true);
        Property(c, x, y + 28, w, "Dimensions", Pixels(view.texture));
        Property(c, x, y + 52, w, "Format", "RGBA8    /    Straight alpha");
        Property(c, x, y + 76, w, "Color data", "sRGB    /    Linear alpha");
        Property(c, x, y + 100, w, "Sampling", "Bilinear    /    Repeat");
        Property(c, x, y + 124, w, "Full level", Size(view.texture.pixels.size() * 4));
        Rule(c, x, y + 162, w);
        c.Text({x, y + 174, w, 24}, "PREVIEW ONLY", Mint, 12, true);
        c.Text({x, y + 201, w, 22}, "Only the original level ships with the mesh.", Subtle, 12);
        const int row = y + 236, col = (w - 8) / 2;
        AssetButton(c, {x, row, 36, 28}, Action::AssetMip, Id(std::max(0, view.mip - 1)), "-",
            "Preview a larger mip level", false, view.mip > 0);
        c.Text({x + 38, row, w - 76, 28}, "Mip " + std::to_string(view.mip) + " / " + std::to_string(view.maxMip)
            + "     " + Pixels(view.Level()), Text, 12, true, Align::Center);
        AssetButton(c, {x + w - 36, row, 36, 28}, Action::AssetMip, Id(view.mip + 1), "+",
            "Preview a smaller mip level", false, view.mip < view.maxMip);
        AssetButton(c, {x, row + 41, col, 30}, Action::AssetSampling, 0, view.nearest ? "Nearest" : "Bilinear",
            "Switch between nearest texel and bilinear sampling", view.nearest);
        AssetButton(c, {x + col + 8, row + 41, col, 30}, Action::AssetLinear, 0, view.linear ? "Linear values" : "sRGB values",
            "Compare encoded sRGB bytes with linear channel values", view.linear);
        AssetButton(c, {x, row + 79, col, 30}, Action::AssetCompress, 0, view.compress ? "BC1 preview" : "Uncompressed",
            "Compare with a BC1 block palette and one-bit alpha", view.compress);
        c.Text({x + col + 8, row + 79, col, 30}, Size(view.storedBytes), Text, 13, true, Align::Right);
        Rule(c, x, row + 125, w);
        c.Text({x, row + 139, w, 25}, "TEXEL", Orange, 12, true);
        if (view.texel.x < 0)
            c.Text({x, row + 171, w, 24}, "Move over the image to sample RGBA.", Subtle, 12);
        else
        {
            c.Fill({x, row + 175, 47, 47}, view.sample & 0xffffff, 5);
            c.Text({x + 61, row + 171, w - 61, 24}, "X " + std::to_string(view.texel.x) + "    Y "
                + std::to_string(view.texel.y), Subtle, 12);
            const auto channel = [&](unsigned bit) { return std::to_string((view.sample >> bit) & 255); };
            c.Text({x + 61, row + 197, w - 61, 24}, "R " + channel(16) + "   G " + channel(8) +
                "   B " + channel(0) + "   A " + channel(24), Text, 13, true);
        }
    }
}
