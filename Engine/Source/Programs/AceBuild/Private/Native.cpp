#include "Executor.h"
#include "Toolchain.h"

#include <algorithm>
#include <atomic>
#include <cstdlib>
#include <fstream>
#include <iostream>
#include <mutex>
#include <sstream>
#include <stdexcept>
#include <syncstream>
#include <thread>

namespace Ace::Build
{
    namespace
    {
        std::string Read(const fs::path& file)
        {
            std::ifstream input(file, std::ios::binary);
            if (!input)
                return {};
            return {std::istreambuf_iterator<char>{input}, {}};
        }

        // GCC's response file reader consumes backslashes even inside quotes.
        // Each entry occupies a single line. This also keeps full commands
        // available for a programmer diagnosing a failure.
        std::string Response(const Names& args)
        {
            std::string text;
            for (const auto& arg : args)
            {
                text.push_back('"');
                for (char c : arg)
                {
                    if (c == '"' || c == '\\')
                        text.push_back('\\');
                    text.push_back(c);
                }
                text += "\"\n";
            }
            return text;
        }

        // -MT ace fixes the left side, leaving drive-letter colons untouched.
        // Make escapes spaces and #, doubles $, and folds long lines.
        Names Dependencies(std::string_view text)
        {
            if (!text.starts_with("ace:"))
                return {};
            Names files;
            std::string word;
            for (std::size_t i = 4; i < text.size(); ++i)
            {
                char c = text[i];
                if (c == '\\' && i + 1 < text.size())
                {
                    const char next = text[i + 1];
                    if (next == '\r' || next == '\n')
                        continue;
                    if (next == ' ' || next == '\t' || next == '#' || next == '\\')
                    {
                        word.push_back(next);
                        ++i;
                        continue;
                    }
                }
                if (c == '$' && i + 1 < text.size() && text[i + 1] == '$')
                    ++i;
                if (c == ' ' || c == '\t' || c == '\r' || c == '\n')
                {
                    if (!word.empty())
                        files.push_back(std::move(word));
                    word.clear();
                }
                else
                    word.push_back(c);
            }
            if (!word.empty())
                files.push_back(std::move(word));
            return files;
        }

        // One digest per shared header in this build. Generated files are
        // finished before compile workers start and link reads fresh objects.
        class Inputs
        {
        public:
            std::string Hash(const fs::path& file)
            {
                const auto name = file.lexically_normal().generic_string();
                {
                    const std::lock_guard lock(mutex);
                    if (const auto found = hashes.find(name); found != hashes.end())
                        return found->second;
                }
                const auto hash = HashFile(file);
                const std::lock_guard lock(mutex);
                return hashes.emplace(name, hash).first->second;
            }

            // A newly added header can shadow one recorded in a depfile.
            // Include the set of header names, without invalidating unrelated
            // translation units when an existing header changes contents.
            std::string Headers(const fs::path& folder)
            {
                const auto name = folder.generic_string();
                {
                    const std::lock_guard lock(mutex);
                    if (const auto found = folders.find(name); found != folders.end())
                        return found->second;
                }
                Names entries;
                if (fs::is_directory(folder))
                    for (const auto& entry : fs::recursive_directory_iterator(folder))
                    {
                        const auto ext = entry.path().extension();
                        if (entry.is_regular_file() && (ext == ".h" || ext == ".hpp" || ext == ".inc" || ext == ".inl"))
                            entries.push_back(entry.path().generic_string());
                    }
                std::ranges::sort(entries);
                auto hash = HashText(Response(entries));
                const std::lock_guard lock(mutex);
                return folders.emplace(name, hash).first->second;
            }

        private:
            std::mutex mutex;
            std::map<std::string, std::string> hashes, folders;
        };

        std::string Toolchain()
        {
            std::string data = "AceBuild native 1\n";
            data += std::string(Tools::CompilerId) + ' ' + Tools::Version + '\n';
            const auto bin = fs::path(Tools::Compiler).parent_path();
            for (const auto& file : {fs::path(Tools::Compiler), fs::path(Tools::Linker), bin / "as.exe"})
                data += file.generic_string() + ' ' + HashFile(file) + '\n';
            // GCC can update its C++ frontend without changing the driver.
            if (const auto frontend = Tools::Frontend(); fs::is_regular_file(frontend))
                data += frontend.generic_string() + ' ' + HashFile(frontend) + '\n';
            for (const auto* name : {"CPATH", "CPLUS_INCLUDE_PATH", "COMPILER_PATH", "LIBRARY_PATH",
                                      "GCC_EXEC_PREFIX", "SOURCE_DATE_EPOCH"})
                if (const auto value = std::getenv(name))
                    data += std::string(name) + '=' + value + '\n';
            return HashText(data);
        }

        struct Stamp
        {
            std::string inputs, output, dependencies;

            explicit Stamp(const fs::path& file)
            {
                std::ifstream stream(file);
                stream >> inputs >> output >> dependencies;
            }

            bool Matches(const std::string& key, const fs::path& file) const
            {
                return !key.empty() && inputs == key && fs::is_regular_file(file) && HashFile(file) == output;
            }

            void Save(const fs::path& file) const
            {
                const auto temp = file.string() + ".part";
                WriteChanged(temp, inputs + '\n' + output + '\n' + dependencies + '\n');
                Replace(temp, file);
            }
        };

        class Builder
        {
        public:
            Builder(const Options& selected, const Paths& layout)
                : options(selected), paths(layout), tools(Toolchain()), cache(layout.cache) {}

            void Batch(const Plan& plan, Kind kind)
            {
                std::vector<const Action*> actions;
                for (const auto& action : plan.actions)
                    if (action.kind == kind)
                        actions.push_back(&action);
                const auto concurrency = options.jobs ? static_cast<unsigned>(options.jobs)
                    : std::clamp(std::thread::hardware_concurrency(), 1u, 8u);
                std::atomic_size_t next = 0;
                std::atomic_bool stop = false;
                std::exception_ptr error;
                {
                    std::vector<std::jthread> workers;
                    for (std::size_t i = 0; i < std::min<std::size_t>(concurrency, actions.size()); ++i)
                        workers.emplace_back([&] {
                            while (!stop)
                            {
                                const auto index = next++;
                                if (index >= actions.size())
                                    break;
                                try
                                {
                                    Process(*actions[index]);
                                }
                                catch (...)
                                {
                                    if (!stop.exchange(true))
                                        error = std::current_exception();
                                    break;
                                }
                            }
                        });
                }
                if (error)
                    std::rethrow_exception(error);
            }

            void Summary() const
            {
                if (!completed)
                    std::cout << "AceBuild: no work to do.\n";
                std::cout << "Native actions " << completed << ", cache hits " << restored << '\n';
            }

        private:
            std::string Key(const Action& action, const Names& dependencies)
            {
                const bool compile = action.kind == Kind::Compile;
                if (compile && dependencies.empty())
                    return {};
                std::string data = tools + '\n' + paths.intermediate.generic_string() + '\n'
                    + action.label + '\n' + Response(action.arguments) + Response(action.inputs);
                if (action.kind == Kind::Reflect)
                    data += inputs.Hash(action.arguments.front());
                if (compile)
                {
                    data += inputs.Headers(fs::path(action.inputs.at(0)).parent_path());
                    for (const auto& flag : action.arguments)
                        if (flag.starts_with("-I"))
                            data += inputs.Headers(flag.substr(2));
                }
                for (const auto& name : compile ? dependencies : action.inputs)
                {
                    const auto file = paths.intermediate / name;
                    if (!fs::is_regular_file(file))
                        return {};
                    data += name + '\n' + inputs.Hash(file);
                    if (action.kind == Kind::Link)
                        data += Stamp(file.string() + ".state").inputs;
                }
                return HashText(data);
            }

            void Announce(const Action& action, const std::string& why, bool hit = false)
            {
                std::osyncstream out(std::cout);
                if (options.explain)
                    out << "AceBuild explain: " << action.output.generic_string() << " " << why << '\n';
                out << "[" << ++completed << "] ";
                if (hit)
                {
                    ++restored;
                    out << "Restore " << action.output.generic_string();
                }
                else
                    out << action.label;
                out << std::endl;
            }

            void Invoke(const Action& action, const fs::path& partial)
            {
                const auto output = action.output.generic_string();
                Names args, command;
                if (action.kind == Kind::Reflect)
                {
                    command = action.arguments;
                    command.insert(command.end(), {"--output", partial.generic_string()});
                    command.insert(command.end(), action.inputs.begin(), action.inputs.end());
                }
                else
                {
                    if (action.kind == Kind::Compile)
                    {
                        args = action.arguments;
                        args.insert(args.end(), {"-MD", "-MF", output + ".d.part", "-MT", "ace", "-c",
                            action.inputs.at(0), "-o", output + ".part"});
                    }
                    else
                    {
                        if (options.request.installed)
                            args.push_back("-Wl,--whole-archive");
                        args.insert(args.end(), action.inputs.begin(), action.inputs.end());
                        if (options.request.installed)
                            args.push_back("-Wl,--no-whole-archive");
                        args.insert(args.end(), {"-o", output + ".part"});
                        args.insert(args.end(), action.arguments.begin(), action.arguments.end());
                    }
                    const auto rsp = output + ".rsp";
                    WriteChanged(paths.intermediate / rsp, Response(args));
                    command = {Tools::Compiler, "@" + rsp};
                }
                if (Run(command, paths.intermediate, options.verbose) != 0)
                {
                    std::string message = "FAILED: " + output + '\n' + CommandLine(command);
                    if (!args.empty())
                        message += "\n" + std::string(Tools::Compiler) + ' ' + CommandLine(args);
                    throw std::runtime_error(message);
                }
            }

            void Process(const Action& action)
            {
                const auto file = paths.intermediate / action.output;
                fs::create_directories(file.parent_path());
                const auto stateFile = file.string() + ".state";
                const auto depfile = file.string() + ".d";
                const fs::path partial = file.string() + (action.kind == Kind::Reflect ? ".part.cpp" : ".part");
                const bool compile = action.kind == Kind::Compile;
                const bool cached = compile && options.cache;
                Stamp stamp(stateFile);
                Names dependencies;
                if (compile)
                {
                    const auto previous = Read(depfile);
                    if (HashText(previous) == stamp.dependencies)
                        dependencies = Dependencies(previous);
                }
                std::string key = Key(action, dependencies);
                if (stamp.Matches(key, file))
                    return;

                const auto reason = !fs::exists(file) ? "missing output" :
                    key.empty() ? "missing dependencies" :
                    key != stamp.inputs ? "inputs or command changed" : "output changed";
                if (cached && !key.empty())
                {
                    const auto artifact = cache / key.substr(0, 2) / key;
                    const auto digest = Read(artifact.string() + ".sha256");
                    if (!digest.empty() && fs::is_regular_file(artifact) && HashFile(artifact) == digest)
                    {
                        Announce(action, reason, true);
                        fs::copy_file(artifact, partial, fs::copy_options::overwrite_existing);
                        Replace(partial, file);
                        stamp.inputs = key;
                        stamp.output = digest;
                        stamp.Save(stateFile);
                        return;
                    }
                }

                Announce(action, reason);
                if (action.kind == Kind::Copy)
                    fs::copy_file(action.inputs.at(0), partial, fs::copy_options::overwrite_existing);
                else
                    Invoke(action, partial);
                if (compile)
                {
                    const auto bytes = Read(depfile + ".part");
                    dependencies = Dependencies(bytes);
                    key = Key(action, dependencies);
                    if (key.empty() || std::ranges::find(dependencies, action.inputs.front()) == dependencies.end())
                        throw std::runtime_error("Missing or invalid compiler dependencies for " + file.string());
                    stamp.dependencies = HashText(bytes);
                    Replace(depfile + ".part", depfile);
                }
                if (key.empty())
                    throw std::runtime_error("Missing build inputs for " + file.string());
                stamp.inputs = key;
                stamp.output = HashFile(partial);
                Replace(partial, file);
                if (cached)
                {
                    const auto artifact = cache / key.substr(0, 2) / key;
                    fs::create_directories(artifact.parent_path());
                    const auto temp = artifact.string() + ".part";
                    fs::copy_file(file, temp, fs::copy_options::overwrite_existing);
                    Replace(temp, artifact);
                    WriteChanged(artifact.string() + ".sha256", stamp.output);
                }
                stamp.Save(stateFile);
            }

            const Options& options;
            const Paths& paths;
            std::string tools;
            fs::path cache;
            Inputs inputs;
            std::atomic_uint completed{}, restored{};
        };
    }

    int Direct(const Options& options, const Paths& paths, const Plan& plan, bool tests)
    {
        Builder builder(options, paths);
        for (auto kind : {Kind::Reflect, Kind::Compile, Kind::Link, Kind::Copy})
            builder.Batch(plan, kind);
        builder.Summary();
        if (!tests)
            return 0;
        // Only the compatibility test harness needs CMake/CTest.
        if (Run(plan.registerTests, paths.intermediate, options.verbose) != 0)
            throw std::runtime_error("Failed to register tests");
        return Run(plan.runTests, paths.intermediate, options.verbose);
    }

    void Clean(const Paths& paths, const Plan& plan)
    {
        // Preserve the depfile and stamp for a verified cache restore. Delete
        // only declared outputs and the transient files from their own actions.
        for (const auto& action : plan.actions)
        {
            const auto file = paths.intermediate / action.output;
            for (const auto suffix : {"", ".rsp", ".part", ".part.cpp", ".d.part", ".state.part"})
            {
                const auto item = file.string() + suffix;
                if (fs::is_regular_file(item))
                    fs::remove(item);
            }
        }
        std::cout << "Cleaned native build " << paths.binaries.generic_string() << '\n';
    }
}
