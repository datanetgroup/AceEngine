#include "Distribution.h"
#include <Core/Path.h>

#include <algorithm>
#include <fstream>
#include <iostream>
#include <sstream>
#include <stdexcept>

namespace Ace::Build
{
    namespace
    {
        void CopyProject(const fs::path& source, const fs::path& output)
        {
            // Generated binaries, associations and caches belong to the old
            // engine. Keep authored files, including scenes saved by the editor.
            const std::set<std::string> ignored{".git", ".idea", ".vs", "Binaries", "Intermediate", "DerivedDataCache"};
            for (fs::recursive_directory_iterator it(source), end; it != end; ++it)
            {
                const auto& file = it->path();
                const auto path = file.lexically_relative(source);
                if (ignored.contains(file.filename().string()))
                {
                    it.disable_recursion_pending();
                    continue;
                }
                if (*path.begin() == "Saved" && path != "Saved" && path != "Saved/Editor"
                    && !(path.parent_path() == "Saved/Editor" && path.extension() == ".acescene"))
                {
                    it.disable_recursion_pending();
                    continue;
                }
                if (it->is_symlink())
                    throw std::runtime_error("Cannot upgrade a linked file " + path.string());
                if (it->is_directory())
                    continue;
                fs::create_directories((output / path).parent_path());
                fs::copy_file(file, output / path);
            }
        }

        void Migrate(const fs::path& root, const fs::path& path, const std::string& from,
                     const std::string& to, std::ostream& report)
        {
            const auto file = root / path;
            Projects::Descriptor descriptor(file);
            const auto series = descriptor.Take("engine");
            if (series == to)
                return;
            if (series != from)
                throw std::runtime_error("Incompatible engine " + series + " in " + path.string()
                    + ". Upgrade the plugin from its supported version first");
            auto data = ReadText(file);
            SetField(data, "engine", "\"" + to + "\"");
            const auto backup = root / "Saved/Upgrade/Original" / path;
            fs::create_directories(backup.parent_path());
            fs::copy_file(file, backup);
            WriteChanged(file, data);
            report << path.generic_string() << "  engine " << from << " -> " << to
                   << "  original " << HashFile(backup) << '\n';
        }
    }

    std::string ReadText(const fs::path& file)
    {
        std::ifstream input(file, std::ios::binary);
        if (!input || !fs::is_regular_file(file))
            throw std::runtime_error("Cannot read " + file.string());
        std::string result(std::istreambuf_iterator<char>{input}, {});
        if (input.bad())
            throw std::runtime_error("Read failed " + file.string());
        return result;
    }

    // Only operate on a descriptor already parsed by the strict schema-1
    // reader. Plain strings have no escapes, and arrays contain only strings.
    // Preserve all bytes outside the selected value, including line endings.
    void SetField(std::string& data, const std::string& name, const std::string& encoded)
    {
        const auto key = "\"" + name + "\"";
        constexpr auto whitespace = " \t\r\n";
        for (auto i = data.find(key); i != data.npos; i = data.find(key, i + key.size()))
        {
            const auto colon = data.find_first_not_of(whitespace, i + key.size());
            if (colon == data.npos || data[colon] != ':')
                continue;
            const auto begin = data.find_first_not_of(whitespace, colon + 1);
            if (begin == data.npos || (data[begin] != '"' && data[begin] != '['))
                break;
            auto end = begin + 1;
            if (data[begin] == '"')
                end = data.find('"', end);
            else
            {
                bool quoted = false;
                for (; end < data.size(); ++end)
                {
                    if (data[end] == '"')
                        quoted = !quoted;
                    if (!quoted && data[end] == ']')
                        break;
                }
            }
            if (end >= data.size())
                break;
            data.replace(begin, end - begin + 1, encoded);
            return;
        }
        throw std::runtime_error("Cannot update descriptor field " + name);
    }

    void UpgradeProject(const Options& options)
    {
        auto request = options.request;
        if (request.external.empty())
            throw std::invalid_argument("Upgrade requires --project FILE.aceproject");
        const auto source = request.external.parent_path();
        const auto original = Projects::ReadProject(request.external);
        const auto version = EngineVersion(request.root);
        const auto to = version.substr(0, version.rfind('.'));
        const auto& from = original.engine;
        if (from == to)
            throw std::runtime_error("Project already targets " + to + ". Use associate to change installations");
        if (!((from == "0.3" && to == "0.4") || (from == "0.4" && to == "0.5")))
            throw std::runtime_error("No schema-1 upgrade from " + from + " to " + to);
        if (Within(options.output, source))
            throw std::runtime_error("Choose an upgrade destination outside the original project");
        const auto stage = Reserve(options.output);
        try
        {
            CopyProject(source, stage);
            std::ostringstream report;
            report << "Ace upgrade 1\n" << original.name << "  " << from << " -> " << version << '\n';
            Migrate(stage, request.external.filename(), from, to, report);
            if (fs::is_directory(stage / "Plugins"))
                for (const auto& entry : fs::directory_iterator(stage / "Plugins"))
                {
                    const auto plugin = entry.path() / (entry.path().filename().string() + ".aceplugin");
                    if (fs::is_regular_file(plugin))
                        Migrate(stage, plugin.lexically_relative(stage), from, to, report);
                }
            request.external = stage / request.external.filename();
            request.targets.clear();
            request.tests = false;
            request.client = true;
            request.shipping = false;
            Associate(request);
            request.configuration = "Release";
            request.shipping = true;
            request.targets = {"AceLauncher"};
            Resolve(request);
            report << "Development and shipping dependencies resolved. Rebuild and test before switching projects.\n";
            WriteChanged(stage / "Saved/Upgrade/Report.txt", report.str());
            Publish(stage, options.output);
            std::cout << report.str() << "Upgraded copy " << options.output.generic_string() << '\n';
        }
        catch (const std::exception& error)
        {
            throw std::runtime_error("Upgrade failed. Original project unchanged. Incomplete copy at "
                + stage.string() + "\n" + error.what());
        }
    }
}
