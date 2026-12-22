#pragma once

#include <GraphRuntime/Program.h>

namespace Ace::Graph
{
    // All source connections use stable node IDs. The compiler remaps them
    // to instruction addresses only after the graph has been resolved.
    struct Node
    {
        Operation action;
        Key input{}, next{}, other{};
        int x{}, y{};
        std::string note{};
    };

    struct Declaration
    {
        std::string name;
        Variable data;
    };

    struct Source
    {
        std::map<Key, Node> nodes;
        std::map<Key, Declaration> variables;
        Key nextNode = 1, nextVariable = 1;
        Key Add(Operation action, int x, int y);
        Key Declare(std::string name, Value initial, bool exposed = true);
        void Remove(Key node);
        void Check() const;
        std::string Encode() const;
        static Source Decode(const std::string& data);
    };

    struct Choice
    {
        Operation action;
        std::string title, group;
    };

    std::vector<Choice> Palette(const Source& source, const Scene::Map& scene, Id asset);
    std::string Title(const Source& source, const Scene::Map& scene, Id asset, const Operation& action);
    unsigned Migrate(Source& source, const Scene::Map& scene, Id asset);
    Program Compile(const Source& source, const Scene::Map& scene, Id asset);
    Scene::Map Cook(const Scene::Map& scene);
}
