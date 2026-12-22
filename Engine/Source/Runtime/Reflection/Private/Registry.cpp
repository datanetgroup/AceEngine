#include <Reflection/Registry.h>

#include <algorithm>
#include <cmath>
#include <set>
#include <utility>

namespace Ace::Reflect
{
    namespace
    {
        void Ensure(bool condition, const std::string& message)
        {
            if (!condition)
                throw std::runtime_error(message);
        }

        void BindId(std::map<std::uint64_t, std::uint64_t>& table, std::uint64_t id, std::uint64_t handle)
        {
            Ensure(id && handle && table.emplace(id, handle).second, "Invalid or duplicate reference " + std::to_string(id));
        }

        std::uint64_t Lookup(const std::map<std::uint64_t, std::uint64_t>& table, std::uint64_t id)
        {
            if (!id)
                return 0;
            const auto entry = table.find(id);
            Ensure(entry != table.end(), "Unresolved reference " + std::to_string(id));
            return entry->second;
        }

        void CheckValue(const Value& value, const Value& expected, const std::optional<Range>& range,
                        const std::string& name)
        {
            Ensure(value.index() == expected.index(), "Wrong value type for " + name);
            if (const auto* text = std::get_if<std::string>(&value))
                Ensure(text->size() <= 65536 && text->find_first_of("\r\n") == text->npos,
                    "Expected single-line text for " + name);
            if (const auto* number = std::get_if<float>(&value))
                Ensure(std::isfinite(*number), "Nonfinite value for " + name);
            if (range)
            {
                Ensure(std::isfinite(range->minimum) && std::isfinite(range->maximum)
                    && range->minimum <= range->maximum, "Invalid range for " + name);
                Ensure(std::holds_alternative<float>(value) || std::holds_alternative<int>(value),
                    "Range on nonnumeric property " + name);
                const double number = std::holds_alternative<float>(value) ?
                    double(std::get<float>(value)) : double(std::get<int>(value));
                Ensure(number >= range->minimum && number <= range->maximum, "Out of range for " + name);
            }
        }

        const Property& Accessible(const Type& type, Id id, Access access)
        {
            const auto field = std::ranges::find_if(type.properties, [&](const Property& item) { return item.info.id == id; });
            Ensure(field != type.properties.end(), "Unknown property " + std::to_string(id));
            Ensure(access == Access::Edit ? field->info.edit : field->info.script, "Access denied to " + field->info.name);
            return *field;
        }
    }

    void References::Bind(ObjectRef object) { BindId(objects, object.id, object.handle); }
    void References::Bind(AssetRef asset) { BindId(assets, asset.id, asset.handle); }

    Value References::Resolve(Value value) const
    {
        if (auto* object = std::get_if<ObjectRef>(&value))
            object->handle = Lookup(objects, object->id);
        if (auto* asset = std::get_if<AssetRef>(&value))
            asset->handle = Lookup(assets, asset->id);
        return value;
    }

    void Registry::Insert(Detail::Record record)
    {
        const auto& type = record.type;
        Ensure(type.id && type.version && !type.name.empty() && !records.contains(type.id),
            "Invalid or duplicate type " + type.name + " " + std::to_string(type.id));
        Ensure(std::ranges::none_of(records, [&](const auto& entry) { return entry.second->type.name == type.name; }),
            "Duplicate name " + type.name);
        std::set<Id> ids;
        std::set<std::string> names;
        const auto member = [&](Id id, const std::string& name) {
            Ensure(id && !name.empty() && ids.insert(id).second && names.insert(name).second,
                "Invalid or duplicate member " + type.name + "." + name);
        };
        for (const auto& property : type.properties)
        {
            const auto& info = property.info;
            member(info.id, info.name);
            if (info.previous)
                Ensure(info.save && ids.insert(info.previous).second, "Invalid alias for " + info.name);
            CheckValue(property.initial, property.initial, info.range, info.name);
            if (const auto* ref = std::get_if<ObjectRef>(&property.initial))
                Ensure(!ref->id && !ref->handle, "Object references must default to null");
            if (const auto* ref = std::get_if<AssetRef>(&property.initial))
                Ensure(!ref->id && !ref->handle, "Asset references must default to null");
        }
        for (const auto& function : type.functions)
            member(function.info.id, function.info.name);
        std::set<int> values;
        for (const auto& item : type.values)
            Ensure(!item.name.empty() && values.insert(item.value).second && names.insert(item.name).second,
                "Duplicate enumerator in " + type.name);
        Ensure(type.kind == Kind::Enum ? !type.values.empty() && !record.defaults.has_value() :
            record.defaults.has_value() && type.values.empty(), "Invalid type kind " + type.name);
        const auto id = type.id;
        records.emplace(id, std::make_shared<Detail::Record>(std::move(record)));
    }

    void Registry::RegisterEnum(Id id, unsigned version, std::string name, std::string display,
                                std::vector<Enumerator> values)
    {
        Insert({{id, version, Kind::Enum, std::move(name), std::move(display), {}, {}, std::move(values)}, {}, {}, {}});
    }

    const Type& Registry::Describe(Id id) const
    {
        const auto record = records.find(id);
        Ensure(record != records.end(), "Unknown type " + std::to_string(id));
        return record->second->type;
    }

    std::vector<Id> Registry::Types() const
    {
        std::vector<Id> result;
        for (const auto& entry : records)
            result.push_back(entry.first);
        return result;
    }

    Object Registry::Create(Id id) const
    {
        Ensure(Describe(id).kind != Kind::Enum, "Cannot instantiate an enum");
        return Object(records.at(id));
    }

    Value Object::Get(Id id, Access access) const
    {
        Accessible(record->type, id, access);
        return record->fields.at(id).get(state);
    }

    void Object::Assign(const Property& property, Value value, const References& references)
    {
        CheckValue(value, property.initial, property.info.range, property.info.name);
        record->fields.at(property.info.id).set(state, references.Resolve(std::move(value)));
    }

    void Object::Set(Id id, Value value, Access access, const References& references)
    {
        Assign(Accessible(record->type, id, access), std::move(value), references);
    }

    void Object::Call(Id id, std::span<const Value> arguments, const References& references)
    {
        const auto& functions = record->type.functions;
        const auto method = std::ranges::find_if(functions, [&](const Function& fn) { return fn.info.id == id; });
        Ensure(method != functions.end() && method->info.script, "Unknown or forbidden call " + std::to_string(id));
        Ensure(arguments.size() == (method->parameter ? 1u : 0u), "Wrong argument count for " + method->info.name);
        std::vector<Value> checked;
        if (method->parameter)
        {
            CheckValue(arguments.front(), *method->parameter, {}, method->info.name);
            checked.push_back(references.Resolve(arguments.front()));
        }
        // Validate changes on a copy so a failing call cannot leave a partial edit.
        auto next = state;
        record->methods.at(id)(next, checked);
        for (const auto& property : record->type.properties)
        {
            const auto& binding = record->fields.at(property.info.id);
            const auto value = binding.get(next);
            CheckValue(value, property.initial, property.info.range, property.info.name);
        }
        state = std::move(next);
    }
}
