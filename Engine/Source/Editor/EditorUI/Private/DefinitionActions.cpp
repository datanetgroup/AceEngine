#include "Workspace.h"

#include <algorithm>
#include <cmath>
#include <stdexcept>

namespace Ace::Edit
{
    namespace
    {
        Key AvailableKey(const auto& entries)
        {
            Key key = 1;
            while (entries.contains(key))
                ++key;
            return key;
        }

        std::string FreshName(const auto& entries, const std::string& base)
        {
            for (unsigned i = 1;; ++i)
            {
                const auto name = base + " " + std::to_string(i);
                if (std::ranges::none_of(entries, [&](const auto& pair) {
                    return AssetsUI::Fold(pair.second.name) == AssetsUI::Fold(name);
                }))
                    return name;
            }
        }

        Key SelectedState(const AssetsUI::Definition& item, Key selected)
        {
            if (item.kind == AssetsUI::Kind::StateTree)
                return std::ranges::find(item.tree.states, selected, &AI::State::id) == item.tree.states.end()
                    ? item.tree.states.front().id : selected;
            return item.motion.states.contains(selected) ? selected : item.motion.entry;
        }

        void Publish(AssetsUI::Definitions& library, const AssetsUI::Definition& item)
        {
            auto draft = library;
            draft.Update(item);
            draft.Save();
            library = std::move(draft);
        }
    }

    void Workspace::OpenDefinition(Id id)
    {
        const auto& item = created.library.At(id);
        definition = {};
        definition.id = id;
        definition.fit = true;
        definition.node = definition.current = SelectedState(item, 0);
        if (!document->Selected().empty())
            definition.origin = *document->Selected().begin();
        canvasFocus = false;
        Log("Editing " + item.name + ". Changes save automatically.");
    }

    void Workspace::SaveDefinition(AssetsUI::Definition item)
    {
        const auto before = created.library.At(definition.id);
        if (item == before)
            return;
        Publish(created.library, item);
        definition.undo.push_back(before);
        if (definition.undo.size() > 100)
            definition.undo.pop_front();
        definition.redo.clear();
        if (!item.motion.states.contains(definition.current))
            definition.current = item.motion.entry;
        definition.node = SelectedState(item, definition.node);
        Log("Saved " + item.name);
    }

    void Workspace::RestoreDefinition(bool redo)
    {
        auto& from = redo ? definition.redo : definition.undo;
        auto& to = redo ? definition.undo : definition.redo;
        if (from.empty())
            return;
        const auto before = created.library.At(definition.id);
        Publish(created.library, from.back());
        to.push_back(before);
        definition.current = from.back().motion.entry;
        definition.node = SelectedState(from.back(), definition.node);
        definition.fit = from.back().kind == AssetsUI::Kind::StateTree;
        definition.scroll = 0;
        from.pop_back();
        Log(std::string(redo ? "Redid" : "Undid") + " an edit to " + before.name);
    }

    void Workspace::ApplyRecord()
    {
        const auto& item = created.library.At(created.record);
        if (item.kind != AssetsUI::Kind::Data)
            throw std::invalid_argument("Select a Data Asset to apply");
        std::map<std::string, Reflect::Value> values;
        for (const auto& [key, field] : item.fields)
            values.emplace(field.name, field.value);
        const auto count = document->ApplyData(values);
        AfterEdit();
        Log("Applied " + std::to_string(count) + " values from " + item.name + " to the level selection");
    }

    void Workspace::DefinitionAction(Action action, Id value)
    {
        if (action >= Action::AIEdit)
            return AIAction(action, value);
        if (!definition.id)
            return;
        auto item = created.library.At(definition.id);
        auto& motion = item.motion;
        const auto key = Key(value);
        const auto begin = [&](const std::string& initial) { Begin({{}, action, value, {}}, initial); };
        switch (action)
        {
        case Action::DefinitionBack:
            pressed.reset();
            if (parentTree)
            {
                definition = std::move(*parentTree);
                parentTree.reset();
                PickCreated(false, definition.id, true);
                Log("Back to " + created.library.At(definition.id).name);
                return;
            }
            definition = {};
            created.reveal = true;
            Log("Back to Assets");
            return;
        case Action::DefinitionUndo: RestoreDefinition(false); return;
        case Action::DefinitionRedo: RestoreDefinition(true); return;
        case Action::DefinitionSave:
            created.library.Save();
            Log("Saved and validated " + item.name);
            return;
        case Action::AddField:
        {
            const auto id = AvailableKey(item.fields);
            const auto label = FreshName(item.fields, "Field");
            item.fields.emplace(id, AssetsUI::Field{label, AssetsUI::DefaultField(unsigned(value))});
            const int index = int(std::distance(item.fields.begin(), item.fields.find(id)));
            SaveDefinition(std::move(item));
            definition.scroll = index;
            Begin({{}, Action::FieldName, id, {}}, label);
            return;
        }
        case Action::FieldName: begin(item.fields.at(key).name); return;
        case Action::FieldValue:
        {
            auto& field = item.fields.at(key);
            if (auto* flag = std::get_if<bool>(&field.value))
                *flag = !*flag;
            else
                return begin(Reflect::Format(field.value));
            break;
        }
        case Action::RemoveField: item.fields.erase(key); break;
        case Action::StateFrame: definition.fit = true; return;
        case Action::StateName: begin(motion.states.at(key).name); return;
        case Action::StateEntry: motion.entry = definition.node; break;
        case Action::RemoveState: motion.Remove(definition.node); break;
        case Action::AddState:
        {
            const auto id = AvailableKey(motion.states);
            const auto point = definition.area.Has(down) ? down : definition.area.Center();
            auto local = definition.view.Local({point.x - definition.area.x, point.y - definition.area.y});
            local.x -= 86;
            local.y -= 38;
            while (std::ranges::any_of(motion.states, [&](const auto& pair) {
                return std::abs(pair.second.x - local.x) < 190 && std::abs(pair.second.y - local.y) < 95;
            }))
                local.y += 120;
            const auto name = FreshName(motion.states, "State");
            motion.states.emplace(id, AssetsUI::State{name, local.x, local.y});
            SaveDefinition(std::move(item));
            definition.node = id;
            definition.fit = !definition.area.Has(down);
            definition.scroll = 0;
            Begin({{}, Action::StateName, id, {}}, name);
            return;
        }
        case Action::StateSpeed: begin(Reflect::Format(definition.speed)); return;
        case Action::StateReset: definition.current = motion.entry; return;
        case Action::StateStep:
            definition.current = motion.Step(definition.current, definition.speed);
            Log("Previewing " + motion.states.at(definition.current).name);
            return;
        case Action::LinkTest:
            motion.links.at(value).below = !motion.links.at(value).below;
            break;
        case Action::LinkSpeed: begin(Reflect::Format(motion.links.at(value).speed)); return;
        case Action::RemoveLink:
            if (value >= motion.links.size())
                return;
            motion.links.erase(motion.links.begin() + std::ptrdiff_t(value));
            break;
        default: return;
        }
        SaveDefinition(std::move(item));
    }

    void Workspace::DefinitionCommit(Action action, Id value)
    {
        if (action >= Action::AIEdit)
            return AICommit(action, value);
        auto item = created.library.At(definition.id);
        const auto key = Key(value);
        const auto number = [&] { return std::get<float>(Reflect::Parse(0.f, text)); };
        switch (action)
        {
        case Action::FieldName: item.fields.at(key).name = text; break;
        case Action::FieldValue:
        {
            auto& field = item.fields.at(key);
            field.value = Reflect::Parse(field.value, text);
            break;
        }
        case Action::StateName: item.motion.states.at(key).name = text; break;
        case Action::StateSpeed:
        {
            const auto speed = number();
            if (!std::isfinite(speed) || speed < 0 || speed > 1000)
                throw std::invalid_argument("Use a preview speed from 0 to 1000");
            definition.speed = speed;
            return;
        }
        case Action::LinkSpeed: item.motion.links.at(value).speed = number(); break;
        default: return;
        }
        SaveDefinition(std::move(item));
    }

    void Workspace::StateRelease(const Button& button, Point point)
    {
        auto item = created.library.At(definition.id);
        const int dx = point.x - down.x, dy = point.y - down.y;
        if (button.action == Action::StatePan)
        {
            definition.view.pan.x += dx;
            definition.view.pan.y += dy;
            return;
        }
        if (button.action == Action::StateNode && std::abs(dx) + std::abs(dy) > 3)
        {
            auto& node = item.motion.states.at(Key(button.value));
            node.x += int(std::lround(float(dx) / definition.view.zoom));
            node.y += int(std::lround(float(dy) / definition.view.zoom));
        }
        if (button.action == Action::StatePort)
        {
            const auto hit = Hit(point);
            if (hit.action != Action::StateNode)
                return;
            const auto from = Key(button.value), to = Key(hit.value);
            item.motion.Connect({from, to, .1f, false});
            definition.node = from;
            definition.scroll = int(item.motion.links.size());
        }
        SaveDefinition(std::move(item));
    }
}
