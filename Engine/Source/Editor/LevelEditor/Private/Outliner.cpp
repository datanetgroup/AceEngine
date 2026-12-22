#include <LevelEditor/Outliner.h>

#include <algorithm>
#include <cctype>
#include <sstream>

namespace Ace::Edit
{
    namespace
    {
        std::string Lower(std::string text)
        {
            std::ranges::transform(text, text.begin(), [](unsigned char ch) { return char(std::tolower(ch)); });
            return text;
        }

        std::string Types(const Scene::Map& scene, Id prefab)
        {
            auto text = scene.prefabNames.at(prefab);
            for (const auto& part : scene.library.at(prefab).components)
            {
                if (const auto* object = std::get_if<Reflect::Object>(&part.data))
                    text += " " + object->Describe().name + " " + object->Describe().display;
                else if (std::holds_alternative<Scene::Mesh>(part.data))
                    text += " mesh";
                else if (std::holds_alternative<Scene::Light>(part.data))
                    text += " light";
                else if (std::holds_alternative<Scene::Camera>(part.data))
                    text += " camera";
                else if (const auto* box = std::get_if<Scene::Volume>(&part.data))
                    text += box->trigger ? " trigger" : " volume";
            }
            return Lower(text);
        }

        struct Query
        {
            std::vector<std::string> terms;
            std::map<Id, std::string> types;

            explicit Query(const std::string& filter)
            {
                std::istringstream input(Lower(filter));
                for (std::string word; input >> word;)
                    terms.push_back(word);
            }

            bool Matches(const Document& doc, const OutlineRow& row, Id prefab)
            {
                if (terms.empty())
                    return true;
                const auto& scene = doc.Map();
                const auto& info = scene.Info(row.actor);
                const auto has = [](const std::string& text, const std::string& word) {
                    return Lower(text).find(word) != std::string::npos;
                };
                for (const auto& term : terms)
                {
                    const auto split = term.find(':');
                    const auto key = split == term.npos ? "" : term.substr(0, split);
                    const auto value = split == term.npos ? term : term.substr(split + 1);
                    if (key == "state")
                    {
                        if (value == (info.hidden ? "hidden" : "visible")
                            || value == (info.locked ? "locked" : "unlocked")
                            || (value == "selected" && doc.Selected().contains(row.actor))
                            || (value == "grouped" && !info.group.empty()))
                            continue;
                    }
                    else if (key == "type")
                    {
                        auto [it, fresh] = types.try_emplace(prefab);
                        if (fresh)
                            it->second = Types(scene, prefab);
                        if (it->second.find(value) != std::string::npos)
                            continue;
                    }
                    else if ((key == "folder" && has(row.folder, value)) || (key == "group" && has(info.group, value))
                        || ((key.empty() || key == "name") && has(row.name, value)))
                        continue;
                    return false;
                }
                return true;
            }
        };

        struct Folder
        {
            std::map<std::string, Folder> folders;
            std::vector<Id> actors;

            Folder& Get(const std::string& path)
            {
                auto* item = this;
                std::istringstream names(path);
                for (std::string name; std::getline(names, name, '/');)
                    item = &item->folders[name];
                return *item;
            }
        };
    }

    std::vector<OutlineRow> Outliner::Rows(const Document& doc, const std::string& filter) const
    {
        Query query(filter);
        const auto& scene = doc.Map();
        Folder root;
        struct Node { Id prefab{}; std::vector<Id> children; };
        std::map<Id, Node> nodes;
        for (const auto& item : scene.level.placements)
        {
            nodes[item.id].prefab = item.prefab;
            if (item.parent)
                nodes[item.parent].children.push_back(item.id);
            else
                root.Get(scene.Info(item.id).folder).actors.push_back(item.id);
        }
        std::vector<OutlineRow> rows;
        const bool search = !query.terms.empty();
        const auto visit = [&](auto&& recurse, const Folder& folder, const std::string& path, int depth) -> void {
            for (const auto& [name, next] : folder.folders)
            {
                const auto child = path.empty() ? name : path + "/" + name;
                const bool open = search || !closed.contains(child);
                rows.push_back({0, name, child, depth, true, open, !search});
                if (open)
                    recurse(recurse, next, child, depth + 1);
            }
            std::vector<std::pair<Id, int>> stack;
            for (auto it = folder.actors.rbegin(); it != folder.actors.rend(); ++it)
                stack.emplace_back(*it, depth);
            while (!stack.empty())
            {
                const auto [id, level] = stack.back();
                stack.pop_back();
                const auto& node = nodes.at(id);
                const auto name = scene.actorNames.find(id);
                const auto label = name == scene.actorNames.end()
                    ? scene.prefabNames.at(node.prefab) + " " + std::to_string(id) : name->second;
                const bool open = search || !folded.contains(id);
                auto& row = rows.emplace_back(OutlineRow{id, label, path, level, !node.children.empty(), open, true});
                row.match = query.Matches(doc, row, node.prefab);
                if (open)
                    for (auto it = node.children.rbegin(); it != node.children.rend(); ++it)
                        stack.emplace_back(*it, level + 1);
            }
        };
        visit(visit, root, {}, 0);
        if (search)
        {
            // Preserve a matching actor's ancestors as dimmed context, without
            // expanding unrelated siblings or changing the saved fold state.
            std::vector<OutlineRow> filtered;
            int parent = -1;
            for (auto it = rows.rbegin(); it != rows.rend(); ++it)
                if (it->match || it->depth == parent)
                {
                    parent = it->depth - 1;
                    filtered.push_back(std::move(*it));
                }
            std::ranges::reverse(filtered);
            return filtered;
        }
        return rows;
    }
}
