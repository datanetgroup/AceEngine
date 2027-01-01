#include <GraphCanvas/Graph.h>

#include <algorithm>
#include <cmath>
#include <map>
#include <set>
#include <stdexcept>

namespace Ace::GraphCanvas
{
    namespace
    {
        int Round(float value) { return int(std::lround(value)); }
    }

    Point View::Screen(Point position) const
    {
        return {pan.x + Round(float(position.x) * zoom), pan.y + Round(float(position.y) * zoom)};
    }

    Point View::Local(Point pixel) const
    {
        return {Round(float(pixel.x - pan.x) / zoom), Round(float(pixel.y - pan.y) / zoom)};
    }

    void View::Fit(int width, int height, std::span<const Bounds> bounds)
    {
        const auto first = bounds.empty() ? Bounds{0, 0, 170, 108} : bounds.front();
        auto x0 = first.x, y0 = first.y, x1 = x0 + first.w, y1 = y0 + first.h;
        for (const auto& rect : bounds)
        {
            x0 = std::min(x0, rect.x);
            y0 = std::min(y0, rect.y);
            x1 = std::max(x1, rect.x + rect.w);
            y1 = std::max(y1, rect.y + rect.h);
        }
        zoom = std::clamp(std::min(float(width - 66) / float(std::max(1, x1 - x0)),
            float(height - 84) / float(std::max(1, y1 - y0))), .25f, 1.2f);
        pan = {width / 2 - Round(.5f * zoom * float(x0 + x1)), height / 2 - Round(.5f * zoom * float(y0 + y1))};
    }

    void View::Zoom(Point pivot, int steps)
    {
        const auto next = std::clamp(zoom * std::pow(1.12f, float(steps)), .25f, 2.f);
        pan = {pivot.x - Round(float(pivot.x - pan.x) * next / zoom),
               pivot.y - Round(float(pivot.y - pan.y) * next / zoom)};
        zoom = next;
    }

    Link Schema::Connect(Pin first, Pin second) const
    {
        if (!first.output)
            std::swap(first, second);
        if (!first.node || !second.node || first.node == second.node)
            throw std::invalid_argument("Connect two different nodes");
        if (!first.output || second.output || first.type.empty() || second.type.empty())
            throw std::invalid_argument("Connect an output to an input");
        if (policy == Rule::Transition && (first.type != "State" || second.type != "State"))
            throw std::invalid_argument("Transitions connect states");
        const bool expression = policy == Rule::ScalarOrColor && second.type == "Value"
            && (first.type == "Scalar" || first.type == "Color");
        if (!expression && first.type != second.type)
            throw std::invalid_argument("Expected " + second.type + ", received " + first.type);
        return {std::move(first), std::move(second)};
    }

    void Schema::CheckCycles(std::span<const Link> existing, const Link& added) const
    {
        if (policy == Rule::Transition)
            return; // Bidirectional transitions such as Idle <-> Walk are valid.
        std::map<Key, std::vector<Key>> edges;
        for (const auto& link : existing)
            edges[link.from.node].push_back(link.to.node);
        std::set<Key> seen;
        std::vector<Key> pending{added.to.node};
        while (!pending.empty())
        {
            const auto key = pending.back();
            pending.pop_back();
            if (key == added.from.node)
                throw std::invalid_argument("This connection would create a cycle");
            if (seen.insert(key).second)
                for (auto next : edges[key])
                    pending.push_back(next);
        }
    }
}
