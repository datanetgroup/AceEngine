#pragma once

#include <cstdint>
#include <span>
#include <string>
#include <vector>

namespace Ace::GraphCanvas
{
    // A view of one document. The owning tool keeps the authoritative source
    // and applies accepted edits through its own undo transaction.
    using Key = std::uint32_t;
    struct Point
    {
        int x{}, y{};
        bool operator==(const Point&) const = default;
    };
    struct Bounds { int x{}, y{}, w{}, h{}; };

    struct View
    {
        Point pan{};
        float zoom = 1.f;
        Point Screen(Point position) const;
        Point Local(Point pixel) const;
        void Fit(int width, int height, std::span<const Bounds> bounds);
        void Zoom(Point pivot, int steps);
    };

    // Each schema assigns stable pin keys. Type is local to the schema.
    struct Pin
    {
        Key node{}, slot{};
        std::string type;
        bool output{};
        bool operator==(const Pin&) const = default;
    };
    struct Link
    {
        Pin from, to;
        bool operator==(const Link&) const = default;
    };
    enum class Rule { Exact, ScalarOrColor, Transition };

    class Schema
    {
    public:
        explicit Schema(Rule rule = Rule::Exact) : policy(rule) {}
        Link Connect(Pin first, Pin second) const;
        // For directed expression graphs. The caller omits the old wire at the replaced input.
        void CheckCycles(std::span<const Link> existing, const Link& added) const;

    private:
        Rule policy;
    };
}
