#include "CheckDriver.h"

#include <iostream>

namespace Ace::Edit
{
    void Workspace::ExerciseMaterials(bool reopened, bool capture)
    {
        const CheckDriver test{*this, capture};
        const auto source = root / "Engine/Content/Tests";
        test.Draw();
        if (!reopened)
            DropFiles({(source / "Medallion.obj").wstring(), (source / "Arrow.tga").wstring()});
        else
            test.Click(Action::ShowAssets);
        test.Draw();
        auto& library = browser.library;
        const auto meshes = library.Find("", "Medallion");
        test.Require(meshes.size() == 1, "import the two-slot material sample");
        const auto mesh = meshes.front();
        test.Click(Action::BrowseMesh, mesh);
        test.Tap(test.Find(Action::BrowseMesh, mesh), true);
        test.Require(assetView.id == mesh && assetView.slots.size() == 2 && assetView.slots[0].first == "Inset" &&
            assetView.slots[1].first == "Rim", "open sample mesh");
        const auto onDisk = [&] { return AssetTools::Content::Open(browser.directory).At(mesh).recipe.materials; };
        const auto verifySaved = [&] {
            const auto draft = onDisk();
            const auto& recipe = library.At(mesh).recipe;
            test.Require(draft == recipe.materials && draft.slots.size() == 2 && draft.graphs.size() == 1 &&
                draft.graphs.at("Enamel").nodes.size() == 6, "material graph or slot binding did not persist");
            const auto compiled = draft.Compile();
            test.Require(compiled.at("Inset").color == 0x209c96 && compiled.at("Rim").color == 0xe9a33d &&
                compiled.at("Inset").finish.metallic == 0 && compiled.at("Rim").finish.metallic > 150,
                "a slot override leaked to a sibling");
            auto roots = library.Uses(mesh);
            roots.insert(mesh);
            auto build = library.Build(folder / "Cache/Assets", roots);
            const auto model = std::ranges::find(build.package.models, mesh, &Assets::Model::id);
            test.Require(model != build.package.models.end(), "cook omitted the material sample");
            for (const auto& [name, id] : recipe.slots)
            {
                const auto& actual = model->Surface(id);
                const auto& expected = compiled.at(name);
                test.Require(actual.color == expected.color && actual.finish == expected.finish &&
                    actual.cutoff == expected.cutoff, "preview and cook disagreed for " + name);
            }
        };
        if (reopened)
        {
            test.Require(levels.active == "Finish study" && document->UsesMesh(mesh), "restart lost the placed mesh");
            verifySaved();
            test.Click(Action::MatOpen);
            test.Require(surfaceEditor.doc && !surfaceEditor.doc->Dirty() && !surfaceEditor.doc->CanUndo(),
                "reopen saved graph");
            test.Click(Action::MatMenu);
            test.Choose(Action::MatUnbind);
            test.Require(!surfaceEditor.doc->Binding() && surfaceEditor.doc->Preview().at("Inset").color == 0xffffff,
                "unbound preview kept the previous graph");
            test.Key(VK_ESCAPE);
            test.Require(surfaceEditor.closing, "dirty close skipped confirmation");
            test.Click(Action::MatCancel);
            test.Require(!surfaceEditor.closing && surfaceEditor.doc->Dirty(), "cancel lost the draft");
            test.Key(VK_ESCAPE);
            test.Click(Action::MatDiscard);
            test.Require(!surfaceEditor.doc && assetView.id == mesh, "discard did not return to the mesh");
            verifySaved();
            std::cout << "Material graph, slot override, render, errors, history, cook, reimport and restart passed\n";
            return;
        }

        test.Click(Action::MatOpen);
        test.Require(surfaceEditor.doc && !surfaceEditor.doc->Master(), "new mesh was already bound");
        auto& doc = *surfaceEditor.doc;
        test.Enter(Action::MatNew, "Enamel");
        test.Require(doc.Master() && doc.Valid() && !assetView.image.pixels.empty(), "new graph preview");
        const auto sourcePixels = assetView.image.pixels;
        test.Click(Action::MatNode, 1);
        test.Enter(Action::MatValue, "#209C96", 1);
        test.Require(doc.Preview().at("Inset").color == 0x209c96 && assetView.image.pixels != sourcePixels,
            "editing the tint did not change the rendered preview");
        test.Enter(Action::MatParameter, "Glaze", 1);
        const auto opaque = assetView.image.pixels;
        test.Click(Action::MatShading, Id(Assets::Shading::Masked));
        if (!surfaceEditor.renderError.empty())
        {
            // The negative shader fixture omits PSMasked. Check the real
            // recovery path, then propagate the fault to the caller.
            const auto fault = surfaceEditor.renderError;
            test.Require(doc.Valid() && surfaceEditor.failedSlot == "Inset" &&
                fault.find("Inset / Surface / Masked") != std::string::npos &&
                surfaceEditor.lastPreview.pixels == opaque, "shader error lost the slot or last good preview");
            test.Screenshot("ShaderFailure");
            test.Key('S', true);
            test.Require(doc.Dirty() && onDisk().graphs.empty(), "saved a surface with a shader error");
            test.Click(Action::MatIsolate);
            test.Click(Action::MatSlot, 1);
            test.Key('S', true);
            test.Require(surfaceEditor.renderError == fault && doc.Dirty() && onDisk().graphs.empty(),
                "isolating Rim bypassed the failed Inset shader");
            test.Click(Action::MatSlot, 0);
            test.Click(Action::MatIsolate);
            test.Click(Action::MatUndo);
            test.Require(doc.Valid() && surfaceEditor.renderError.empty() && surfaceEditor.failedSlot.empty() &&
                assetView.image.pixels == opaque, "undo failed to restore the previous shader and image");
            test.Click(Action::MatSave);
            test.Require(!doc.Dirty() && onDisk().graphs.at("Enamel").shading == Assets::Shading::Opaque,
                "recovered material could not be saved");
            std::cout << "Shader failure preserved preview, blocked both saves and recovered on undo\n";
            throw std::runtime_error(fault);
        }
        test.Enter(Action::MatCutoff, "93");
        test.Require(doc.Preview().at("Inset").cutoff == 93, "masked preview");
        test.Click(Action::MatShading, Id(Assets::Shading::Translucent));
        test.Require(doc.Preview().at("Inset").finish.shading == Assets::Shading::Translucent &&
            surfaceEditor.renderError.empty(), "translucent preview");
        test.Click(Action::MatShading, Id(Assets::Shading::Opaque));
        const auto lastGood = assetView.image.pixels;
        const auto pin = [&](Materials::Key node, Materials::Key socket = 0, bool outputPin = false) {
            return test.Find(Action::MatPort, MaterialPortId({node, socket, outputPin}));
        };
        const auto tint = pin(Materials::Surface);
        test.Tap(tint);
        test.Require(!doc.Valid() && doc.Problem() == Materials::Surface && assetView.image.pixels == lastGood,
            "disconnected tint lost the last valid preview");
        test.Screenshot("BrokenMaterial");
        test.Key('S', true);
        test.Require(doc.Dirty() && onDisk().graphs.empty(), "saved an invalid material graph");
        test.Drag(pin(2, 0, true), tint);
        test.Require(!doc.Valid() && !doc.Master()->outputs[0], "accepted a scalar as base tint");
        test.Key('Z', true);
        test.Require(doc.Valid(), "undo a disconnected output");
        test.Key('Y', true);
        test.Require(!doc.Valid(), "redo a disconnected output");
        test.Drag(pin(1, 0, true), tint);
        test.Require(doc.Valid(), "reconnect base tint");

        const auto area = surfaceEditor.area;
        test.Context({area.Center().x, area.Center().y - 100});
        test.Choose(Action::MatAdd, Id(Materials::Op::Clamp));
        const auto key = surfaceEditor.node;
        test.Require(key == 6 && !doc.Valid(), "add material operation via context menu");
        test.Drag(pin(2, 0, true), pin(key));
        test.Drag(pin(key, 0, true), pin(Materials::Surface, 1));
        test.Require(doc.Valid() && doc.Master()->outputs[1] == key, "connect an operation");
        const auto origin = test.Find(Action::MatNode, key);
        const auto prior = doc.Master()->nodes.at(key).x;
        test.Drag(origin, {origin.x - 18, origin.y + 26});
        test.Require(doc.Master()->nodes.at(key).x < prior, "drag material node");
        test.Click(Action::MatSlot, 1);
        test.Click(Action::MatMenu);
        test.Choose(Action::MatBind);
        test.Require(doc.Binding() && doc.Binding()->graph == "Enamel", "share a master");
        test.Click(Action::MatNode, 3);
        test.Enter(Action::MatOverride, "0.8", 3);
        test.Click(Action::MatReset, 3);
        test.Require(doc.Binding()->overrides.empty(), "reset a slot parameter");
        test.Click(Action::MatUndo);
        test.Click(Action::MatNode, 1);
        test.Enter(Action::MatOverride, "#E9A33D", 1);
        test.Require(doc.Binding()->overrides.size() == 2 && doc.Valid() && onDisk().graphs.empty(),
            "material draft escaped before Save");
        test.Click(Action::MatIsolate);
        const auto isolated = assetView.image.pixels;
        test.Click(Action::MatIsolate);
        test.Require(assetView.image.pixels != isolated, "isolate changed no pixels");
        test.Screenshot("Material");
        test.Click(Action::MatSave);
        test.Require(!doc.Dirty(), "save material graph");
        verifySaved();
        Draw(1040, 660, 1);
        Execute(Action::MatFrame);
        Draw(1040, 660, 1);
        test.Screenshot("MaterialCompact");
        test.Draw();
        test.Click(Action::MatBack);
        test.Require(!surfaceEditor.doc && assetView.slot == 1, "material inspector lost mesh selection");
        test.Key('Z', true);
        test.Require(onDisk().graphs.empty(), "one mesh undo must restore the whole prior recipe");
        test.Key('Y', true);
        verifySaved();
        const auto texture = library.Find("", "type:texture Arrow").at(0);
        test.Click(Action::AssetBind, texture);
        test.Require(assetView.Selected().texture == texture && library.At(mesh).recipe.cutoffs.empty(),
            "texture binding corrupted the underlying mask");
        auto revision = library;
        revision.Replace(mesh, source / "Medallion.obj");
        SaveLibrary(std::move(revision), mesh, true);
        verifySaved();
        test.Draw();
        test.Click(Action::AssetBind);
        test.Require(!assetView.Selected().texture, "clear texture without losing the surface");
        verifySaved();
        test.Click(Action::ShowAssets);
        test.Click(Action::ShowLevels);
        test.Enter(Action::NewLevel, "Finish study");
        test.Click(Action::ShowAssets);
        test.Click(Action::BrowseMesh, mesh);
        test.Click(Action::BrowsePlace);
        test.Require(document->UsesMesh(mesh) && document->Map().level.placements.size() == 1, "place the medallion");
        test.Require(MeshName(mesh) == "Medallion"
            && document->Map().prefabNames.at(document->Map().level.placements.front().prefab) == "Medallion",
            "source extension leaked into a placed asset name");
        test.Key('S', true);
        test.Require(!document->Dirty() && fs::is_regular_file(scenePath), "save the material level");
    }
}
