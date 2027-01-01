#include "Workspace.h"
#include "PanelStyle.h"

#include <AssetEditor/Types.h>

namespace Ace::Edit
{
    using namespace Style;

    void Workspace::DrawMaterialInspector(Canvas& c, Rect panel)
    {
        const auto& ui = surfaceEditor;
        const auto& doc = *ui.doc;
        const int x = panel.x, y = panel.y, w = panel.w;
        const auto* master = doc.Master();
        c.Text({x, y, w, 25}, "DETAILS", Mint, 12, true);
        if (!master)
        {
            c.Text({x, y + 35, w, 30}, "No graph assigned", Text, 15, true);
            c.Text({x, y + 68, w, 24}, "Start from the imported surface", Subtle, 12);
            c.Text({x, y + 90, w, 24}, "or reuse a master on this mesh.", Subtle, 12);
            return;
        }
        const auto& binding = *doc.Binding();
        const auto id = ui.node;
        if (id == Materials::Surface)
        {
            c.Text({x, y + 33, w, 28}, "Surface output", Text, 17, true);
            c.Text({x, y + 64, w, 24}, "Select a node to edit its value.", Subtle, 12);
            const auto& surfaceValue = doc.Preview().at(doc.Slot());
            const auto& finish = surfaceValue.finish;
            const auto row = [&](int i, const std::string& name, const std::string& value) {
                c.Text({x, y + 108 + i * 27, w / 2, 26}, name, Subtle, 12);
                c.Text({x + w / 2, y + 108 + i * 27, w / 2, 26}, value, Text, 13, true, Align::Right);
            };
            row(0, "Base tint", Materials::Format(surfaceValue.color));
            c.Fill({x + w / 2, y + 113, 16, 16}, surfaceValue.color, 3);
            row(1, "Roughness", Decimal(double(finish.roughness) / 255));
            row(2, "Metallic", Decimal(double(finish.metallic) / 255));
            row(3, "Emission", Materials::Format(finish.emission));
            row(4, "Opacity", Decimal(double(finish.opacity) / 255));
            c.Text({x, y + 254, w, 24}, std::to_string(binding.overrides.size()) + " slot overrides", Orange, 12, true);
        }
        else
        {
            const auto& node = master->nodes.at(id);
            c.Text({x, y + 34, w - 78, 28}, Materials::Source::Name(node.op), Text, 17, true);
            AssetButton(c, {x + w - 72, y + 33, 72, 27}, Action::MatDelete, 0,
                "Remove", "Delete this node and its connections");
            if (const auto count = Materials::Source::Inputs(node.op))
            {
                c.Text({x, y + 80, w, 24}, std::to_string(count) + (count > 1 ? " inputs" : " input"), Subtle, 13);
                c.Text({x, y + 110, w, 24}, doc.Type({id, 0, true}) + " output", Text, 13, true);
                c.Text({x, y + 165, w, 24}, "Drag between pins to connect.", Subtle, 12);
                c.Text({x, y + 188, w, 24}, "Click a pin to disconnect.", Subtle, 12);
            }
            else
            {
                const auto field = [&](int at, Action action, const Materials::Value& value) {
                    const auto* color = std::get_if<std::uint32_t>(&value);
                    if (color)
                    {
                        c.Fill({x, at, 29, 29}, *color, 4);
                        c.Stroke({x, at, 29, 29}, Edge, 4);
                    }
                    const int pad = color ? 36 : 0;
                    InputBox(c, {x + pad, at, w - pad, 29}, action, Materials::Format(value), id);
                };
                c.Text({x, y + 70, w, 23}, "Parameter name", Subtle, 12, true);
                InputBox(c, {x, y + 95, w, 29}, Action::MatParameter,
                    node.parameter.empty() ? "Private constant" : node.parameter, id);
                c.Text({x, y + 131, w, 23}, "Master value    /    shared", Subtle, 12, true);
                field(y + 156, Action::MatValue, node.value);
                Rule(c, x, y + 199, w);
                if (node.parameter.empty())
                {
                    c.Text({x, y + 216, w, 24}, "Name this parameter to allow", Subtle, 12);
                    c.Text({x, y + 239, w, 24}, "independent slot overrides.", Subtle, 12);
                }
                else
                {
                    const bool changed = binding.overrides.contains(id);
                    c.Text({x, y + 210, w - 63, 24}, doc.Slot() + " override", changed ? Orange : Subtle, 12, true);
                    AssetButton(c, {x + w - 57, y + 208, 57, 25}, Action::MatReset, id,
                        "Reset", "Use the shared master value again", false, changed);
                    field(y + 242, Action::MatOverride, changed ? binding.overrides.at(id) : node.value);
                    c.Text({x, y + 277, w, 23}, changed ? "Only this slot uses this value" : "Inherits the master value",
                        changed ? Orange : Dim, 11);
                }
            }
        }
        Rule(c, x, y + 309, w);
        c.Text({x, y + 320, w, 22}, "ADD NODE", Mint, 12, true);
        const int cell = (w - 6) / 2;
        int i = 0;
        for (const auto op : Materials::Source::Operations)
        {
            AssetButton(c, {x + i % 2 * (cell + 6), y + 351 + (i / 2) * 34, cell, 28},
                Action::MatAdd, Id(op), std::string("+ ") + Materials::Source::Name(op), "Add a node at the center of the canvas",
                false, master->nodes.size() < Materials::Source::MaxNodes);
            ++i;
        }
    }

    void Workspace::DrawMaterial(Canvas& c)
    {
        auto& ui = surfaceEditor;
        const auto& doc = *ui.doc;
        const auto* master = doc.Master();
        auto& view = assetView;
        const auto& entry = browser.library.At(view.id);
        const int split = std::clamp(width / 5, 216, 282);
        const int details = std::clamp(width / 5, 222, 264);
        const int end = width - details;
        const int span = end - split;
        const int x = 14, w = split - 2 * x;
        const int bottom = height - 33;
        c.Fill({0, 0, width + 2, height + 2}, Paper);
        c.Fill({0, 0, width, 59}, Top);
        Rule(c, 0, 59, width);
        Separator(c, split - 1, 60, bottom - 60);
        Separator(c, end, 60, bottom - 60);
        view.viewport = {x, 106, w, std::clamp(height - 508, 109, 238)};
        c.Fill(view.viewport, Deep, 4);
        const bool rendered = RenderMaterial();
        if (rendered || ui.lastPreview.width)
            c.Picture(view.viewport, rendered ? view.image : ui.lastPreview);
        c.Stroke(view.viewport, Edge, 4);
        Zone(view.viewport, Action::AssetViewport, "Drag to orbit    Wheel to zoom");
        const bool valid = rendered && doc.Valid();
        c.Text({x, 70, w, 25}, valid ? "MESH PREVIEW" : "LAST VALID PREVIEW", valid ? Mint : Orange, 12, true);
        const int base = view.viewport.y + view.viewport.h + 9;
        const auto count = view.slots.size();
        AssetButton(c, {x, base, 54, 27}, Action::AssetFrame, 0, "Fit", "Reset the mesh camera");
        AssetButton(c, {x + 60, base, w - 60, 27}, Action::MatIsolate, 0, "Isolate slot",
            "Preview only the chosen slot", view.isolate, count > 1);
        Rule(c, x, base + 41, w);
        c.Text({x, base + 52, w, 24}, "SLOT    " + std::to_string(view.slot + 1) + " / " + std::to_string(count), Mint, 12, true);
        c.Text({x, base + 79, w - 75, 29}, doc.Slot(), Text, 16, true);
        AssetButton(c, {x + w - 66, base + 79, 30, 28}, Action::MatSlot, (view.slot + count - 1) % count,
            "<", "Previous slot", false, count > 1);
        AssetButton(c, {x + w - 30, base + 79, 30, 28}, Action::MatSlot, (view.slot + 1) % count,
            ">", "Next slot", false, count > 1);
        const bool creating = Editing(Action::MatNew);
        c.Text({x, base + 122, w, 23}, creating ? "NEW GRAPH    /    ENTER TO ADD" : "MASTER GRAPH", Mint, 12, true);
        if (creating || master)
            InputBox(c, {x, base + 151, w, 29}, creating ? Action::MatNew : Action::MatRename,
                creating ? "" : doc.Binding()->graph);
        else
            c.Text({x, base + 151, w, 29}, "From source", Subtle, 14, true);
        AssetButton(c, {x, base + 187, w, 29}, Action::MatMenu, 0,
            "Assign or create...", "Choose a shared graph, create a new one or restore the original surface");
        if (master)
        {
            Rule(c, x, base + 231, w);
            c.Text({x, base + 240, w, 24}, "SHADING", Mint, 12, true);
            constexpr std::array modes{Assets::Shading::Opaque, Assets::Shading::Masked, Assets::Shading::Translucent};
            const int cell = (w - 5) / 2;
            for (int i = 0; i < 3; ++i)
            {
                const auto mode = modes.at(i);
                AssetButton(c, {x + (i % 2) * (cell + 5), base + 271 + (i / 2) * 34, i == 2 ? w : cell, 28},
                    Action::MatShading, Id(mode), Materials::ShadingName(mode),
                    "Change how all instances of this graph handle alpha", master->shading == mode);
            }
            if (master->shading == Assets::Shading::Masked)
            {
                c.Text({x, base + 343, w - 80, 27}, "Cutoff   1 - 255", Subtle, 12);
                InputBox(c, {x + w - 74, base + 342, 74, 28}, Action::MatCutoff, std::to_string(master->cutoff));
            }
        }
        c.Text({split + 16, 69, span - 168, 29}, master ? doc.Binding()->graph : "Material graph", Text, 16, true);
        ui.area = {split, 108, span, bottom - 145};
        DrawMaterialGraph(c);
        if (master)
        {
            c.Text({end - 149, 70, 57, 28}, std::to_string(int(std::lround(100 * ui.view.zoom))) + "%",
                Subtle, 12, true, Align::Right);
            AssetButton(c, {end - 79, 70, 65, 28}, Action::MatFrame, 0, "Fit   F", "Frame the graph");
        }
        DrawMaterialInspector(c, {end + 15, 70, details - 30, bottom - 85});
        c.Fill({split, bottom - 37, span, 37}, valid ? Top : 0x3e242c);
        const auto statusLine = !rendered ? ui.renderError : !doc.Valid() ? doc.ErrorGraph() + "   /   " + doc.Error() :
            master ? std::to_string(master->nodes.size()) + " nodes    /    " + Materials::ShadingName(master->shading) +
            "    /    " + std::to_string(doc.Draft().slots.size()) + " assigned slots on this mesh" : "Showing the imported material";
        c.Mark(valid ? Icon::Check : Icon::Close, {split + 10, bottom - 32, 24, 27}, valid ? Mint : Red);
        c.Text({split + 40, bottom - 37, span - 54, 37}, statusLine, valid ? Subtle : Red, 12, true);
        if (ui.closing)
        {
            buttons.clear();
            c.Text({20, 10, width - 398, 38}, "Save material changes before returning to the mesh?", Text, 15, true);
            AssetButton(c, {width - 348, 14, 122, 30}, Action::MatSaveBack, 0, "Save and close", "Save changes", true, valid);
            AssetButton(c, {width - 217, 14, 99, 30}, Action::MatDiscard, 0, "Discard", "Drop unsaved edits");
            AssetButton(c, {width - 109, 14, 93, 30}, Action::MatCancel, 0, "Cancel", "Return to editing");
        }
        else
        {
            AssetButton(c, {15, 14, 89, 30}, Action::MatBack, 0, "< Mesh", "Back to the mesh inspector    Esc");
            c.Text({123, 13, 106, 32}, "MATERIAL", Mint, 12, true);
            c.Text({221, 12, width - 524, 34}, AssetsUI::DisplayPath(entry.path) + (doc.Dirty() ? "   *" : ""), Text, 17, true);
            AssetButton(c, {width - 285, 14, 64, 30}, Action::MatUndo, 0, "Undo", "Undo one material edit", false, doc.CanUndo());
            AssetButton(c, {width - 214, 14, 64, 30}, Action::MatRedo, 0, "Redo", "Redo one material edit", false, doc.CanRedo());
            AssetButton(c, {width - 139, 14, 124, 30}, Action::MatSave, 0,
                "Save material", "Save all graphs and slot overrides to this mesh    Ctrl+S", true, valid && doc.Dirty());
        }
        c.Fill({0, bottom, width, 33}, Top);
        const auto hover = Hit(cursor);
        const auto hint = Clock::now() < noticeUntil ? notice : !hover.hint.empty() ? hover.hint :
            valid ? "Drag between pins to connect    Click a pin to disconnect    Right-click to add a node" : statusLine;
        c.Text({16, bottom, width - 175, 33}, hint, Subtle, 12);
        c.Text({width - 148, bottom, 132, 33}, doc.Dirty() ? "Unsaved changes" : "Saved", doc.Dirty() ? Orange : Mint, 12, true, Align::Right);
    }
}
