#include "Library.h"

#include "Executor.h"
#include "Toolchain.h"
#include <Core/Path.h>
#include <windows.h>

#include <algorithm>
#include <chrono>
#include <fstream>
#include <iomanip>
#include <sstream>
#include <stdexcept>

namespace Ace::Hub
{
    namespace
    {
        constexpr size_t RecentLimit = 32;

        bool File(const fs::path& path)
        {
            std::error_code error;
            return fs::is_regular_file(path, error);
        }

        fs::path Full(const fs::path& path)
        {
            auto result = fs::absolute(path).lexically_normal();
            if (!result.has_filename() && result != result.root_path())
                result = result.parent_path();
            return result;
        }

        // Encode user preferences independently of the active ANSI code page.
        std::string Encode(const fs::path& path)
        {
            const auto utf8 = path.generic_u8string();
            return {utf8.begin(), utf8.end()};
        }

        struct Settings
        {
            fs::path preferred;
            Paths installed, projects;
        };

        Settings ReadSettings(Library& library)
        {
            Settings result;
            std::ifstream input(library.directory / "Library.txt", std::ios::binary);
            std::string line;
            if (!std::getline(input, line) || line != "AceHub 1")
                return result;
            while (std::getline(input, line))
            {
                std::istringstream parser(line);
                std::string key, value, extra;
                if (!(parser >> key >> std::quoted(value)) || parser >> extra || value.empty())
                    continue;
                try
                {
                    const fs::path path(std::u8string(value.begin(), value.end()));
                    if (!path.is_absolute())
                        continue;
                    if (key == "active")
                        result.preferred = path;
                    else if (key == "compiler")
                        library.compiler = path;
                    else if (key == "folder")
                        library.projectsFolder = path;
                    else if (key == "engine")
                        result.installed.push_back(path);
                    else if (key == "project" && path.extension() == ".aceproject")
                        result.projects.push_back(path);
                }
                catch (const fs::filesystem_error&) { /* Skip a damaged path, retain the others. */ }
            }
            return result;
        }

        std::vector<fs::path> Children(const fs::path& folder)
        {
            Paths entries;
            std::error_code ec;
            for (fs::directory_iterator it(folder, ec), end; !ec && it != end; it.increment(ec))
            {
                std::error_code typeError;
                if (it->is_directory(typeError))
                    entries.push_back(it->path());
            }
            std::ranges::sort(entries);
            return entries;
        }

        Paths DiscoverProjects(const fs::path& root)
        {
            Paths result;
            for (const auto& folder : Children(root))
            {
                const auto file = folder / (folder.filename().wstring() + L".aceproject");
                if (File(file))
                    result.push_back(file);
            }
            return result;
        }

        Engine Describe(const fs::path& root, const fs::path& host, bool installed)
        {
            Engine engine{root, host, {}, installed};
            std::ifstream version(root / "Engine/Build/Version.txt");
            if (!(version >> engine.version) || engine.version.find_first_not_of("0123456789.") != std::string::npos
                || std::ranges::count(engine.version, '.') != 2 || !File(engine.host))
                throw std::runtime_error("Choose an Ace installation with Engine/Build/Version.txt and Bin/AceBuild.exe.");
            if (installed)
            {
                std::ifstream manifest(root / "Ace.install");
                std::string schema, release;
                if (!std::getline(manifest, schema) || schema != "AceInstall 1"
                    || !std::getline(manifest, release) || release != engine.version)
                    throw std::runtime_error("Missing or incompatible Ace.install. Select the SDK root folder.");
            }
            return engine;
        }
    }

    std::wstring Display(const std::string& text)
    {
        if (text.empty())
            return {};
        const auto count = static_cast<int>(text.size());
        const UINT page = MultiByteToWideChar(CP_UTF8, MB_ERR_INVALID_CHARS, text.data(), count, nullptr, 0)
            ? CP_UTF8 : CP_ACP;
        std::wstring result(static_cast<size_t>(MultiByteToWideChar(page, 0, text.data(), count, nullptr, 0)), L'\0');
        MultiByteToWideChar(page, 0, text.data(), count, result.data(), static_cast<int>(result.size()));
        return result;
    }

    bool Same(const fs::path& a, const fs::path& b)
    {
        if (a.empty() || b.empty())
            return a.empty() && b.empty();
        const auto left = a.lexically_normal(), right = b.lexically_normal();
        if (CompareStringOrdinal(left.c_str(), -1, right.c_str(), -1, TRUE) == CSTR_EQUAL)
            return true;
        std::error_code error;
        return fs::equivalent(left, right, error);
    }

    void ValidateName(const std::string& name)
    {
        try { Projects::RequireName(name); }
        catch (const std::runtime_error&)
        {
            throw std::runtime_error("Start with a letter. Use only A-Z, a-z, digits and underscores.");
        }
        auto upper = name;
        for (auto& ch : upper)
            if (ch >= 'a' && ch <= 'z')
                ch = static_cast<char>(ch - 'a' + 'A');
        if (upper == "CON" || upper == "AUX" || upper == "PRN" || upper == "NUL"
            || (upper.size() == 4 && (upper.starts_with("COM") || upper.starts_with("LPT"))
                && upper[3] >= '0' && upper[3] <= '9'))
            throw std::runtime_error("Windows reserves that name. Please choose another one.");
    }

    std::string Identifier(const std::wstring& text)
    {
        if (std::ranges::any_of(text, [](wchar_t ch) { return ch > 127; }))
            throw std::runtime_error("Use an ASCII name for the project or plugin.");
        std::string name(text.begin(), text.end());
        ValidateName(name);
        return name;
    }

    std::string Engine::Series() const
    {
        return version.substr(0, version.rfind('.'));
    }

    bool Project::Matches(const Engine& engine) const
    {
        return !stale && settings.engine == engine.Series()
            && (association.empty() || (Same(association, engine.root) && pinnedVersion == engine.version));
    }

    bool Project::InCheckout(const Engine& engine) const
    {
        return !engine.installed && Same(file.parent_path().parent_path(), engine.root / "Games")
            && file.parent_path().filename() == file.stem();
    }

    Project Inspect(const fs::path& file)
    {
        Project result;
        result.file = Full(file);
        try
        {
            if (file.extension() != ".aceproject" || !File(file))
                throw std::runtime_error("Project file missing. Locate its .aceproject or forget this entry.");
            result.settings = Projects::ReadProject(file);
            if (file.stem() != result.settings.name)
                throw std::runtime_error("The descriptor name must match the project name.");
            const auto link = file.parent_path() / "Saved/AceBuild/Engine.txt";
            if (fs::exists(link))
            {
                std::ifstream input(link);
                std::string schema, path, extra;
                result.stale = !std::getline(input, schema) || schema != "AceAssociation 1"
                    || !std::getline(input, result.pinnedVersion) || !std::getline(input, path)
                    || std::getline(input, extra) || !fs::path(path).is_absolute();
                if (!result.stale)
                    result.association = fs::path(path).lexically_normal();
            }
        }
        catch (const std::exception& e) { result.error = e.what(); }
        return result;
    }

    const Engine& Library::Current() const
    {
        if (active >= engines.size())
            throw std::runtime_error("Add an installed engine before opening a project.");
        return engines[active];
    }

    size_t Library::Register(const fs::path& folder)
    {
        auto root = Full(folder);
        if (root.filename() == "Bin" && !File(root / "Ace.install"))
            root = root.parent_path();
        auto engine = Describe(root, root / "Bin/AceBuild.exe", true);
        for (size_t i = 0; i < engines.size(); ++i)
            if (Same(root, engines[i].root))
            {
                engines[i] = std::move(engine);
                return i;
            }
        engines.push_back(std::move(engine));
        return engines.size() - 1;
    }

    void Library::Load(const fs::path& home, const fs::path& executable, const fs::path& defaultProjects)
    {
        *this = {};
        directory = Full(home);
        projectsFolder = defaultProjects;
        const auto settings = ReadSettings(*this);
        const auto bin = executable.parent_path();
        const auto tryInstall = [&](const fs::path& root) {
            if (File(root / "Ace.install"))
                try { Register(root); }
                catch (const std::exception&) { /* Relocated or incompatible. Allow manual repair. */ }
        };
        // A bundled hub knows its own installation. A source hub may also
        // offer the projects shipped with this checkout and local SDK builds.
        if (File(bin.parent_path() / "Ace.install"))
            tryInstall(bin.parent_path());
        else if (File(bin / "AceBuild.exe"))
        {
            for (auto parent = bin; parent != parent.root_path(); parent = parent.parent_path())
            {
                if (!File(parent / "Engine/Build/Distribution.json"))
                    continue;
                engines.push_back(Describe(parent, bin / "AceBuild.exe", false));
                for (const auto& collection : {"Engine/Saved/AceHub", "Engine/Saved/Distribution"})
                    for (const auto& sibling : Children(parent / collection))
                        tryInstall(sibling);
                break;
            }
        }
        for (const auto& root : settings.installed)
            tryInstall(root);
        for (const auto& root : Children(directory.parent_path() / "Engines"))
            tryInstall(root);
        for (size_t i = 0; i < engines.size(); ++i)
            if (Same(settings.preferred, engines[i].root))
                active = i;
        for (auto it = settings.projects.rbegin(); it != settings.projects.rend(); ++it)
            Remember(*it);
    }

    void Library::Save() const
    {
        fs::create_directories(directory);
        const auto temp = directory / ("Library-" + std::to_string(GetCurrentProcessId()) + ".part");
        std::ofstream out(temp, std::ios::binary);
        out << "AceHub 1\n";
        const auto add = [&](const char* key, const fs::path& path) {
            if (!path.empty())
                out << key << ' ' << std::quoted(Encode(path)) << '\n';
        };
        if (!engines.empty())
            add("active", Current().root);
        add("compiler", compiler);
        add("folder", projectsFolder);
        for (const auto& engine : engines)
            if (engine.installed)
                add("engine", engine.root);
        for (const auto& project : recent)
            add("project", project);
        out.close();
        if (!out)
            throw std::runtime_error("Unable to save the local project library.");
        Build::Replace(temp, directory / "Library.txt");
    }

    void Library::Remember(const fs::path& file)
    {
        auto path = Full(file);
        Forget(path);
        recent.insert(recent.begin(), std::move(path));
        if (recent.size() > RecentLimit)
            recent.resize(RecentLimit);
    }

    void Library::Forget(const fs::path& file)
    {
        std::erase_if(recent, [&](const fs::path& path) { return Same(file, path); });
    }

    Paths Library::Projects() const
    {
        auto projects = recent;
        if (!engines.empty() && !Current().installed)
            for (const auto& file : DiscoverProjects(Current().root / "Games"))
                if (std::ranges::none_of(projects, [&](const fs::path& path) { return Same(path, file); }))
                    projects.push_back(file);
        return projects;
    }

    Paths Library::Examples() const
    {
        return !engines.empty() && Current().installed ? DiscoverProjects(Current().root / "Examples") : Paths{};
    }

    fs::path CompilerDirectory(const Library& library)
    {
        if (!library.engines.empty() && library.Current().installed)
        {
            if (!library.compiler.empty())
                return library.compiler;
            if (const auto value = _wgetenv(L"ACE_MINGW_BIN"); value && *value)
                return value;
        }
        return fs::path(Build::Tools::Compiler).parent_path();
    }

    std::vector<Plugin> Plugins(const Engine& engine, const Project& project)
    {
        std::map<std::string, Plugin> entries;
        for (const auto& name : project.settings.plugins)
            entries[name] = {name, {}, false, true, false};
        const auto scan = [&](const fs::path& base, bool local) {
            for (const auto& folder : Children(base))
            {
                const auto file = folder / (folder.filename().wstring() + L".aceplugin");
                if (!File(file))
                    continue;
                try
                {
                    Projects::Descriptor data(file);
                    const auto name = data.Take("name");
                    Projects::RequireName(name);
                    if (name != folder.filename())
                        continue;
                    auto& plugin = entries[name];
                    plugin = {name, data.Take("version"), local, plugin.enabled, true};
                }
                catch (const std::exception&) { /* AceBuild diagnoses invalid enabled descriptors. */ }
            }
        };
        for (const auto* role : {"Runtime", "Developer", "Editor"})
            scan(engine.root / "Engine/Plugins" / role, false);
        scan(project.file.parent_path() / "Plugins", true);
        std::vector<Plugin> result;
        for (const auto& [name, plugin] : entries)
            result.push_back(plugin);
        return result;
    }
}
