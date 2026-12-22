#pragma once

#include <filesystem>
#include <optional>
#include <string>
#include <vector>

namespace Ace::Edit
{
    enum class Action;

    struct Shortcut
    {
        Action action;
        std::string name, label;
        int original{}, binding{};
        Shortcut(Action command, std::string id, std::string title, int key)
            : action(command), name(std::move(id)), label(std::move(title)), original(key), binding(key) {}
        static std::string Describe(int chord);
    };

    struct Preferences
    {
        static constexpr int Shift = 256;
        bool autosave = true, invertY{}, reverseZoom{};
        unsigned theme{};
        int interval = 2;
        float orbit = 1.f;
        std::vector<Shortcut> keys;

        Preferences();
        void Validate() const;
        void Load(const std::filesystem::path& path);
        void Save(const std::filesystem::path& path) const;
        Action Resolve(int key, bool shifted) const;
        std::string KeyName(Action action) const;
        std::string Hint(Action action, std::string hint) const;
    };
}
