#pragma once

#include <cstdint>
#include <functional>
#include <string>
#include <variant>
#include <vector>

namespace Ace::Edit::AssetsUI
{
    enum class Subject { Mesh, Texture };

    struct Slot
    {
        std::string name;
        std::uint64_t texture{};
        std::uint32_t color{}, cutoff{};
    };

    // Values belong to this draw only. Providers never retain a tab, a renderer or a window.
    struct Snapshot
    {
        Subject subject{};
        std::uint64_t id{};
        std::string name;
        std::vector<Slot> slots;
        std::size_t selected{}, vertices{}, triangles{};
        std::uint32_t width{}, height{}, previewWidth{}, previewHeight{};
        std::size_t bytes{};
        int mip{}, lastMip{}, texelX = -1, texelY = -1;
        std::uint32_t pixel{};
        bool nearest{}, linear{}, compressed{}, isolated{};
    };

    struct Heading { std::string title; };
    struct Property { std::string label, value; };
    struct Note { std::string text; };
    struct Sample { std::uint32_t color; std::string position, channels; };

    // Only the active host can fulfill preview requests. They never persist content.
    enum class Preview { Mip, Sampling, ColorSpace, Compression, SelectSlot, Isolate, Frame };
    struct Control
    {
        Preview request{};
        std::string label, hint;
        std::size_t value{};
        bool active{}, enabled = true;
    };
    struct Controls { std::vector<Control> buttons; std::string caption{}; };
    using Row = std::variant<Heading, Property, Note, Sample, Controls>;
    using Panel = std::vector<Row>;

    struct Inspector
    {
        std::string key, name;
        Subject subject;
        std::function<Panel(const Snapshot&)> describe;
    };

    class Inspectors
    {
    public:
        Inspectors();
        void Add(Inspector provider);
        const Inspector& At(const std::string& key) const;
        std::vector<std::string> Keys(Subject subject) const;
        Panel Build(const std::string& key, const Snapshot& snapshot) const;

    private:
        std::vector<Inspector> providers;
    };

    Panel DescribeTexture(const Snapshot& view);
}
