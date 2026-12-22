#include "LevelFiles.h"

#include <AssetTools/Cook.h>
#include <Core/Path.h>

#include <algorithm>
#include <cctype>
#include <fstream>
#include <iomanip>
#include <sstream>
#include <stdexcept>

namespace Ace::Edit
{
    namespace
    {
        std::string Key(std::string s)
        {
            std::ranges::transform(s, s.begin(), [](unsigned char ch) { return char(std::toupper(ch)); });
            return s;
        }

        fs::path Inside(const fs::path& base, const fs::path& relative)
        {
            const auto path = base / relative;
            if (fs::is_symlink(path) || !Within(path, base))
                throw std::invalid_argument("Level path escapes the project");
            return path;
        }

        std::string Read(const fs::path& file)
        {
            if (!fs::exists(file))
                return {};
            std::string tag, name;
            unsigned version{};
            std::ifstream in(file, std::ios::binary);
            if (!fs::is_regular_file(file) || fs::file_size(file) > 1024 ||
                !(in >> tag >> version >> std::quoted(name)) || tag != "AceLevel" || version != 1
                || !LevelFiles::Valid(name) || !(in >> std::ws).eof())
                throw std::invalid_argument("Invalid level selection in " + file.filename().string());
            return name;
        }

        void Write(const fs::path& file, const std::string& name)
        {
            if (!LevelFiles::Valid(name))
                throw std::invalid_argument("Invalid level name");
            if (Read(file) == name)
                return;
            std::ostringstream data;
            data << "AceLevel 1 " << std::quoted(name) << '\n';
            const auto text = data.str();
            AssetTools::Publish(file, Assets::Bytes(text.begin(), text.end()));
        }
    }

    bool ValidAssetName(const std::string& name)
    {
        if (name.empty() || name.size() > 48 || name.front() == ' ' || name.back() == ' '
            || !std::ranges::all_of(name, [](unsigned char ch) {
                return ch < 128 && (std::isalnum(ch) || ch == ' ' || ch == '_' || ch == '-');
            }))
            return false;
        const auto key = Key(name);
        return key != "CON" && key != "NUL" && key != "PRN" && key != "AUX"
            && !(key.size() == 4 && (key.starts_with("COM") || key.starts_with("LPT")) && std::isdigit(key[3]));
    }

    bool LevelFiles::Valid(const std::string& name)
    {
        return ValidAssetName(name) && Key(name) != "STANDALONE";
    }

    fs::path LevelFiles::File(const std::string& name) const
    {
        if (!Valid(name))
            throw std::invalid_argument("Use 1 to 48 letters, digits, spaces, hyphens or underscores for the level name");
        return name == original ? Inside(saved, name + ".acescene")
            : Inside(project, fs::path("Content/Levels") / (name + ".acescene"));
    }

    fs::path LevelFiles::Recovery(const std::string& name) const
    {
        if (!Valid(name))
            throw std::invalid_argument("Invalid level name");
        return Inside(saved, name + ".autosave.acescene");
    }

    std::vector<std::string> LevelFiles::Names() const
    {
        std::vector<std::string> names{original};
        const auto directory = Inside(project, "Content/Levels");
        if (fs::is_directory(directory))
            for (const auto& file : fs::directory_iterator(directory))
            {
                if (!file.is_regular_file() || file.is_symlink() || file.path().extension() != ".acescene")
                    continue;
                const auto stem = file.path().stem().u8string();
                const std::string name(stem.begin(), stem.end());
                if (Valid(name) && Key(name) != Key(original))
                    names.push_back(name);
            }
        std::sort(names.begin() + 1, names.end());
        return names;
    }

    void LevelFiles::RequireNew(const std::string& name) const
    {
        if (Key(name) == Key(original) || fs::exists(File(name)) || fs::exists(Recovery(name)))
            throw std::invalid_argument("That level or its recovery file already exists. Choose a new name.");
    }

    std::string LevelFiles::Startup() const
    {
        const auto name = Read(Inside(project, "Config/StartupLevel.ini"));
        return name.empty() ? original : name;
    }

    void LevelFiles::Startup(const std::string& name) const
    {
        if (name != original && !fs::is_regular_file(File(name)))
            throw std::invalid_argument("Save the level before setting it as startup");
        Write(Inside(project, "Config/StartupLevel.ini"), name);
    }

    std::string LevelFiles::Last() const
    {
        const auto name = Read(Inside(saved, "LastLevel.ini"));
        return name.empty() || !fs::is_regular_file(File(name)) ? original : name;
    }

    void LevelFiles::Remember(const std::string& name) const
    {
        Write(Inside(saved, "LastLevel.ini"), name);
    }
}
