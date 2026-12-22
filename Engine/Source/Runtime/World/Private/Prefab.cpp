#include <World/Prefab.h>
#include <World/Fields.h>

#include <algorithm>
#include <charconv>
#include <iomanip>
#include <limits>
#include <locale>
#include <numbers>
#include <sstream>
#include <stdexcept>

namespace Ace::Scene
{
    namespace
    {
        std::string FieldTag(const Reflect::Value& value)
        {
            constexpr const char* names[]{"bool", "int", "float", "text", "object", "asset"};
            return names[value.index()];
        }

        void Require(bool valid, const std::string& message)
        {
            if (!valid)
                throw std::runtime_error(message);
        }

        std::string Word(std::istream& in)
        {
            std::string result;
            Require(bool(in >> result), "Expected scene token");
            return result;
        }

        void Expect(std::istream& in, const std::string& token)
        {
            Require(Word(in) == token, "Expected " + token);
        }

        template<class T>
        T Number(std::istream& in)
        {
            const auto text = Word(in);
            T value{};
            const auto end = text.data() + text.size();
            const auto [pos, error] = std::from_chars(text.data(), end, value);
            Require(error == std::errc{} && pos == end, "Invalid scene number " + text);
            return value;
        }

        unsigned Count(std::istream& in)
        {
            const auto count = Number<unsigned>(in);
            Require(count <= 100000, "Oversized scene");
            return count;
        }

        void End(std::istream& in)
        {
            Expect(in, "end");
            in >> std::ws;
            Require(in.eof() && !in.bad(), "Trailing scene data");
        }

        std::string Quoted(std::istream& input)
        {
            std::string text;
            input >> std::ws;
            Require(input.peek() == '"' && bool(input >> std::quoted(text)) && text.size() <= 65536
                && text.find_first_of("\r\n") == text.npos, "Expected single-line quoted field");
            return text;
        }

        Vec3 Vector(std::istream& input)
        {
            return {Number<float>(input), Number<float>(input), Number<float>(input)};
        }

        Transform Pose(std::istream& input)
        {
            const auto key = Word(input);
            if (key == "identity")
                return {};
            if (key == "pose")
            {
                const auto position = Vector(input);
                const auto degrees = Vector(input);
                return Transform::Local(position, degrees * (std::numbers::pi_v<float> / 180.f), Vector(input));
            }
            Require(key == "basis", "Expected identity, pose or basis");
            Transform result{Vector(input), Vector(input), Vector(input), Vector(input)};
            result.Validate();
            return result;
        }

        void WritePose(std::ostream& output, const Transform& transform)
        {
            output << "basis";
            for (auto v : {transform.x, transform.y, transform.z, transform.position})
                output << ' ' << v.x << ' ' << v.y << ' ' << v.z;
        }

        Component& Part(std::vector<Component>& components, Id id)
        {
            const auto item = std::ranges::find(components, id, &Component::id);
            Require(item != components.end(), "Missing component " + std::to_string(id));
            return *item;
        }

        void CheckSaved(const Reflect::Type& type, Reflect::Id field)
        {
            const auto& fields = type.properties;
            const auto found = std::ranges::find_if(fields, [field](const auto& p) { return p.info.id == field; });
            Require(found != fields.end() && found->info.edit && found->info.save, "Field cannot be saved on a prefab");
        }

        Component ReadPart(std::istream& in, const Reflect::Registry& registry, unsigned version)
        {
            Expect(in, "part");
            Component part;
            part.id = Number<Id>(in);
            part.parent = Number<Id>(in);
            const auto group = Word(in);
            if (group == "Input")
                part.group = Group::Input;
            else if (group == "Simulation")
                part.group = Group::Simulation;
            else
                Require(group == "Presentation", "Invalid tick group");
            part.local = Pose(in);
            const auto kind = Word(in);
            if (kind == "mesh")
                part.data = Mesh{Number<Id>(in), Number<std::uint32_t>(in)};
            else if (kind == "camera")
                part.data = Camera{Number<float>(in), Number<float>(in), Number<float>(in)};
            else if (kind == "light")
                part.data = Light{Number<std::uint32_t>(in), Number<float>(in)};
            else if (version >= 2 && (kind == "volume" || kind == "trigger"))
            {
                const auto size = Vector(in);
                const auto enabled = Number<unsigned>(in);
                Require(enabled <= 1, "Invalid box enabled flag");
                part.data = Volume{size, kind == "trigger", enabled != 0};
            }
            else
            {
                Require(kind == "object", "Unknown component " + kind);
                auto object = registry.Create(Number<Reflect::Id>(in));
                std::map<Reflect::Id, bool> seen;
                for (auto count = Count(in); count; --count)
                {
                    Expect(in, "value");
                    const auto id = Number<Reflect::Id>(in);
                    Require(seen.emplace(id, true).second, "Duplicate prefab field");
                    CheckSaved(object.Describe(), id);
                    const auto example = object.Get(id);
                    Require(Word(in) == FieldTag(example), "Incompatible prefab field");
                    object.Set(id, Reflect::Parse(example, Quoted(in)));
                }
                part.data = std::move(object);
            }
            return part;
        }

        void WritePart(std::ostream& out, const Component& part)
        {
            const char* group = part.group == Group::Input ? "Input" :
                part.group == Group::Simulation ? "Simulation" : "Presentation";
            out << "part " << part.id << ' ' << part.parent << ' ' << group << ' ';
            WritePose(out, part.local);
            if (const auto* mesh = std::get_if<Mesh>(&part.data))
                out << " mesh " << mesh->asset << ' ' << mesh->color << '\n';
            else if (const auto* light = std::get_if<Light>(&part.data))
                out << " light " << light->color << ' ' << light->intensity << '\n';
            else if (const auto* box = std::get_if<Volume>(&part.data))
                out << (box->trigger ? " trigger " : " volume ") << box->size.x << ' ' << box->size.y << ' '
                    << box->size.z << ' ' << box->enabled << '\n';
            else if (const auto* camera = std::get_if<Camera>(&part.data))
                out << " camera " << camera->verticalDegrees << ' ' << camera->nearMeters << ' ' << camera->farMeters << '\n';
            else
            {
                const auto& object = std::get<Reflect::Object>(part.data);
                const auto& type = object.Describe();
                const auto count = std::ranges::count_if(type.properties, [](const auto& p) { return p.info.edit && p.info.save; });
                out << " object " << type.id << ' ' << count << '\n';
                for (const auto& property : type.properties)
                    if (property.info.edit && property.info.save)
                    {
                        const auto value = object.Get(property.info.id);
                        out << "value " << property.info.id << ' ' << FieldTag(value)
                            << ' ' << std::quoted(Reflect::Format(value)) << '\n';
                    }
            }
        }

        Placement& Find(std::vector<Placement>& placements, Id id)
        {
            const auto result = std::ranges::find(placements, id, &Placement::id);
            Require(result != placements.end(), "Unknown placement " + std::to_string(id));
            return *result;
        }

        const Prefab& Source(const Library& library, const Placement& item)
        {
            const auto entry = library.find(item.prefab);
            Require(entry != library.end() && entry->second.id == item.prefab, "Missing prefab " + std::to_string(item.prefab));
            Require(item.revision && entry->second.revision >= item.revision, "Prefab revision is older than its instance");
            return entry->second;
        }

        void ValidateLevel(const Level& level)
        {
            CookedLevel shape{level.id, {}};
            for (const auto& item : level.placements)
            {
                Require(item.prefab && item.revision, "Invalid prefab reference");
                shape.actors.push_back({item.id, item.parent, item.target, item.local, {}});
            }
            shape.Validate();
        }
    }

    Prefab Prefab::Load(std::istream& input, const Reflect::Registry& registry)
    {
        Expect(input, "AcePrefab");
        const auto version = Number<unsigned>(input);
        Require(version == 1 || version == 2, "Unsupported prefab version");
        Prefab result{Number<Id>(input), Number<unsigned>(input), {}};
        for (auto count = Count(input); count; --count)
            result.components.push_back(ReadPart(input, registry, version));
        End(input);
        result.Validate();
        return result;
    }

    void Prefab::Validate() const
    {
        Require(id && revision && !components.empty(), "Invalid prefab identity or empty component list");
        CookedLevel{1, {{1, 0, 0, {}, components}}}.Validate();
    }

    void Prefab::Save(std::ostream& output) const
    {
        Validate();
        std::ostringstream data;
        data.imbue(std::locale::classic());
        data.precision(std::numeric_limits<float>::max_digits10);
        const auto boxes = std::ranges::any_of(components, [](const Component& part) {
            return std::holds_alternative<Volume>(part.data);
        });
        data << (boxes ? "AcePrefab 2 " : "AcePrefab 1 ") << id << ' ' << revision << ' ' << components.size() << '\n';
        for (const auto& part : components)
            WritePart(data, part);
        Require(bool(output << data.str() << "end\n"), "Prefab write failed");
    }

    Level Level::Load(std::istream& input)
    {
        Expect(input, "AceLevel");
        Expect(input, "1");
        Level level{Number<Id>(input), {}};
        for (auto count = Count(input); count; --count)
        {
            Expect(input, "place");
            Placement item;
            item.id = Number<Id>(input);
            item.parent = Number<Id>(input);
            item.target = Number<Id>(input);
            item.prefab = Number<Id>(input);
            item.revision = Number<unsigned>(input);
            item.local = Pose(input);
            for (auto patches = Count(input); patches; --patches)
            {
                Expect(input, "set");
                const FieldKey key{Number<Id>(input), Number<Reflect::Id>(input)};
                Override change{Number<Reflect::Id>(input), Word(input), Quoted(input)};
                Require(item.changes.emplace(key, std::move(change)).second, "Duplicate override");
            }
            level.placements.push_back(std::move(item));
        }
        End(input);
        ValidateLevel(level);
        return level;
    }

    void Level::Save(std::ostream& output) const
    {
        ValidateLevel(*this);
        std::ostringstream data;
        data.imbue(std::locale::classic());
        data.precision(std::numeric_limits<float>::max_digits10);
        data << "AceLevel 1 " << id << ' ' << placements.size() << '\n';
        for (const auto& item : placements)
        {
            data << "place " << item.id << ' ' << item.parent << ' ' << item.target << ' ' << item.prefab
                 << ' ' << item.revision << ' ';
            WritePose(data, item.local);
            data << ' ' << item.changes.size() << '\n';
            for (const auto& [key, change] : item.changes)
                data << "set " << key.first << ' ' << key.second << ' ' << change.type << ' '
                     << change.tag << ' ' << std::quoted(change.text) << '\n';
        }
        Require(bool(output << data.str() << "end\n"), "Level write failed");
    }

    void Level::Set(const Library& library, Id actor, Id component, Reflect::Id field, Reflect::Value value)
    {
        auto& item = Find(placements, actor);
        auto defaults = Source(library, item).components;
        auto& part = Part(defaults, component);
        const auto& type = DescribePart(part);
        CheckSaved(type, field);
        WriteField(part, field, value);
        item.changes.insert_or_assign({component, field},
            Override{type.id, FieldTag(value), Reflect::Format(value)});
    }

    void Level::Reset(Id actor, Id component, Reflect::Id field)
    {
        Find(placements, actor).changes.erase({component, field});
    }

    CookedLevel Level::Bake(const Library& library) const
    {
        ValidateLevel(*this);
        CookedLevel result{id, {}};
        for (const auto& item : placements)
        {
            const auto& prefab = Source(library, item);
            Actor actor{item.id, item.parent, item.target, item.local, prefab.components};
            for (const auto& [key, change] : item.changes)
            {
                try
                {
                    auto& part = Part(actor.components, key.first);
                    const auto& type = DescribePart(part);
                    Require(type.id == change.type, "Component type changed");
                    CheckSaved(type, key.second);
                    const auto example = ReadField(part, key.second);
                    Require(FieldTag(example) == change.tag, "Field type changed");
                    WriteField(part, key.second, Reflect::Parse(example, change.text));
                }
                catch (const std::exception& error)
                {
                    throw std::runtime_error("Prefab " + std::to_string(prefab.id) + " revision "
                        + std::to_string(prefab.revision) + ", actor " + std::to_string(actor.id) + ", part "
                        + std::to_string(key.first) + ", field " + std::to_string(key.second) + ": " + error.what());
                }
            }
            result.actors.push_back(std::move(actor));
        }
        result.Validate();
        return result;
    }
}
