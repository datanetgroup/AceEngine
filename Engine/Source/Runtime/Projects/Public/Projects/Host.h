#pragma once

#include <Projects/Descriptor.h>

#include <functional>
#include <span>
#include <string_view>

namespace Ace::Projects
{
    struct Workspace
    {
        std::filesystem::path root;
        std::filesystem::path external;
    };

    // Packaged games resolve only their local files. Development executables
    // can carry a project-local sidecar pointing at a separate installation.
    Workspace Locate(const std::filesystem::path& binaryDirectory);

    struct Setting
    {
        std::string name;
        int minimum, maximum;
    };

    struct Project
    {
        std::filesystem::path root, scene;
        std::string map;
        std::map<std::string, int> values;
        bool staged = false;
        std::vector<std::filesystem::path> packs{};
    };

    void Validate(const Definition& actual, const Definition& linked);
    Project Load(const std::filesystem::path& descriptor, const std::filesystem::path& base,
                 const Definition& linked, std::span<const Setting> schema, std::span<const std::string> overrides);

    using Entry = int (*)(const Project&, std::span<const std::string>);
    struct Game
    {
        std::string usage;
        std::vector<Setting> settings;
        Entry run{};
    };

    class Services
    {
    public:
        void Register(Game game);
        const Game& Selected() const;
    private:
        Game selected;
    };

    struct Module
    {
        std::string name;
        Names dependencies;
        std::function<void(Services&)> start;
        void (*stop)() noexcept = nullptr;
    };

    // The module table outlives the session. A throwing start cleans its own
    // partial work, then the host unwinds previously completed starts.
    class Session
    {
    public:
        explicit Session(std::span<const Module> modules);
        ~Session();
        Session(const Session&) = delete;
        Session& operator=(const Session&) = delete;
        const Game& Selected() const { return services.Selected(); }

    private:
        void Shutdown() noexcept;
        Services services;
        std::span<const Module> order;
        std::size_t active{};
    };

    struct Composition
    {
        Definition linked;
        std::filesystem::path descriptor;
        std::vector<Module> modules;
        Names packs{};
    };

    // Supplied by AceBuild for the selected target.
    Composition LinkedProject();
}
