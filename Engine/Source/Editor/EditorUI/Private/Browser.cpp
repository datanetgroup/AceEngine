#include "Workspace.h"

#ifndef NOMINMAX
#define NOMINMAX
#endif
#include <windows.h>
#include <commdlg.h>

#include <algorithm>
#include <charconv>
#include <stdexcept>

namespace Ace::Edit
{
    namespace
    {
        fs::path ChooseFile(void* owner, bool replace)
        {
            std::wstring name(32768, L'\0');
            OPENFILENAMEW dialog{};
            dialog.lStructSize = sizeof(dialog);
            dialog.hwndOwner = static_cast<HWND>(owner);
            dialog.lpstrTitle = replace ? L"Reimport selected asset" : L"Import into project";
            dialog.lpstrFilter = L"Supported assets\0*.gltf;*.obj;*.png;*.tga\0Static meshes\0*.gltf;*.obj\0"
                                 L"Textures\0*.png;*.tga\0\0";
            dialog.lpstrFile = name.data();
            dialog.nMaxFile = static_cast<DWORD>(name.size());
            dialog.Flags = OFN_FILEMUSTEXIST | OFN_PATHMUSTEXIST | OFN_NOCHANGEDIR;
            if (GetOpenFileNameW(&dialog))
                return name.c_str();
            if (CommDlgExtendedError())
                throw std::runtime_error("Cannot open file chooser");
            return {};
        }

        bool Mesh(const AssetTools::Entry& entry)
        {
            return entry.recipe.kind == AssetTools::Kind::Model;
        }
    }

    std::vector<std::string> Workspace::AssetReferences(Id id) const
    {
        std::vector<std::string> refs;
        if (!id || !Mesh(browser.library.At(id)))
            return refs;
        if (!classes.error.empty())
            refs.emplace_back("Cannot inspect the visual class library");
        for (const auto& [asset, entry] : classes.library.Entries())
            if (classes.library.UsesMesh(asset, id))
                refs.push_back("Class " + entry.name);
        if (document->UsesMesh(id))
            refs.emplace_back("Open level or undo history");
        for (const auto& [name, tab] : levels.inactive)
            if (tab.doc->UsesMesh(id))
                refs.push_back(name + " tab or undo history");
        for (const auto& dir : {folder, browser.directory.parent_path() / "Levels"})
        {
            if (!fs::is_directory(dir))
                continue;
            for (const auto& file : fs::directory_iterator(dir))
            {
                const auto& path = file.path();
                if (path.extension() != ".acescene" || !file.is_regular_file())
                    continue;
                try
                {
                    if (Document(ReadScene(path)).UsesMesh(id))
                        refs.push_back(path.filename().string());
                }
                catch (const std::exception&)
                {
                    refs.push_back("Cannot inspect " + path.filename().string());
                }
            }
        }
        return refs;
    }

    void Workspace::InspectAsset(Id id, bool reveal)
    {
        created.visual = created.record = 0;
        created.confirm = created.reveal = false;
        browser.selected = id;
        browser.confirm = 0;
        browser.linksScroll = 0;
        browser.references = AssetReferences(id);
        if (reveal)
        {
            browser.filter.clear();
            browser.collection.clear();
            browser.location.clear();
            browser.scroll = 0;
            if (id)
                browser.filter = "#" + std::to_string(id);
        }
    }

    void Workspace::SaveLibrary(AssetTools::Content draft, Id selected, bool rebuild)
    {
        if (Playing() || !browser.available || savedError)
            throw std::invalid_argument("Resolve load errors and stop play before editing project content");
        if (rebuild)
        {
            Reimport(false, &draft);
            Refresh(true);
        }
        else
        {
            draft.Save();
            browser.library = std::move(draft);
        }
        InspectAsset(selected);
        browser.scroll = 0;
    }

    void Workspace::DropFiles(const std::vector<std::wstring>& files)
    {
        if (files.empty())
            return;
        if (assetView.id || definition.id)
        {
            Log("Return to Assets before dropping new files");
            return;
        }
        if (classes.active)
        {
            Log("Return to the level before importing assets");
            return;
        }
        try
        {
            if (files.size() > 64)
                throw std::invalid_argument("Drop up to 64 assets at once");
            Browse(Action::ShowAssets, 0);
            if (!browser.available || Playing() || savedError)
                throw std::invalid_argument("Resolve load errors and stop play before importing");
            auto draft = browser.library;
            Id selected{};
            // Resolve explicit texture drops first so a model can reuse its sibling PNG.
            for (const bool textures : {true, false})
                for (const fs::path path : files)
                {
                    const auto ext = path.extension();
                    const bool image = CompareStringOrdinal(ext.c_str(), -1, L".png", -1, TRUE) == CSTR_EQUAL
                        || CompareStringOrdinal(ext.c_str(), -1, L".tga", -1, TRUE) == CSTR_EQUAL;
                    if (image != textures)
                        continue;
                    selected = draft.Import(path, browser.location);
                }
            for (const auto& [id, entry] : draft.Entries())
                if (!browser.library.Entries().contains(id))
                    CheckName(AssetsUI::DisplayPath(entry.path), 0, 0, id);
            SaveLibrary(std::move(draft), selected, true);
            browser.filter.clear();
            browser.collection.clear();
            Log("Imported " + browser.library.At(selected).path + " into project content");
        }
        catch (const std::exception& e)
        {
            Log("Import failed. " + std::string(e.what()));
        }
    }

    void Workspace::Browse(Action action, Id value)
    {
        classes.browsing = false;
        graphOpen = false;
        layout.page = Shelf::Browser;
        layout.collapsed = false;
        const auto id = browser.selected;
        if (action != Action::ConfirmDelete)
            browser.confirm = 0;
        const auto& library = browser.library;
        if (action >= Action::OpenAsset && (Playing() || !browser.available || savedError))
            throw std::invalid_argument("Resolve load errors and stop play before editing project content");
        if (action >= Action::AssetCompare && action <= Action::AssetDetach)
        {
            CompareMesh(action, value);
            return;
        }
        if (action >= Action::OpenAsset && action <= Action::AssetMask)
        {
            AssetAction(action, value);
            return;
        }
        const auto field = [&](std::string initial) { Begin({{}, action, 0, {}}, std::move(initial)); };
        switch (action)
        {
        case Action::ShowAssets:
            LeaveAsset();
            break;
        case Action::BrowseLink: InspectAsset(value, true); break;
        case Action::BrowseAsset:
        case Action::BrowseMesh: InspectAsset(value); break;
        case Action::BrowseFilter: field(browser.filter); break;
        case Action::BrowseFolder:
        case Action::BrowseCollection:
        case Action::BrowseSearch:
            browser.location = action == Action::BrowseFolder ? browser.folders.at(value) : "";
            browser.collection = action == Action::BrowseCollection ? browser.collections.at(value) : "";
            browser.filter = action == Action::BrowseSearch ? library.Searches().at(browser.searches.at(value)) : "";
            browser.scroll = 0;
            InspectAsset(0);
            break;
        case Action::BrowsePlace:
        {
            if (Playing() || !id || !Mesh(library.At(id)))
                return;
            const auto p = View().view.State().pivot;
            const auto actor = document->PlaceMesh(id, MeshName(id), Scene::Transform::Local({p.x, 0, p.z}));
            selectedAsset = document->Map().At(actor).prefab;
            defaults = false;
            InspectAsset(id);
            break;
        }
        case Action::ImportAsset:
        case Action::ReimportAsset:
        {
            const auto file = ChooseFile(mainWindow, action == Action::ReimportAsset);
            if (file.empty())
                break;
            if (action == Action::ImportAsset)
                DropFiles({file.wstring()});
            else
            {
                auto draft = library;
                draft.Replace(id, file);
                CommitAsset(std::move(draft), id, true);
                Log("Reimported " + library.At(id).path + ". References preserved.");
            }
            break;
        }
        case Action::NewFolder: field("New folder"); break;
        case Action::NewTexture: field("Amber #FFB64E"); break;
        case Action::MoveAsset: field(AssetsUI::DisplayPath(library.At(id).path)); break;
        case Action::TagAsset: field(browser.collection.empty() ? "Favorites" : browser.collection); break;
        case Action::StoreSearch: field(browser.filter); break;
        case Action::DeleteAsset:
        case Action::ConfirmDelete:
        {
            if (!id || (action == Action::ConfirmDelete && browser.confirm != id))
                return;
            browser.references = AssetReferences(id);
            browser.linksScroll = 0;
            const auto users = library.UsedBy(id);
            if (!users.empty() || !browser.references.empty())
            {
                browser.confirm = 0;
                Log("Cannot remove " + library.At(id).path + ". Used by " +
                    (users.empty() ? browser.references.front() : library.At(*users.begin()).path));
                return;
            }
            if (action == Action::DeleteAsset)
            {
                browser.confirm = id;
                break;
            }
            auto draft = library;
            draft.Remove(id);
            SaveLibrary(std::move(draft), 0, true);
            std::erase_if(browser.tabs, [id](const AssetTab& tab) { return tab.id == id; });
            // A deleted link cannot be restored. Keep independent edits on either side of it.
            const auto used = [id](const AssetTools::Entry& entry) { return entry.References(id); };
            std::size_t removed = 0;
            for (auto& tab : browser.tabs)
            {
                removed += std::erase_if(tab.undo, used);
                removed += std::erase_if(tab.redo, used);
            }
            Log(removed ? "Removed the asset and edits that referenced it. The original file is unchanged." :
                "Removed the unused asset. Its original file is unchanged.");
            break;
        }
        default: break;
        }
    }

    void Workspace::BrowserCommit(Action action)
    {
        if (action == Action::BrowseFilter || action == Action::AssetQuery)
            return;
        const auto inFolder = [&](const std::string& path) {
            return browser.location.empty() ? path : browser.location + "/" + path;
        };
        auto draft = browser.library;
        auto id = browser.selected;
        switch (action)
        {
        case Action::NewFolder:
        {
            const auto path = inFolder(text);
            draft.AddFolder(path);
            SaveLibrary(std::move(draft), 0, false);
            browser.location = path;
            browser.filter.clear();
            browser.collection.clear();
            Log("Created folder " + path);
            return;
        }
        case Action::NewTexture:
        {
            const auto pos = text.rfind(" #");
            Color color{};
            if (!pos || pos == text.npos || pos + 8 != text.size()
                || std::from_chars(text.data() + pos + 2, text.data() + text.size(), color, 16).ptr != text.data() + text.size())
                throw std::invalid_argument("Enter a texture name and color, e.g. Amber #FFB64E");
            auto name = text.substr(0, pos);
            if (!name.ends_with(".png"))
                name += ".png";
            CheckName(AssetsUI::DisplayPath(inFolder(name)));
            id = draft.Solid(inFolder(name), color);
            break;
        }
        case Action::MoveAsset:
        {
            const auto path = AssetsUI::RenamePath(text, draft.At(id).path);
            CheckName(AssetsUI::DisplayPath(path), 0, 0, id);
            draft.Move(id, path);
            break;
        }
        case Action::TagAsset: draft.Collect(id, text); break;
        case Action::StoreSearch: draft.SaveSearch(text, browser.filter); break;
        default: return;
        }
        SaveLibrary(std::move(draft), id, action == Action::NewTexture);
        if (action == Action::NewTexture || action == Action::MoveAsset)
        {
            const auto& path = browser.library.At(id).path;
            const auto slash = path.rfind('/');
            browser.location = slash == path.npos ? "" : path.substr(0, slash);
            browser.collection.clear();
            browser.filter.clear();
        }
        if (action == Action::TagAsset && !browser.collection.empty()
            && !browser.library.At(id).collections.contains(browser.collection))
            browser.collection.clear();
        Log("Saved project content");
    }
}
