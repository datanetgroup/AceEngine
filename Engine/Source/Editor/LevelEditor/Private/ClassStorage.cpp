#include <LevelEditor/VisualClasses.h>

#include <AssetTools/Cook.h>
#include <Core/Path.h>

#include <fstream>
#include <iomanip>
#include <sstream>
#include <stdexcept>

namespace Ace::Edit
{
    namespace
    {
        namespace fs = std::filesystem;
        constexpr std::size_t MaxLibrary = 64 * 1024 * 1024;

        void Require(bool good, const char* message)
        {
            if (!good)
                throw std::invalid_argument(message);
        }

        fs::path Path(const fs::path& directory)
        {
            const auto path = directory / "Content/Classes/Library.aceclasses";
            Require(!directory.empty() && !fs::is_symlink(path) && Within(path, directory),
                "Visual classes must stay inside the project");
            return path;
        }

        std::string ReadFile(const fs::path& path)
        {
            if (!fs::exists(path))
                return {};
            Require(fs::is_regular_file(path), "Expected a visual class library");
            std::ifstream input(path, std::ios::binary | std::ios::ate);
            const auto size = input.tellg();
            Require(size > 0 && size <= std::streamoff(MaxLibrary), "Invalid class library size");
            std::string result(static_cast<std::size_t>(size), '\0');
            input.seekg(0);
            Require(bool(input.read(result.data(), size)), "Could not read the class library");
            return result;
        }

        std::string ReadBlock(std::istream& input, std::size_t size)
        {
            Require(size <= MaxLibrary, "Visual class record too large");
            std::string block(size, '\0');
            Require(bool(input.read(block.data(), std::streamsize(size))) && input.get() == '\n',
                "Truncated visual class record");
            return block;
        }
    }

    ClassLibrary ClassLibrary::Open(const std::filesystem::path& project, const Reflect::Registry& types)
    {
        ClassLibrary result;
        result.directory = project;
        result.original = ReadFile(Path(project));
        if (result.original.empty())
            return result;
        std::istringstream input(result.original);
        std::string token;
        unsigned version{}, count{};
        Require(bool(input >> token >> version >> result.serial >> count) && token == "AceClasses" && (version == 1 || version == 2)
            && count <= 4096 && (count || version == 2) && result.serial >= count, "Incompatible visual class library");
        for (unsigned i = 0; i < count; ++i)
        {
            Asset item;
            std::size_t size{}, graph{};
            Require(bool(input >> token >> item.id >> item.parent >> item.revision >> std::quoted(item.name))
                && token == "class", "Invalid visual class header");
            if (version == 2)
            {
                std::string key;
                Require(bool(input >> key >> std::quoted(item.folder)), "Invalid visual class base");
                item.base = AssetsUI::ParseKind(key);
            }
            Require(bool(input >> size >> graph) && size && graph <= 2 * 1024 * 1024 && input.get() == '\n',
                "Invalid visual class record");
            std::istringstream content(ReadBlock(input, size));
            if (item.parent)
            {
                auto overlay = Scene::Level::Load(content);
                Require(overlay.id == 1 && overlay.placements.size() == 1, "Invalid class overrides");
                auto& slot = overlay.placements.front();
                Require(slot.id == 1 && slot.prefab == 1 && slot.revision == 1 && !slot.parent && !slot.target
                    && slot.local == Scene::Transform{}, "Invalid class placement");
                item.changes = std::move(slot.changes);
            }
            else
            {
                item.root = Scene::Prefab::Load(content, types);
                Require(item.root.id == 1 && item.root.revision == item.revision, "Mismatched class prototype");
            }
            item.script = ReadBlock(input, graph);
            const auto id = item.id;
            Require(result.assets.emplace(id, std::move(item)).second, "Duplicate visual class ID");
        }
        Require(bool(input >> token) && token == "end" && (input >> std::ws).eof(), "Incomplete or trailing class data");
        result.Build();
        return result;
    }

    std::string ClassLibrary::Encode() const
    {
        std::ostringstream data;
        data << "AceClasses 2 " << serial << ' ' << assets.size() << '\n';
        for (const auto& [id, asset] : assets)
        {
            std::ostringstream content;
            if (asset.parent)
                Scene::Level{1, {{1, 0, 0, 1, 1, {}, asset.changes}}}.Save(content);
            else
                Prototype(id).Save(content);
            data << "class " << id << ' ' << asset.parent << ' ' << asset.revision << ' ' << std::quoted(asset.name)
                << ' ' << AssetsUI::Describe(asset.base).key << ' ' << std::quoted(asset.folder)
                << ' ' << content.view().size() << ' ' << asset.script.size() << '\n'
                << content.view() << '\n' << asset.script << '\n';
            Require(data.view().size() <= MaxLibrary - 4, "Visual class library is too large");
        }
        data << "end\n";
        return data.str();
    }

    void ClassLibrary::Save()
    {
        const auto path = Path(directory);
        auto data = Encode();
        Require(ReadFile(path) == original, "Visual classes changed on disk. Reopen the project before saving.");
        if (data != original)
        {
            AssetTools::Publish(path, Assets::Bytes(data.begin(), data.end()));
            original = std::move(data);
        }
    }
}
