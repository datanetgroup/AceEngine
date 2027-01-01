#include "Workspace.h"

#include <AssetTools/Cook.h>
#include <Core/Path.h>

#include <algorithm>
#include <cmath>
#include <fstream>
#include <stdexcept>

namespace Ace::Edit
{
    namespace
    {
        fs::path Folder(const fs::path& project)
        {
            const auto directory = project / "Content/Graphs/Macros";
            if (project.empty() || fs::is_symlink(directory) || !Within(directory, project))
                throw std::invalid_argument("Keep graph macros inside the project");
            return directory;
        }

        fs::path File(const fs::path& project, const std::string& name)
        {
            if (!ValidAssetName(name))
                throw std::invalid_argument("Use 1 to 48 letters, digits, spaces, underscores or hyphens for the macro");
            const auto path = Folder(project) / (name + ".acemacro");
            if (fs::is_symlink(path) || !Within(path, project))
                throw std::invalid_argument("Keep the macro inside the project");
            return path;
        }
    }

    void Workspace::ScanMacros()
    {
        macros.clear();
        try
        {
            const auto directory = Folder(levels.files.project);
            if (!fs::exists(directory))
                return;
            for (const auto& entry : fs::directory_iterator(directory))
            {
                const auto& path = entry.path();
                if (path.extension() == ".acemacro" && !entry.is_symlink() && entry.is_regular_file()
                    && ValidAssetName(path.stem().string()))
                    macros.push_back(path.stem().string());
            }
            std::ranges::sort(macros);
        }
        catch (const std::exception& e) { Log("Could not list project macros. " + std::string(e.what())); }
    }

    void Workspace::SaveMacro(const std::string& name)
    {
        if (Playing() || !graphOpen || graph.asset == graph.ruleAsset)
            throw std::invalid_argument("Open an editable presentation graph first");
        const auto path = File(levels.files.project, name);
        if (fs::exists(path))
            throw std::invalid_argument("Choose a new macro name to preserve " + path.filename().string());
        const auto data = graph.Macro().Encode();
        AssetTools::Publish(path, Assets::Bytes(data.begin(), data.end()));
        ScanMacros();
        paletteFilter.clear();
        paletteScroll = 0;
        Log("Saved project macro " + name);
    }

    void Workspace::AddPaletteItem(Action action, Id value, Point point, std::optional<Port> from)
    {
        const auto x = int(std::lround(float(point.x - viewRect.x - pan.x) / zoom)) - 85;
        const auto y = int(std::lround(float(point.y - viewRect.y - pan.y) / zoom)) - 54;
        if (action == Action::GraphAdd)
        {
            graph.Add(*document, graph.palette.at(value).action, x, y, from);
            return;
        }
        const auto path = File(levels.files.project, macros.at(value));
        if (!fs::is_regular_file(path))
            throw std::invalid_argument("Missing macro " + path.filename().string());
        std::ifstream input(path, std::ios::binary | std::ios::ate);
        const auto size = input.tellg();
        if (!input || size <= 0 || size > std::streamoff(2 * 1024 * 1024))
            throw std::invalid_argument("Missing or oversized macro " + path.filename().string());
        std::string data(static_cast<std::size_t>(size), '\0');
        input.seekg(0);
        if (!input.read(data.data(), std::streamsize(data.size())) || input.peek() != std::char_traits<char>::eof())
            throw std::invalid_argument("Could not read the entire macro");
        graph.Expand(*document, Graph::Source::Decode(data), x, y);
        inspectorScroll = 0;
    }
}
