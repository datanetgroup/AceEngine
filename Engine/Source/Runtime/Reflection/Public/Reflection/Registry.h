#pragma once

#include <any>
#include <cstdint>
#include <functional>
#include <iosfwd>
#include <map>
#include <memory>
#include <optional>
#include <span>
#include <stdexcept>
#include <string>
#include <string_view>
#include <utility>
#include <variant>
#include <vector>

namespace Ace::Reflect
{
    using Id = std::uint32_t;

    // Only the stable ID enters an archive. The current session supplies the
    // corresponding handle when a property is assigned or loaded. Zero is null.
    struct ObjectRef { std::uint64_t id{}, handle{}; };
    struct AssetRef { std::uint64_t id{}, handle{}; };
    using Value = std::variant<bool, int, float, std::string, ObjectRef, AssetRef>;

    class References
    {
    public:
        void Bind(ObjectRef object);
        void Bind(AssetRef asset);
        Value Resolve(Value value) const;

    private:
        std::map<std::uint64_t, std::uint64_t> objects, assets;
    };

    enum class Kind { Struct, Class, Component, Enum };
    enum class Access { Edit, Script };

    struct Range { float minimum, maximum; };
    struct Field
    {
        Id id;
        std::string name, display, category, units;
        bool edit, save, script;
        std::optional<Range> range;
        Id previous; // Optional legacy ID for a field in an earlier schema.
    };

    struct Method
    {
        Id id;
        std::string name, display;
        bool script, event;
    };

    struct Property
    {
        Field info;
        Value initial;
    };

    struct Function
    {
        Method info;
        std::optional<Value> parameter;
    };

    struct Enumerator { std::string name; int value; };

    struct Type
    {
        Id id;
        unsigned version;
        Kind kind;
        std::string name, display;
        std::vector<Property> properties;
        std::vector<Function> functions;
        std::vector<Enumerator> values;
    };

    namespace Detail
    {
        struct Accessor
        {
            std::function<Value(const std::any&)> get;
            std::function<void(std::any&, const Value&)> set;
        };

        using Invoke = std::function<void(std::any&, std::span<const Value>)>;

        struct Record
        {
            Type type;
            std::any defaults;
            std::map<Id, Accessor> fields;
            std::map<Id, Invoke> methods;
        };
    }

    class Registry;
    template<class T>
    class Schema
    {
    public:
        Schema(Id id, unsigned version, Kind kind, std::string name, std::string display)
            : record{{id, version, kind, std::move(name), std::move(display), {}, {}, {}}, T{}, {}, {}} {}

        template<class V>
        void Add(Field info, V T::*member)
        {
            record.fields.emplace(info.id, Detail::Accessor{
                [member](const std::any& object) -> Value { return std::any_cast<const T&>(object).*member; },
                [member](std::any& object, const Value& value) {
                    std::any_cast<T&>(object).*member = std::get<V>(value);
                }
            });
            record.type.properties.push_back({std::move(info), std::any_cast<const T&>(record.defaults).*member});
        }

        void Add(Method info, void (T::*method)())
        {
            record.methods.emplace(info.id, [method](std::any& object, std::span<const Value>) {
                (std::any_cast<T&>(object).*method)();
            });
            record.type.functions.push_back({std::move(info), {}});
        }

        template<class V>
        void Add(Method info, void (T::*method)(V))
        {
            record.methods.emplace(info.id, [method](std::any& object, std::span<const Value> args) {
                (std::any_cast<T&>(object).*method)(std::get<V>(args.front()));
            });
            record.type.functions.push_back({std::move(info), Value{V{}}});
        }

    private:
        friend class Registry;
        Detail::Record record;
    };

    class Object
    {
    public:
        const Type& Describe() const { return record->type; }
        Value Get(Id id, Access access = Access::Edit) const;
        void Set(Id id, Value value, Access access = Access::Edit, const References& references = {});
        void Call(Id id, std::span<const Value> arguments = {}, const References& references = {});
        template<class T> const T& Read() const { return std::any_cast<const T&>(state); }

        void Save(std::ostream& out) const;
        void Load(std::istream& in, const References& references = {});

    private:
        friend class Registry;
        explicit Object(std::shared_ptr<const Detail::Record> description)
            : record(std::move(description)), state(record->defaults) {}
        void Assign(const Property& property, Value value, const References& references);
        std::shared_ptr<const Detail::Record> record;
        std::any state;
    };

    class Registry
    {
    public:
        template<class T>
        void Register(Schema<T> schema) { Insert(std::move(schema.record)); }
        void RegisterEnum(Id id, unsigned version, std::string name, std::string display,
                          std::vector<Enumerator> values);
        const Type& Describe(Id id) const;
        Object Create(Id id) const;
        std::vector<Id> Types() const;

    private:
        void Insert(Detail::Record record);
        std::map<Id, std::shared_ptr<const Detail::Record>> records;
    };

    std::string Format(const Value& value);
    // Supplied by AceBuild's client composition. Use once per fresh registry
    // to register all reflected modules reachable by this game.
    void RegisterLinkedTypes(Registry& types);
    Value Parse(const Value& example, std::string_view text);
    void Inspect(const Registry& registry, std::span<const std::string> arguments, std::ostream& output,
                 const References& references = {});
}
