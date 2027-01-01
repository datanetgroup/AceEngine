#include <AssetEditor/Definitions.h>

#include <AssetTools/Cook.h>
#include <Core/Path.h>

#include <algorithm>
#include <cmath>
#include <fstream>
#include <iomanip>
#include <random>
#include <set>
#include <sstream>
#include <stdexcept>

namespace Ace::Edit::AssetsUI
{
    namespace
    {
        namespace fs = std::filesystem;
        constexpr std::size_t MaxBytes = 16 * 1024 * 1024;

        void Require(bool valid, const char* error)
        {
            if (!valid)
                throw std::invalid_argument(error);
        }

        std::string ReadFile(const fs::path& file)
        {
            if (!fs::exists(file))
                return {};
            Require(fs::is_regular_file(file) && !fs::is_symlink(file), "Invalid asset definitions file");
            std::ifstream input(file, std::ios::binary | std::ios::ate);
            const auto size = input.tellg();
            Require(size > 0 && size <= std::streamoff(MaxBytes), "Invalid asset definitions size");
            std::string text(static_cast<std::size_t>(size), '\0');
            input.seekg(0);
            Require(bool(input.read(text.data(), size)), "Cannot read asset definitions");
            return text;
        }

        void Read(std::istream& input, const char* label, auto&&... values)
        {
            std::string key;
            Require(bool(input >> key) && key == label && bool((input >> ... >> values)), "Malformed asset definition");
        }
    }

    Reflect::Value DefaultField(unsigned type)
    {
        switch (type)
        {
        case 0: return false;
        case 1: return 0;
        case 2: return 0.f;
        case 3: return std::string{};
        default: throw std::invalid_argument("Unknown data field type");
        }
    }

    const char* FieldType(const Reflect::Value& value)
    {
        constexpr std::array names{"Bool", "Int", "Float", "Text"};
        return names.at(value.index());
    }

    Key Motion::Step(Key current, float speed) const
    {
        Require(std::isfinite(speed) && speed >= 0 && states.contains(current), "Invalid motion preview input");
        for (const auto& link : links)
            if (link.from == current && (speed < link.speed) == link.below)
                return link.to;
        return current;
    }

    void Motion::Connect(Transition transition)
    {
        const GraphCanvas::Schema schema(GraphCanvas::Rule::Transition);
        schema.Connect({transition.from, 0, "State", true}, {transition.to, 1, "State", false});
        auto draft = *this;
        draft.links.push_back(transition);
        draft.Validate();
        *this = std::move(draft);
    }

    void Motion::Remove(Key key)
    {
        Require(key != entry, "Choose another entry state before removing this one");
        states.erase(key);
        std::erase_if(links, [key](const auto& link) { return link.from == key || link.to == key; });
    }

    void Motion::Validate() const
    {
        Require(states.size() <= 64 && links.size() <= 256 && states.contains(entry), "Expected an entry state");
        std::set<std::string> names;
        for (const auto& [key, state] : states)
        {
            Require(key && key <= 65535 && state.x >= -10000 && state.x <= 10000 &&
                state.y >= -10000 && state.y <= 10000, "Invalid state location or key");
            Require(names.insert(Fold(LogicalPath({}, state.name))).second, "Duplicate state name");
        }
        std::set<std::pair<Key, Key>> seen;
        for (const auto& link : links)
        {
            Require(link.from != link.to && states.contains(link.from) && states.contains(link.to) &&
                seen.emplace(link.from, link.to).second, "Invalid or duplicate transition");
            Require(std::isfinite(link.speed) && link.speed >= 0 && link.speed <= 1000, "Expected speed from 0 to 1000");
        }
    }

    void Definition::Validate() const
    {
        Require(id && !Describe(kind).placeable, "Invalid asset identity");
        LogicalPath(folder, name);
        if (kind != Kind::Query)
            Require(query == AI::Query{}, "Unexpected query options");
        if (kind != Kind::StateTree)
            Require(!blackboard && !environment && tree == AI::StateTree{}, "Unexpected State Tree data");
        if (kind == Kind::StateTree || kind == Kind::Query)
        {
            Require(fields.empty() && motion == Motion{}, "Unexpected AI asset fields");
            if (kind == Kind::StateTree)
                Require(blackboard && environment && !tree.states.empty(), "Missing State Tree dependencies");
            else
                query.Validate();
            return;
        }
        if (kind == Kind::Animation)
        {
            Require(fields.empty(), "Unexpected motion fields");
            motion.Validate();
            return;
        }
        Require(motion == Motion{} && fields.size() <= 128, "Invalid data record");
        std::set<std::string> names;
        for (const auto& [key, field] : fields)
        {
            Require(key && key <= 65535 && names.insert(Fold(LogicalPath({}, field.name))).second,
                "Invalid or duplicate field name");
            const auto value = Reflect::Format(field.value);
            Require(field.value.index() < 4 && value.size() <= 1024 &&
                std::ranges::none_of(value, [](unsigned char ch) { return ch < 32; }), "Invalid data value");
        }
    }

    void Definitions::Validate() const
    {
        Require(assets.size() <= 4096, "Too many asset definitions");
        std::set<std::string> paths;
        for (const auto& [id, item] : assets)
        {
            item.Validate();
            if (item.kind == Kind::StateTree)
                Plan(id);
            Require(item.id == id && paths.insert(Fold(LogicalPath(item.folder, item.name))).second,
                "An asset with this name already exists here");
        }
    }

    Definitions Definitions::Open(const fs::path& project)
    {
        Definitions result;
        result.file = project / "Content/Assets/Definitions.aceassets";
        Require(!project.empty() && Within(result.file, project), "Definitions must stay inside the project");
        result.original = ReadFile(result.file);
        if (result.original.empty())
            return result;
        std::istringstream input(result.original);
        unsigned version{}, count{};
        Read(input, "AceDefinitions", version, count);
        Require((version == 1 || version == 2) && count <= 4096, "Unknown asset definitions format");
        for (unsigned i = 0; i < count; ++i)
        {
            Definition item;
            std::string type;
            unsigned fields{}, states{}, transitions{};
            Read(input, "asset", item.id, type, std::quoted(item.folder), std::quoted(item.name), fields,
                item.motion.entry, states, transitions);
            item.kind = ParseKind(type);
            Require(version == 2 || !IsAI(item.kind), "AI assets require version 2 definitions");
            Require(fields <= 128 && states <= 64 && transitions <= 256, "Oversized definition");
            Key key{};
            for (unsigned j = 0; j < fields; ++j)
            {
                Field field;
                std::string value;
                unsigned tag{};
                Read(input, "field", key, tag, std::quoted(field.name), std::quoted(value));
                field.value = Reflect::Parse(DefaultField(tag), value);
                Require(item.fields.emplace(key, std::move(field)).second, "Duplicate field key");
            }
            for (unsigned j = 0; j < states; ++j)
            {
                State state;
                Read(input, "state", key, state.x, state.y, std::quoted(state.name));
                Require(item.motion.states.emplace(key, std::move(state)).second, "Duplicate state key");
            }
            for (unsigned j = 0; j < transitions; ++j)
            {
                Transition link;
                Read(input, "transition", link.from, link.to, link.speed, link.below);
                item.motion.links.push_back(link);
            }
            if (item.kind == Kind::Query)
                item.query = AI::Query::Read(input);
            if (item.kind == Kind::StateTree)
            {
                Read(input, "bindings", item.blackboard, item.environment);
                item.tree = AI::StateTree::Read(input);
            }
            const auto id = item.id;
            Require(result.assets.emplace(id, std::move(item)).second, "Duplicate asset identity");
        }
        std::string end;
        Require(bool(input >> end) && end == "end" && (input >> std::ws).eof(), "Unexpected asset data");
        result.Validate();
        return result;
    }

    Id Definitions::Create(Kind kind, std::string folder, std::string name)
    {
        Definition item;
        item.kind = kind;
        item.folder = std::move(folder);
        item.name = std::move(name);
        if (kind == Kind::Data)
            item.fields.emplace(1, Field{"Move speed", 5.f});
        else if (kind == Kind::Blackboard)
            item.fields.emplace(1, Field{"Can follow", true});
        else if (kind == Kind::StateTree)
        {
            // Publish all three assets together or leave the library untouched.
            auto draft = *this;
            const auto companion = [&](Kind type, const std::string& suffix) {
                for (unsigned index = 1;; ++index)
                {
                    const auto tail = suffix + (index == 1 ? "" : " " + std::to_string(index));
                    const auto label = item.name.substr(0, 48 - tail.size()) + tail;
                    const auto path = Fold(LogicalPath(item.folder, label));
                    if (Fold(LogicalPath(item.folder, item.name)) != path && std::ranges::none_of(draft.assets,
                        [&](const auto& pair) { return Fold(LogicalPath(pair.second.folder, pair.second.name)) == path; }))
                        return draft.Create(type, item.folder, label);
                }
            };
            item.blackboard = companion(Kind::Blackboard, " Memory");
            item.environment = companion(Kind::Query, " Targets");
            item.tree = AI::StateTree::Guard();
            const auto id = draft.Insert(std::move(item));
            *this = std::move(draft);
            return id;
        }
        else if (kind == Kind::Animation)
        {
            item.motion.entry = 1;
            item.motion.states = {{1, {"Idle", 0, 0}}, {2, {"Walk", 320, 0}}};
            item.motion.Connect({1, 2, .1f, false});
            item.motion.Connect({2, 1, .1f, true});
        }
        return Insert(std::move(item));
    }

    Id Definitions::Insert(Definition item)
    {
        std::random_device random;
        do { item.id = (Id(random()) << 32) | Id(random()); } while (!item.id || assets.contains(item.id));
        item.Validate();
        const auto id = item.id;
        assets.emplace(id, std::move(item));
        try { Validate(); }
        catch (...) { assets.erase(id); throw; }
        return id;
    }

    void Definitions::Update(Definition item)
    {
        auto& current = assets.at(item.id);
        Require(current.kind == item.kind, "Asset kind cannot change");
        std::swap(current, item);
        try { Validate(); }
        catch (...) { std::swap(current, item); throw; }
    }

    void Definitions::Remove(Id id)
    {
        for (const auto& [key, entry] : assets)
            if (id && (entry.blackboard == id || entry.environment == id))
                throw std::invalid_argument("Used by State Tree " + entry.name);
        Require(assets.erase(id) == 1, "Unknown asset");
    }

    AI::Program Definitions::Plan(Id id) const
    {
        Require(assets.contains(id) && At(id).kind == Kind::StateTree, "Missing State Tree");
        const auto& item = At(id);
        Require(assets.contains(item.blackboard) && At(item.blackboard).kind == Kind::Blackboard,
            "Missing Blackboard");
        Require(assets.contains(item.environment) && At(item.environment).kind == Kind::Query,
            "Missing Environment Query");
        AI::Program program{At(item.blackboard).fields, item.tree, At(item.environment).query};
        try { program.Validate(); }
        catch (const std::exception& e) { throw std::invalid_argument(item.name + " - " + e.what()); }
        return program;
    }

    void Definitions::Save()
    {
        Validate();
        std::ostringstream out;
        const bool ai = std::ranges::any_of(assets, [](const auto& entry) { return IsAI(entry.second.kind); });
        out << std::setprecision(9) << "AceDefinitions " << (ai ? 2 : 1) << ' ' << assets.size() << '\n';
        for (const auto& [id, item] : assets)
        {
            const auto& m = item.motion;
            out << "asset " << id << ' ' << Describe(item.kind).key << ' ' << std::quoted(item.folder)
                << ' ' << std::quoted(item.name) << ' ' << item.fields.size() << ' ' << m.entry << ' '
                << m.states.size() << ' ' << m.links.size() << '\n';
            for (const auto& [key, field] : item.fields)
                out << "field " << key << ' ' << field.value.index() << ' ' << std::quoted(field.name)
                    << ' ' << std::quoted(Reflect::Format(field.value)) << '\n';
            for (const auto& [key, state] : m.states)
                out << "state " << key << ' ' << state.x << ' ' << state.y << ' ' << std::quoted(state.name) << '\n';
            for (const auto& link : m.links)
                out << "transition " << link.from << ' ' << link.to << ' ' << link.speed << ' ' << link.below << '\n';
            if (item.kind == Kind::Query)
                item.query.Write(out);
            if (item.kind == Kind::StateTree)
            {
                out << "bindings " << item.blackboard << ' ' << item.environment << '\n';
                item.tree.Write(out);
            }
            Require(out.view().size() < MaxBytes - 4, "Asset definitions exceed the size limit");
        }
        out << "end\n";
        Require(!file.empty() && Within(file, file.parent_path().parent_path().parent_path())
            && ReadFile(file) == original, "Definitions changed on disk. Reopen the project before saving.");
        if (auto text = out.str(); text != original)
        {
            AssetTools::Publish(file, Assets::Bytes(text.begin(), text.end()));
            original = std::move(text);
        }
    }
}
