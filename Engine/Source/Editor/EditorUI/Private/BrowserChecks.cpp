#include "Workspace.h"

#ifndef NOMINMAX
#define NOMINMAX
#endif
#include <windows.h>
#include <shellapi.h>
#include <shlobj.h>

#include <algorithm>
#include <cstring>
#include <iostream>
#include <stdexcept>

namespace Ace::Edit
{
    namespace
    {
        void Require(bool good, const char* message)
        {
            if (!good)
                throw std::runtime_error(std::string("Content Browser check failed - ") + message);
        }

        std::vector<std::wstring> Drop(const std::vector<fs::path>& files)
        {
            App::Window window(L"Asset drop", 640, 480, false);
            window.EnableFileDrops();
            std::wstring paths;
            for (const auto& file : files)
            {
                paths += file.wstring();
                paths.push_back(0);
            }
            const auto bytes = (paths.size() + 1) * sizeof(wchar_t);
            const auto data = GlobalAlloc(GHND, sizeof(DROPFILES) + bytes);
            Require(data != nullptr, "allocate shell drop");
            auto* header = static_cast<DROPFILES*>(GlobalLock(data));
            Require(header != nullptr, "lock shell drop");
            header->pFiles = sizeof(DROPFILES);
            header->fWide = TRUE;
            std::memcpy(header + 1, paths.c_str(), bytes);
            GlobalUnlock(data);
            SendMessageW(static_cast<HWND>(window.Handle()), WM_DROPFILES, reinterpret_cast<WPARAM>(data), 0);
            auto received = window.TakeDroppedFiles();
            Require(received.size() == files.size() && window.TakeDroppedFiles().empty(), "native drop delivery");
            return received;
        }
    }

    void Workspace::ExerciseContent()
    {
        using App::Event;
        using App::Input;
        const auto originalLayout = layout;
        const auto asset = selectedAsset;
        auto original = std::move(document);
        document = std::make_unique<Document>(original->Map());
        auto user = std::move(browser);
        browser = {};
        browser.directory = folder / "BrowserTest/Content/Assets";
        Reimport();
        Refresh(true);
        const auto draw = [&] { Draw(1440, 900, 1); };
        const auto find = [&](Action action, Id value = 0) {
            for (const auto& button : buttons)
                if (button.action == action && button.value == value && button.rect.h > 0)
                    return button.rect.Center();
            throw std::runtime_error("Missing browser control " + std::to_string(int(action)) + "/" +
                std::to_string(value) + " after " + notice);
        };
        const auto click = [&](Action action, Id value = 0) {
            const auto p = find(action, value);
            const std::array events{Event{Input::Down, p.x, p.y}, Event{Input::Up, p.x, p.y}, Event{Input::Cancel}};
            this->Input({true, false, false, 0, {}, Render::Pixel{float(p.x), float(p.y)}, events});
            draw();
        };
        const auto twice = [&](Action action, Id value) {
            const auto p = find(action, value);
            App::Window window(L"Asset browser input", 1440, 900, false);
            const auto handle = static_cast<HWND>(window.Handle());
            const auto where = MAKELPARAM(p.x, p.y);
            Require((GetClassLongW(handle, GCL_STYLE) & CS_DBLCLKS) != 0, "native double-clicks disabled");
            for (const auto press : {WM_LBUTTONDOWN, WM_LBUTTONDBLCLK})
            {
                PostMessageW(handle, UINT(press), MK_LBUTTON, where);
                PostMessageW(handle, WM_LBUTTONUP, 0, where);
                Require(window.Poll(), "native double-click input");
                this->Input({true, false, false, 0, {}, Render::Pixel{float(p.x), float(p.y)}, window.Events()});
                draw();
                if (press == WM_LBUTTONDOWN)
                    Require(!assetView.id && browser.selected == value, "single click did not just select");
            }
            Require(assetView.id == value, "double-click did not open the selected asset");
        };
        const auto chord = [&](int key, bool shift = false) {
            const std::array events{Event{Input::Key, 0, 0, key, shift, true}};
            this->Input({true, false, false, 0, {}, {}, events});
            draw();
        };
        const auto enter = [&](Action action, const std::string& value) {
            click(action);
            Require(Editing(action), "field was not active");
            std::vector<Event> events{{Input::Key, 0, 0, 8}};
            for (char ch : value)
                events.push_back({Input::Text, 0, 0, ch});
            events.push_back({Input::Key, 0, 0, 13});
            this->Input({true, false, false, 0, {}, {}, events});
            draw();
        };
        draw();
        click(Action::ShowAssets);
        enter(Action::NewFolder, "Props");
        const auto source = root / "Engine/Content/Tests";
        DropFiles(Drop({source / "Signal.gltf", source / "Signal.png"}));
        draw();
        const auto& library = browser.library;
        const auto model = browser.selected;
        Require(library.Entries().size() == 2 && library.At(model).path == "Props/Signal.gltf" &&
            meshThumbnails.contains(model) && library.Uses(model).size() == 1, "drop and thumbnail");
        const auto image = *library.Uses(model).begin();
        const auto pixels = browser.images.at(image).pixels;
        click(Action::BrowseLink, image);
        click(Action::DeleteAsset);
        Require(!browser.confirm && notice.find("Signal.gltf") != notice.npos, "unsafe texture deletion");
        enter(Action::MoveAsset, "Beacon.png");
        enter(Action::TagAsset, "Wayfinding");
        enter(Action::BrowseFilter, "type:texture");
        enter(Action::StoreSearch, "Textures");
        click(Action::BrowseCollection);
        Require(browser.collection == "Wayfinding", "collection filter");
        click(Action::BrowseSearch);
        Require(browser.filter == "type:texture", "saved search");
        click(Action::BrowseAsset, image);
        click(Action::BrowseLink, model);
        Require(browser.selected == model, "reverse reference");
        auto draft = library;
        draft.Replace(image, source / "SignalAlternate.png");
        SaveLibrary(std::move(draft), model, true);
        Require(library.At(image).path == "Beacon.png" && browser.images.at(image).pixels != pixels &&
            library.Uses(model).contains(image), "renamed texture reimport");
        DropFiles(Drop({source / "MeterCube.gltf", source / "Gallery.acecatalog"}));
        Require(library.Entries().size() == 2 && notice.starts_with("Import failed."), "partial batch import");
        click(Action::BrowseFolder);
        enter(Action::NewTexture, "Unused #FFB64E");
        const auto unused = browser.selected;
        click(Action::DeleteAsset);
        Require(browser.confirm == unused && library.Entries().contains(unused), "missing delete confirmation");
        click(Action::ConfirmDelete);
        Require(!library.Entries().contains(unused), "unused texture deletion");
        enter(Action::NewTexture, "Amber #FFB64E");
        DropFiles(Drop({source / "BlockCharacter.gltf"}));
        draw();
        click(Action::BrowseMesh, model);
        layout.surfaceSnap = false;
        draw();
        const auto card = find(Action::BrowseMesh, model);
        const auto targetPoint = viewRect.Center();
        const auto downEvent = Event{Input::Down, card.x, card.y};
        const auto upEvent = Event{Input::Up, targetPoint.x, targetPoint.y};
        this->Input({true, false, false, 0, {}, Render::Pixel{float(card.x), float(card.y)}, {&downEvent, 1}});
        this->Input({true, false, false, 0, {}, Render::Pixel{float(targetPoint.x), float(targetPoint.y)}, {&upEvent, 1}});
        draw();
        Require(document->Dirty() && document->Validate(knownMeshes).empty() && document->UsesMesh(model)
            && document->Editor().Size() == original->Editor().Size() + 1, "model drag placement");
        click(Action::DeleteAsset);
        Require(!browser.confirm && library.Entries().contains(model) && !browser.references.empty(), "unsafe model deletion");
        document->Save(folder / "BrowserTest/Placed.acescene");
        document->Undo();
        Require(document->Map().Encode() == original->Map().Encode(), "placement undo left a prefab");
        document->Redo();
        document->Reload(folder / "BrowserTest/Placed.acescene", registry);
        Reimport();
        Refresh(true);
        Require(document->Validate(knownMeshes).empty() && library.At(image).path == "Beacon.png", "restart references");
        InspectAsset(model);
        Log("Project content reloaded. Drag a mesh into the viewport to place it.");
        draw();
        target.CaptureBmp(folder / "BrowserTest/Browser.bmp");
        const auto untouched = document->Map().Encode();
        const auto cameraBefore = View().view.State();
        click(Action::OpenAsset);
        Require(assetView.id == model && assetView.triangles == 2 && assetView.Selected().texture == image,
            "glTF material inspection");
        click(Action::SelectAssetTab, image);
        const auto previousPixels = assetView.texture.pixels;
        auto sourceEdit = library;
        sourceEdit.Replace(image, source / "Signal.png");
        CommitAsset(std::move(sourceEdit), image, true);
        draw();
        Require(assetView.texture.pixels != previousPixels, "reimport texture preview");
        chord('Z');
        Require(assetView.texture.pixels == previousPixels && library.At(image).path == "Beacon.png",
            "undo reimport failed to restore source or path");
        chord('Y');
        Require(assetView.texture.pixels != previousPixels, "redo reimport failed");
        chord('W');
        Require(browser.tabs.size() == 1 && assetView.id == model, "return to source mesh");
        click(Action::ShowAssets);
        DropFiles(Drop({source / "Arrow.obj", source / "Arrow.tga"}));
        draw();
        const auto arrow = browser.selected;
        const auto paint = library.Find("", "type:texture Arrow").at(0);
        Require(library.At(arrow).path == "Arrow.obj" && library.Uses(arrow).empty(), "texture guessed on drop");
        twice(Action::BrowseMesh, arrow);
        Require(assetView.id == arrow && assetView.triangles == 5 && assetView.vertices == 7 &&
            assetView.bounds.low == Scene::Vec3{-1, 0, 0} && assetView.bounds.high == Scene::Vec3{1, 1, 0},
            "OBJ dimensions or polygon count");
        const auto providers = project.inspectors.Keys(AssetsUI::Subject::Mesh);
        if (!providers.empty())
        {
            const auto openTabs = browser.tabs.size();
            for (std::size_t i = 0; i < providers.size(); ++i)
            {
                click(Action::AssetInspector, i + 1);
                Require(assetView.inspectorPage == i + 1 && assetView.inspectorArea.h > 0 && assetView.id == arrow,
                    "plugin inspector could not read the active mesh");
                if (providers[i] == "workshop.surfaces")
                    click(Action::AssetSlot, 0);
                std::cout << "Inspected " << providers[i] << " through the public asset inspector API\n";
            }
            click(Action::AssetInspector, 0);
            Require(!assetView.inspectorPage && assetView.id == arrow && browser.tabs.size() == openTabs,
                "changing inspectors lost the mesh tab");
        }
        enter(Action::AssetQuery, "arrow");
        click(Action::AssetBind, paint);
        click(Action::AssetMask);
        Require(assetView.Selected().cutoff == 128 && library.Uses(arrow).contains(paint),
            "masked OBJ material did not update");
        click(Action::AssetUndo);
        Require(!assetView.Selected().cutoff && assetView.Selected().texture == paint, "undo affected binding");
        chord('Y');
        Require(assetView.Selected().cutoff == 128, "mask redo");
        click(Action::AssetCheck);
        Require(notice.starts_with("Validated Arrow.obj"), "asset validation");
        chord('S');
        Require(notice.starts_with("Saved and validated Arrow.obj"), "asset save");
        click(Action::AssetBind, 0);
        Require(!assetView.Selected().texture && library.UsedBy(paint).empty(), "texture removal");
        chord('Z');
        Require(assetView.Selected().cutoff == 128 && library.Uses(arrow).contains(paint), "undo clear texture");
        click(Action::AssetRedo);
        Require(!assetView.Selected().texture, "redo clear texture");
        click(Action::AssetBind, paint);
        click(Action::AssetMask);
        click(Action::AssetFront);
        noticeUntil = {};
        draw();
        target.CaptureBmp(folder / "BrowserTest/Mesh.bmp");
        const auto meshPixels = assetView.image.pixels;
        click(Action::AssetMode, 4);
        Require(assetView.UV() && meshPixels != assetView.image.pixels, "UV mode");
        target.CaptureBmp(folder / "BrowserTest/UV.bmp");
        click(Action::AssetCompare, 1);
        click(Action::AssetAttach, model);
        Require(assetView.lodIndex == 1 && assetView.comparison.id == model && assetView.comparisonTriangles == 2,
            "preview LOD geometry");
        click(Action::AssetLevel, 0);
        Require(!assetView.comparison.id, "base geometry unavailable after LOD preview");
        click(Action::AssetLevel, 1);
        click(Action::AssetDetach);
        Require(library.At(arrow).lods.empty(), "LOD removal");
        click(Action::AssetAttach, model);
        click(Action::AssetCompare, 2);
        const auto proxy = library.Find("", "type:mesh BlockCharacter").at(0);
        click(Action::AssetAttach, proxy);
        Require(assetView.overlay && assetView.comparison.id == proxy && assetView.comparisonTriangles == 84,
            "collision preview geometry");
        chord('Z');
        Require(!library.At(arrow).proxy && !assetView.comparison.id && assetView.page == AssetView::Page::Collision,
            "undo collision assignment");
        chord('Z', true);
        Require(assetView.comparison.id == proxy && assetView.comparisonTriangles == 84, "redo collision assignment");
        const auto overlay = assetView.image.pixels;
        click(Action::AssetOverlay);
        Require(overlay != assetView.image.pixels, "proxy-only view");
        chord(VK_TAB);
        Require(assetView.id == model && assetView.Selected().texture == image, "cycle to first tab");
        chord(VK_TAB, true);
        Require(assetView.id == arrow && !assetView.overlay && assetView.comparison.id == proxy,
            "comparison state lost when switching tabs");
        click(Action::AssetCompare, 0);
        click(Action::AssetMode, 2);
        click(Action::AssetBounds);
        click(Action::AssetPivot);
        click(Action::AssetZoom, 1);
        const auto p = find(Action::AssetViewport);
        const std::array orbit{Event{Input::Down, p.x, p.y}, Event{Input::Up, p.x + 35, p.y - 20}};
        this->Input({true, false, false, 0, {}, {}, orbit});
        draw();
        Require(assetView.camera.State().yaw != 0 && assetView.boxes && !assetView.pivot && assetView.mode == 2,
            "mesh inspector navigation");
        Draw(1040, 660, 1.5f);
        Require(find(Action::AssetMask).x < 1040 && assetView.choices.h >= 45, "compact mesh inspector");
        Draw(1920, 1080, 1.5f);
        Require(assetView.viewport.w > 640, "scaled mesh inspector");
        draw();
        const auto meshCamera = assetView.camera.State();
        click(Action::SelectAssetTab, paint);
        Require(browser.tabs.size() == 3 && assetView.id == paint, "mesh texture link did not open a new tab");
        chord('Z');
        Require(notice.starts_with("No asset edit") && library.At(arrow).proxy == proxy, "undo crossed tabs");
        click(Action::SelectAssetTab, arrow);
        Require(assetView.camera.State().yaw == meshCamera.yaw && assetView.boxes && !assetView.pivot &&
            assetView.mode == 2, "mesh tab navigation changed");
        click(Action::ShowAssets);
        click(Action::BrowseLink, paint);
        twice(Action::BrowseAsset, paint);
        Require(browser.tabs.size() == 3, "reopening made a duplicate tab");
        click(Action::CloseAssetTab, model);
        Require(browser.tabs.size() == 2 && assetView.id == paint, "closing inactive tab");
        Require(!assetView.Mesh() && assetView.texture.width == 128 && assetView.texture.height == 64,
            "texture inspector dimensions");
        const auto originalPixels = assetView.texture.pixels;
        const auto rgba = assetView.image.pixels;
        click(Action::AssetMode, 5);
        Require(rgba != assetView.image.pixels, "alpha view did not change");
        click(Action::AssetMode, 0);
        click(Action::AssetSampling);
        assetView.Probe(assetView.viewport.Center());
        Require(assetView.texel.x >= 0 && (assetView.sample >> 24) == 255, "texel probe");
        cursor = assetView.viewport.Center();
        noticeUntil = {};
        draw();
        target.CaptureBmp(folder / "BrowserTest/Texture.bmp");
        click(Action::AssetLinear);
        click(Action::AssetCompress);
        Require(assetView.storedBytes == 4096 && assetView.Level().pixels != originalPixels &&
            !assetView.Level().pixels.at(31 * 128 + 20), "BC1 cutout preview");
        click(Action::AssetMip, 1);
        Require(assetView.Level().width == 64 && assetView.Level().height == 32 && assetView.storedBytes == 1024,
            "BC1 preview block size");
        while (assetView.mip < assetView.maxMip)
            click(Action::AssetMip, Id(assetView.mip + 1));
        Require(assetView.Level().width == 1 && assetView.Level().height == 1 && assetView.storedBytes == 8 &&
            assetView.texture.pixels == originalPixels, "mip chain damaged stored texture");
        click(Action::SelectAssetTab, arrow);
        chord('Z');
        Require(!library.At(arrow).proxy, "mesh history not retained");
        chord('Y');
        click(Action::SelectAssetTab, paint);
        Require(assetView.mip == assetView.maxMip && assetView.compress && assetView.linear && assetView.nearest,
            "texture tab settings changed");
        chord('W');
        Require(browser.tabs.size() == 1 && assetView.id == arrow, "close active tab");
        click(Action::SelectAssetTab, paint);
        Require(!assetView.mip && !assetView.compress, "closed tab retained preview state");
        Draw(1040, 660, 1);
        const std::array closeView{Event{Input::Key, 0, 0, 27}};
        this->Input({true, false, false, 0, {}, {}, closeView});
        draw();
        Require(!assetView.id && document->Map().Encode() == untouched && View().view.State().pivot == cameraBefore.pivot &&
            View().view.State().yaw == cameraBefore.yaw, "asset camera or edits leaked into level");
        click(Action::DeleteAsset);
        Require(!browser.confirm && notice.find("Arrow.obj") != notice.npos, "bound TGA deletion");
        click(Action::BrowseLink, arrow);
        click(Action::OpenAsset);
        const auto temporary = library.Find("", "type:texture Amber").at(0);
        enter(Action::AssetQuery, "Amber");
        click(Action::AssetBind, temporary);
        chord('Z');
        Require(assetView.Selected().texture == paint && !browser.tabs.front().redo.empty(), "texture redo history");
        click(Action::ShowAssets);
        InspectAsset(temporary);
        draw();
        click(Action::DeleteAsset);
        click(Action::ConfirmDelete);
        Require(!library.Entries().contains(temporary) && browser.tabs.front().redo.empty() &&
            !browser.tabs.front().undo.empty(), "deleted reference history pruning");
        InspectAsset(arrow);
        draw();
        click(Action::OpenAsset);
        chord('W');
        Require(assetView.id == paint, "close mesh tab after deletion");
        chord('W');
        Require(!assetView.id && browser.tabs.empty(), "closing last tab did not return to browser");
        click(Action::BrowseLink, arrow);
        auto revision = library;
        revision.Replace(arrow, source / "Arrow.obj");
        revision.Replace(paint, source / "Arrow.tga");
        SaveLibrary(std::move(revision), arrow, true);
        Reimport();
        Refresh(true);
        Require(browser.tabs.empty(), "full library reload kept stale tabs");
        Require(library.At(arrow).recipe.cutoffs.at("Default") == 128 && library.Uses(arrow).contains(paint)
            && library.At(arrow).lods == std::vector<Id>{model} && library.At(arrow).proxy == proxy,
            "reimport and restart lost the OBJ binding");
        draw();
        click(Action::BrowsePlace);
        Require(document->UsesMesh(arrow), "placed OBJ is absent from the level");
        document->Save(folder / "BrowserTest/Placed.acescene");
        std::cout << "Asset editors verified, native double-click, tabs, undo, validation, OBJ and TGA binding, "
                     "UVs, mips, alpha, BC1 and placement\n";
        Draw(1040, 660, 1.5f);
        browser = std::move(user);
        document = std::move(original);
        selectedAsset = asset;
        layout = originalLayout;
        Reimport();
        Refresh(true);
        draw();
        std::cout << "Project content verified, shell drop, collections, dependencies, move, reimport, placement and undo\n";
    }
}
