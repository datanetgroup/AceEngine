#include "Workspace.h"
#include "PanelStyle.h"

namespace Ace::Edit
{
    using namespace Style;
    namespace
    {
        int Navigation(int w) { return std::clamp(w / 6, 134, 200); }
        int Info(int w) { return w - std::clamp(w / 4, 246, 326); }
        std::string Filename(const std::string& path) { return path.substr(path.rfind('/') + 1); }
    }

    Thumbnail Workspace::TextureImage(const Assets::Texture& texture)
    {
        const auto scale = std::max(1u, (std::max(texture.width, texture.height) + 127) / 128);
        Thumbnail image{int((texture.width + scale - 1) / scale), int((texture.height + scale - 1) / scale), {}};
        for (auto y = 0u; y < texture.height; y += scale)
            for (auto x = 0u; x < texture.width; x += scale)
            {
                const auto color = texture.pixels[y * texture.width + x];
                const auto alpha = color >> 24;
                const auto bg = ((x / scale / 8 + y / scale / 8) % 2) ? 61u : 41u;
                const auto blend = [&](unsigned bit) {
                    return ((((color >> bit) & 255) * alpha + bg * (255 - alpha)) / 255) << bit;
                };
                image.pixels.push_back(0xff000000u | blend(16) | blend(8) | blend(0));
            }
        return image;
    }

    void Workspace::DrawBrowserCard(Canvas& c, Rect rect, Id id)
    {
        const auto& entry = browser.library.At(id);
        const auto mesh = entry.recipe.kind == AssetTools::Kind::Model;
        const auto selected = browser.selected == id;
        const auto& image = mesh ? ModelImage(id, true) : browser.images.at(id);
        c.Fill(rect, selected ? Active : Tile, 6);
        const int area = rect.h - 32;
        c.Fill({rect.x + 2, rect.y + 2, rect.w - 4, area}, Deep, 4);
        if (image.width && image.height)
        {
            const auto scale = std::min(float(rect.w - 4) / float(image.width), float(area) / float(image.height));
            const int w = std::max(1, int(float(image.width) * scale)), h = std::max(1, int(float(image.height) * scale));
            c.Picture({rect.x + (rect.w - w) / 2, rect.y + 2 + (area - h) / 2, w, h}, image);
        }
        c.Fill({rect.x + 4, rect.y + area + 2, rect.w - 8, 2}, mesh ? Mint : Orange);
        c.Text({rect.x + 4, rect.y + rect.h - 27, rect.w - 8, 25}, AssetsUI::DisplayPath(Filename(entry.path)),
            selected ? Mint : Text, 12, true, Align::Center);
        if (selected || rect.Has(cursor))
            c.Stroke(rect, selected ? Mint : Subtle, 6);
        Zone(rect, mesh && !Playing() ? Action::BrowseMesh : Action::BrowseAsset,
            entry.path + (Playing() ? "" : mesh ? "    Double-click to inspect or drag to place" :
                "    Double-click to inspect"), id);
    }

    void Workspace::BrowseWheel(Point point, int steps)
    {
        if (classes.browsing)
        {
            classes.scroll = std::max(0, classes.scroll + steps);
            return;
        }
        auto& offset = point.x < Navigation(shelf.w) ? browser.treeScroll :
            point.x >= Info(shelf.w) ? browser.linksScroll : browser.scroll;
        offset = std::max(0, offset + steps);
    }

    void Workspace::DrawBrowser(Canvas& c, int top, int w, int h)
    {
        if (classes.browsing)
        {
            DrawClassList(c, top, w, h);
            return;
        }
        const auto& library = browser.library;
        const auto id = browser.selected;
        const int nav = Navigation(w), info = Info(w), x = info + 12, span = w - x - 12;
        const bool edit = !Playing() && browser.available && !savedError;
        const auto pill = [&](Rect rect, Action action, const std::string& label, const std::string& hint,
                              bool enabled = true, Color color = Text) {
            Pill(c, rect, label, enabled && rect.Has(cursor) ? Edge : Tile, enabled ? color : Dim);
            if (enabled)
                Zone(rect, action, hint);
        };
        if (Editing(Action::NameAsset) || Editing(Action::MoveCreated))
        {
            const std::string label = Editing(Action::MoveCreated) ? "Full path / name" :
                created.parent ? "Child class" : AssetsUI::Describe(created.kind).name;
            c.Text({14, top, 138, 28}, label, Mint, 13, true);
            InputBox(c, {155, top, w - 360, 28}, typing->action, {});
            c.Text({w - 192, top, 182, 28}, "Enter to save   /   Esc to cancel", Subtle, 12);
        }
        else if (typing && typing->action >= Action::NewFolder && typing->action <= Action::StoreSearch)
        {
            const auto action = typing->action;
            const auto label = action == Action::NewFolder ? "Folder path" : action == Action::NewTexture ? "Name #RRGGBB"
                : action == Action::TagAsset ? "Toggle collection" : action == Action::StoreSearch ? "Search name" : "Full path / name";
            c.Text({14, top, 132, 28}, label, Mint, 13, true);
            InputBox(c, {145, top, w - 350, 28}, action, {});
            c.Text({w - 192, top, 182, 28}, "Enter to save   /   Esc to cancel", Subtle, 12);
        }
        else
        {
            pill({10, top, 60, 28}, Action::AddAsset, "+ Add", "Create a class, graph, data asset or AI asset", edit, Mint);
            pill({75, top, 57, 28}, Action::ImportAsset, "Import", "Choose a glTF, OBJ, PNG or TGA file", edit);
            pill({137, top, 66, 28}, Action::NewFolder, "+ Folder", "New folder below the current folder", edit);
            pill({208, top, 74, 28}, Action::NewTexture, "+ Texture", "Create a solid color PNG", edit);
            const int save = info < 550 ? 50 : 93;
            InputBox(c, {289, top, info - 305 - save, 28}, Action::BrowseFilter,
                browser.filter.empty() ? "Filter assets or type:class" : browser.filter, 0, true);
            pill({info - save - 10, top, save, 28}, Action::StoreSearch, save == 50 ? "Save" : "Save search", "Save the current query",
                edit && !browser.filter.empty());
            pill({x, top, 90, 28}, Action::ShowClasses, "Classes", "Create and edit reusable actor classes", !Playing(), Mint);
            if (id && library.At(id).recipe.kind == AssetTools::Kind::Model)
                pill({x + 96, top, span - 96, 28}, Action::BrowsePlace, "+ Place mesh", "Place at the view pivot", edit, Mint);
            else
                c.Text({x + 100, top, span - 100, 28}, "ASSET DETAILS", Dim, 11, true);
        }
        const int y = top + 39, body = h - 39;
        Rule(c, 0, y - 6, w);
        Separator(c, nav, y - 5, body + 9);
        Separator(c, info, y - 5, body + 9);

        struct Row { Action action; std::size_t value; std::string label; bool active; Icon icon; };
        std::vector<Row> tree;
        browser.folders = {""};
        auto folders = library.Folders();
        const auto addFolder = [&](const std::string& path) {
            for (auto end = path.find('/'); end != path.npos; end = path.find('/', end + 1))
                folders.insert(path.substr(0, end));
            if (!path.empty())
                folders.insert(path);
        };
        for (const auto& pair : classes.library.Entries())
            addFolder(pair.second.folder);
        for (const auto& pair : created.library.Entries())
            addFolder(pair.second.folder);
        browser.folders.insert(browser.folders.end(), folders.begin(), folders.end());
        for (const auto& path : browser.folders)
        {
            const int depth = path.empty() ? 0 : 1 + int(std::ranges::count(path, '/'));
            tree.push_back({Action::BrowseFolder, tree.size(), std::string(std::size_t(depth * 2), ' ')
                + (path.empty() ? "All assets" : Filename(path)), browser.location == path && browser.collection.empty(), Icon::Folder});
        }
        std::set<std::string> tags;
        for (const auto& [key, entry] : library.Entries())
            tags.insert(entry.collections.begin(), entry.collections.end());
        browser.collections.clear();
        for (const auto& name : tags)
        {
            tree.push_back({Action::BrowseCollection, browser.collections.size(), name, name == browser.collection, Icon::Boxes});
            browser.collections.push_back(name);
        }
        browser.searches.clear();
        for (const auto& [name, queryText] : library.Searches())
        {
            tree.push_back({Action::BrowseSearch, browser.searches.size(), name, queryText == browser.filter, Icon::Search});
            browser.searches.push_back(name);
        }
        const int lines = body / 26;
        browser.treeScroll = std::min(browser.treeScroll, std::max(0, int(tree.size()) - lines));
        for (int i = 0; i < lines && i + browser.treeScroll < int(tree.size()); ++i)
        {
            const auto& row = tree[std::size_t(i + browser.treeScroll)];
            const Rect r{9, y + i * 26, nav - 18, 25};
            if (row.active || r.Has(cursor))
                c.Fill(r, row.active ? Active : Tile, 4);
            c.Mark(row.icon, {r.x + 3, r.y, 22, 25}, row.active ? Mint : Dim);
            c.Text({r.x + 28, r.y, r.w - 28, 25}, row.label, row.active ? Mint : Subtle, 12, row.active);
            Zone(r, row.action, row.action == Action::BrowseFolder ? "Content/" + browser.folders[row.value] : row.label, row.value);
        }
        Scrollbar(c, {0, y, nav, body}, browser.treeScroll, lines, int(tree.size()));

        const auto results = BrowserItems();
        const int columns = std::max(1, (info - nav - 14) / 126), rows = std::max(1, body / 118);
        const int rowCount = (int(results.size()) + columns - 1) / columns;
        if (created.reveal)
        {
            created.reveal = false;
            const auto match = std::ranges::find_if(results, [&](const BrowserItem& card) {
                return (card.action == Action::PickVisual && card.id == created.visual) ||
                    (card.action == Action::PickRecord && card.id == created.record);
            });
            if (match != results.end())
                browser.scroll = int(match - results.begin()) / columns;
        }
        browser.scroll = std::min(browser.scroll, std::max(0, rowCount - rows));
        const int dx = (info - nav - 14) / columns, dy = body / rows;
        for (int i = 0; i < columns * rows && i + columns * browser.scroll < int(results.size()); ++i)
        {
            const Rect rect{nav + 12 + i % columns * dx, y + 4 + i / columns * dy, dx - 10, dy - 7};
            const auto card = results[std::size_t(i + columns * browser.scroll)];
            if (card.action == Action::BrowseAsset)
                DrawBrowserCard(c, rect, card.id);
            else
                DrawCreatedCard(c, rect, card);
        }
        Scrollbar(c, {nav, y, info - nav, body}, browser.scroll, rows, rowCount);
        if (results.empty())
        {
            const auto empty = browser.filter.empty() && browser.collection.empty();
            const auto line = !browser.available ? "Content unavailable" : empty ? "Right-click to create or drop files here" : "No matching assets";
            c.Mark(Icon::Folder, {(nav + info) / 2 - 22, y + body / 2 - 51, 44, 44}, Mint);
            c.Text({nav, y + body / 2 - 4, info - nav, 26}, line, Text, 14, true, Align::Center);
            c.Text({nav, y + body / 2 + 23, info - nav, 22}, browser.available
                ? "Content/" + browser.location : "See Output, then reload the gallery", Subtle, 12, false, Align::Center);
        }

        if (created.visual || created.record)
        {
            DrawCreatedInfo(c, {x, y, span, body}, edit);
            return;
        }
        if (!id)
        {
            c.Text({x, y + 4, span, 25}, std::to_string(results.size()) + " assets", Text, 14, true);
            c.Text({x, y + 31, span, 25}, "Right-click a folder or choose + Add.", Subtle, 12);
            if (!created.error.empty() || !classes.error.empty())
                c.Text({x, y + 57, span, 25}, "Asset load error. See Output.", Red, 12, true);
            return;
        }
        const auto& entry = library.At(id);
        c.Text({x, y, span - 78, 24}, AssetsUI::DisplayPath(entry.path), Text, 13, true);
        pill({x + span - 72, y, 72, 23}, Action::OpenAsset, "Inspect", "Open the mesh or texture editor", edit, Mint);
        const int a = (span - 6) / 2;
        pill({x, y + 28, a, 25}, Action::MoveAsset, "Move / rename", "Edit the path relative to Content", edit);
        pill({x + a + 6, y + 28, a, 25}, Action::ReimportAsset, "Reimport", "Select a replacement source file", edit);
        pill({x, y + 58, a, 25}, Action::TagAsset, "Collection", "Add to or remove from a collection", edit);
        pill({x + a + 6, y + 58, a, 25}, browser.confirm == id ? Action::ConfirmDelete : Action::DeleteAsset,
            browser.confirm == id ? "Confirm delete" : "Delete", "Check for references before deletion", edit, Red);

        std::vector<std::pair<Id, std::string>> links;
        for (const auto linked : library.Uses(id))
            links.emplace_back(linked, "Uses   " + AssetsUI::DisplayPath(library.At(linked).path));
        for (const auto linked : library.UsedBy(id))
            links.emplace_back(linked, "Used by   " + AssetsUI::DisplayPath(library.At(linked).path));
        for (const auto& ref : browser.references)
            links.emplace_back(0, "Used by   " + ref);
        if (links.empty())
            links.emplace_back(0, "No references");
        for (const auto& tag : entry.collections)
            links.emplace_back(0, "Collection   " + tag);
        links.emplace_back(0, "Asset #" + std::to_string(id));
        const int page = std::max(1, (body - 89) / 22);
        browser.linksScroll = std::min(browser.linksScroll, std::max(0, int(links.size()) - page));
        for (int i = 0; i < page && i + browser.linksScroll < int(links.size()); ++i)
        {
            const auto& [linked, label] = links[std::size_t(i + browser.linksScroll)];
            const Rect line{x, y + 88 + 22 * i, span, 22};
            c.Text(line, label, linked ? Mint : Subtle, 12);
            if (linked)
                Zone(line, Action::BrowseLink, label, linked);
        }
        Scrollbar(c, {info, y + 88, w - info, body - 88}, browser.linksScroll, page, int(links.size()));
    }
}
