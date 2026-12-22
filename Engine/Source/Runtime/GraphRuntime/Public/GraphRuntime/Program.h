#pragma once

#include <World/Map.h>

#include <optional>
#include <stdexcept>
#include <string_view>

namespace Ace::Graph
{
    using Key = std::uint32_t;
    using Scene::Id;
    using Reflect::Value;

    constexpr Key MaxNodes = 1024, MaxVariables = 128;
    constexpr std::size_t MaxString = 1024;

    enum class Op : std::uint8_t
    {
        Event, Read, Write, Call, Literal, Load, Store, Branch, Repeat, Function, Invoke, Return,
        CustomEvent, Emit, Receive, Send
    };
    enum class Pin : std::uint8_t { None, Bool, Int, Float, Text };

    struct Target
    {
        Id actor{}, component{}; // actor zero is the current instance
        Reflect::Id type{}, member{};
        bool operator==(const Target&) const = default;
    };

    struct Operation
    {
        Op op{};
        Pin pin{};
        Target target{};
        Key symbol{}; // variable ID or address of a function or custom event
        Value literal{false};
        Pin Input() const;
        Pin Output() const;
        bool Pure() const;
        bool Split() const { return op == Op::Branch || op == Op::Repeat; }
        bool NamedEntry() const { return op == Op::Function || op == Op::CustomEvent; }
        bool Entry() const { return op == Op::Event || op == Op::Receive || NamedEntry(); }
        bool Interface() const { return op == Op::Receive || op == Op::Send; }
        bool ReferencesEntry() const { return op == Op::Invoke || op == Op::Emit; }
        bool RequiresV2() const
        {
            return op == Op::CustomEvent || op == Op::Emit || Interface()
                || ((op == Op::Function || op == Op::Invoke) && pin != Pin::None);
        }
        bool Native() const { return op == Op::Event || op == Op::Read || op == Op::Write || op == Op::Call; }
    };

    // Addresses are 1-based, with zero meaning no connection. Node IDs are
    // stable source locations. No layout or editor names enter this format.
    struct Instruction
    {
        Key node{};
        Operation action;
        Key input{}, next{}, other{};
    };

    struct Variable
    {
        Value initial;
        bool exposed{};
    };

    struct Error : std::runtime_error
    {
        Error(Id asset, Key node, const std::string& reason, Id actor = 0);
        Key node;
    };

    struct Program
    {
        Id asset{};
        std::map<Key, Variable> variables;
        std::vector<Instruction> code;
        const Instruction& At(Key address) const;
        Key Receiver(const Operation& message) const;
        void Validate(const Scene::Map& scene) const;
        Value Argument(Key variable, const std::string& text, Id actor) const;
        std::string Encode() const;
        static Program Decode(std::string_view bytes);
    };

    Pin TypeOf(const Value& value);
    void ValidateInterfaces(const Scene::Map& scene, const std::map<Id, Program>& programs);
    Value Default(Pin pin);
    std::string_view Name(Pin pin);
    void CheckValue(const Value& value);
    // Returns only a member allowed in a script. Member and signature checks
    // run both at compile time and when loading a cooked scene.
    const Reflect::Type& Describe(const Scene::Map& scene, Id asset, const Target& target);
    void CheckMember(const Reflect::Type& type, const Operation& action);
}
