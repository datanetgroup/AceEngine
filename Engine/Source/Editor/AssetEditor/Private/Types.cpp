#include <AssetEditor/Types.h>

#include <algorithm>
#include <cctype>
#include <stdexcept>

namespace Ace::Edit::AssetsUI
{
    const Type& Describe(Kind kind)
    {
        const auto it = std::ranges::find(Types, kind, &Type::kind);
        if (it == Types.end())
            throw std::invalid_argument("Unknown asset type");
        return *it;
    }

    Kind ParseKind(std::string_view key)
    {
        const auto it = std::ranges::find(Types, key, &Type::key);
        if (it == Types.end())
            throw std::invalid_argument("Unsupported asset type " + std::string(key));
        return it->kind;
    }

    bool IsA(Kind kind, Kind base)
    {
        for (;;)
        {
            const auto parent = Describe(kind).parent;
            if (kind == base)
                return true;
            if (kind == parent)
                return false;
            kind = parent;
        }
    }

    std::string Fold(std::string value)
    {
        std::ranges::transform(value, value.begin(), [](unsigned char ch) { return char(std::tolower(ch)); });
        return value;
    }

    std::string LogicalPath(std::string_view folder, std::string_view name)
    {
        if (name.empty() || name.size() > 48 || name.front() == ' ' || name.back() == ' '
            || !std::ranges::all_of(name, [](unsigned char ch) {
                return ch < 128 && (std::isalnum(ch) || ch == ' ' || ch == '_' || ch == '-');
            }))
            throw std::invalid_argument("Use 1 to 48 letters, digits, spaces, underscores or hyphens");
        if (folder.empty())
            return std::string(name);
        if (folder.size() > 240 || folder.back() == '/' || folder.find_first_of("\\:") != folder.npos ||
            std::ranges::any_of(folder, [](unsigned char c) { return c < 32 || c == 127; }))
            throw std::invalid_argument("Invalid content folder");
        for (std::size_t begin = 0; begin < folder.size();)
        {
            const auto end = folder.find('/', begin);
            const auto part = folder.substr(begin, end - begin);
            if (part.empty() || part == "." || part == "..")
                throw std::invalid_argument("Choose a folder inside Content");
            if (end == folder.npos)
                break;
            begin = end + 1;
        }
        return std::string(folder) + "/" + std::string(name);
    }

    std::string DisplayPath(std::string path)
    {
        if (const auto dot = path.rfind('.'); dot != path.npos)
        {
            const auto ext = Fold(path.substr(dot));
            if (ext == ".obj" || ext == ".gltf" || ext == ".png" || ext == ".tga")
                path.resize(dot);
        }
        return path;
    }

    std::string RenamePath(std::string name, const std::string& original)
    {
        const auto ext = original.substr(DisplayPath(original).size());
        const auto label = DisplayPath(name);
        if (label != name && Fold(name.substr(label.size())) != Fold(ext))
            throw std::invalid_argument("Rename the asset without changing its source format");
        return label + ext;
    }
}
