#include "Distribution.h"
#include "Toolchain.h"
#include <Core/Path.h>

#include <algorithm>
#include <chrono>
#include <cstdlib>
#include <fstream>
#include <iomanip>
#include <iostream>
#include <sstream>
#include <stdexcept>

namespace Ace::Build
{
    namespace
    {
        const fs::path Manifest = "Ace.install";
        const fs::path Association = "Saved/AceBuild/Engine.txt";

        void Copy(const fs::path& from, const fs::path& to)
        {
            if (fs::is_symlink(from) || !fs::is_regular_file(from))
                throw std::runtime_error("Expected a regular file " + from.string());
            fs::create_directories(to.parent_path());
            fs::copy_file(from, to);
        }

        // Match the compiler and runtime ABI by contents, independent of the
        // CLion installation directory. Never run a guessed, incompatible tool.
        std::string Fingerprint()
        {
            const auto bin = fs::path(Tools::Compiler).parent_path();
            std::string hashes;
            for (const auto* file : {"c++.exe", "ld.exe", "as.exe", "libstdc++-6.dll", "libgcc_s_seh-1.dll",
                                     "libwinpthread-1.dll"})
                hashes += HashFile(bin / file);
            hashes += HashFile(Tools::Frontend());
            return HashText(hashes);
        }

        void SelectCompiler()
        {
            if (const auto path = std::getenv("ACE_MINGW_BIN"); path && *path)
            {
                const auto bin = fs::absolute(path).lexically_normal();
                Tools::Compiler = (bin / "c++.exe").generic_string();
                Tools::Linker = (bin / "ld.exe").generic_string();
            }
            if (!fs::is_regular_file(Tools::Compiler) || !fs::is_regular_file(Tools::Linker))
                throw std::runtime_error("Set ACE_MINGW_BIN to the matching MinGW " + std::string(Tools::Version)
                    + " bin directory. Cannot use " + Tools::Compiler);
        }

        std::string CompilerLabel()
        {
            return std::string("Windows x64 ") + Tools::CompilerId + " " + Tools::Version + " ";
        }

        std::ifstream Header(const fs::path& root, bool checkToolchain)
        {
            std::ifstream input(root / Manifest);
            std::string header, version, compiler;
            if (!std::getline(input, header) || header != "AceInstall 1" || !std::getline(input, version)
                || version != EngineVersion(root) || !std::getline(input, compiler) || compiler.empty())
                throw std::runtime_error("Missing or incompatible Ace.install under " + root.string());
            if (checkToolchain)
                SelectCompiler();
            const auto label = CompilerLabel();
            if (!compiler.starts_with(label) || !IsDigest(compiler.substr(label.size()))
                || (checkToolchain && compiler != label + Fingerprint()))
                throw std::runtime_error("Incompatible compiler for " + version + ". Expected " + compiler
                    + ". Set ACE_MINGW_BIN to the matching toolchain");
            return input;
        }

        std::map<std::string, fs::path> Files(const fs::path& root)
        {
            std::map<std::string, fs::path> files;
            for (const auto& entry : fs::recursive_directory_iterator(root))
            {
                const auto& file = entry.path();
                const auto relative = file.lexically_relative(root);
                if (entry.is_symlink() || (!entry.is_regular_file() && !entry.is_directory()))
                    throw std::runtime_error("Unexpected installation entry " + file.string());
                if (entry.is_regular_file() && relative != Manifest)
                    files.emplace(relative.generic_string(), file);
            }
            return files;
        }

        void SaveManifest(const fs::path& directory)
        {
            std::ostringstream data;
            data << "AceInstall 1\n" << EngineVersion(directory) << '\n' << CompilerLabel() << Fingerprint() << '\n';
            for (const auto& [relative, file] : Files(directory))
                data << HashFile(file) << ' ' << std::quoted(relative) << '\n';
            WriteChanged(directory / Manifest, data.str());
        }

        void Archive(const Options& options, const Paths& paths, const Plan& plan, const fs::path& stage)
        {
            if (Direct(options, paths, plan, false))
                throw std::runtime_error("Engine compilation failed");
            const auto ar = (fs::path(Tools::Compiler).parent_path() / "ar.exe").generic_string();
            for (const auto& [relative, inputs] : plan.archives)
            {
                const auto file = stage / relative;
                if (fs::exists(file))
                    continue;
                fs::create_directories(file.parent_path());
                Names args{ar, "rcsD", file.generic_string()};
                args.insert(args.end(), inputs.begin(), inputs.end());
                if (inputs.empty() || Run(args, paths.intermediate, options.verbose) || !fs::file_size(file))
                    throw std::runtime_error("Cannot archive " + file.string());
            }
        }

        // Determine the engine API from the selected examples' module closures.
        // Private engine sources and project-local code never enter an archive.
        void BuildLibraries(const Options& options, const Names& examples, const fs::path& stage,
                            std::set<fs::path>& files)
        {
            auto build = options;
            auto& request = build.request;
            const auto base = request.root / "Engine/Intermediate";
            for (const std::string profile : {"Debug", "Release", "Shipping"})
            {
                request.shipping = profile == "Shipping";
                request.configuration = request.shipping ? "Release" : profile;
                if (request.shipping)
                    request.targets = {"AceLauncher"};
                const Paths paths{base / "Distribution" / profile, {}, base / "AceCache/Objects"};
                const BuildLock lock(paths.intermediate);
                for (const auto& example : examples)
                {
                    Projects::RequireName(example);
                    request.project = example;
                    const auto graph = Resolve(request);
                    for (const auto& file : graph.inputs)
                        if (*file.begin() == "Games" || std::ranges::find(file, "Private") == file.end())
                            files.insert(file);
                    std::cout << "Archiving " << profile << " dependencies for " << example << std::endl;
                    Archive(build, paths, MakeLibraries(graph, build, paths), stage);
                }
            }
        }

        void CheckAssociation(Request& request, bool selectRoot)
        {
            const auto record = request.external.parent_path() / Association;
            if (!fs::exists(record))
                return;
            std::ifstream input(record);
            std::string header, version, path, extra;
            if (!std::getline(input, header) || !std::getline(input, version) || !std::getline(input, path)
                || std::getline(input, extra) || header != "AceAssociation 1" || !fs::path(path).is_absolute()
                || !fs::is_regular_file(fs::path(path) / "Engine/Build/Version.txt")
                || (!selectRoot && !fs::equivalent(request.root, path)) || EngineVersion(path) != version)
                throw std::runtime_error("Stale engine association " + record.string()
                    + ". Run AceBuild associate --project FILE with the intended engine");
            if (selectRoot)
                request.root = fs::path(path).lexically_normal();
        }
    }

    fs::path Reserve(const fs::path& destination)
    {
        if (destination.empty() || fs::exists(destination))
            throw std::runtime_error("Refusing to overwrite " + destination.string());
        const auto id = std::chrono::steady_clock::now().time_since_epoch().count();
        const fs::path temporary = destination.string() + ".partial-" + std::to_string(id);
        fs::create_directories(destination.parent_path());
        if (!fs::create_directory(temporary))
            throw std::runtime_error("Cannot reserve " + temporary.string());
        return temporary;
    }

    void CopyTree(const fs::path& source, const fs::path& output)
    {
        if (!fs::is_directory(source) || fs::is_symlink(source) || Within(output, source))
            throw std::runtime_error("Cannot copy directory " + source.string() + " to " + output.string());
        for (const auto& entry : fs::recursive_directory_iterator(source))
        {
            if (entry.is_symlink())
                throw std::runtime_error("Unsupported linked entry " + entry.path().string());
            if (!entry.is_directory())
                Copy(entry.path(), output / entry.path().lexically_relative(source));
        }
    }

    void CopyRuntimeNotices(const fs::path& output)
    {
        const auto licenses = fs::path(Tools::Compiler).parent_path().parent_path() / "licenses";
        for (const auto* group : {"crt", "gcc", "winpthreads"})
        {
            if (fs::is_directory(licenses / group))
                CopyTree(licenses / group, output / "Licenses/MinGW" / group);
            else
                std::cerr << "MinGW runtime notices unavailable under " << (licenses / group).string() << '\n';
        }
    }

    void SelectEngine(Options& options, const std::string& action, bool explicitRoot)
    {
        auto& request = options.request;
        const auto bundled = options.executable.parent_path().parent_path();
        const bool installedHost = fs::is_regular_file(bundled / Manifest);
        if (!explicitRoot && installedHost)
            request.root = bundled;
        const fs::path project(request.project);
        if (project.extension() == ".aceproject" && (project.is_absolute() || installedHost
            || action == "associate" || action == "upgrade"))
        {
            request.external = fs::absolute(project).lexically_normal();
            if (!fs::is_regular_file(request.external))
                throw std::invalid_argument("Missing project " + request.external.string());
            if (action != "associate" && action != "upgrade")
                CheckAssociation(request, !explicitRoot && !installedHost);
        }
        request.installed = fs::is_regular_file(request.root / Manifest);
        if (action == "verify-install")
            return;
        if (action == "install")
        {
            if (request.installed)
                throw std::runtime_error("Install requires an engine source checkout");
            return;
        }
        if (action == "new" && options.output.empty() && request.installed)
            throw std::invalid_argument("Use new --output DIR outside the engine installation");
        if (request.installed)
        {
            if ((!options.output.empty() && Within(options.output, request.root))
                || (!request.external.empty() && Within(request.external, request.root)))
                throw std::runtime_error("Choose a project and output outside the engine installation");
            if (request.external.empty() && action != "new" && action != "example")
                throw std::invalid_argument("Select an external .aceproject or copy an example with example --output DIR");
            Header(request.root, action == "build" || action == "generate" || action == "package");
            if (HashFile(options.executable) != HashFile(request.root / "Bin/AceBuild.exe"))
                throw std::runtime_error("Incompatible AceBuild. Use " + (request.root / "Bin/AceBuild.exe").string());
        }
    }

    void VerifyInstallation(const fs::path& directory)
    {
        auto input = Header(directory, false);
        auto files = Files(directory);
        const auto count = files.size();
        for (const auto* required : {"Bin/AceBuild.exe", "Bin/AceReflect.exe", "Engine/Build/Version.txt",
                                     "Engine/Config/BaseEngine.ini", "Engine/Libraries/Windows/Debug/Modules/libCore.a"})
            if (!files.contains(required))
                throw std::runtime_error("Missing installed file " + std::string(required));
        for (std::string line; std::getline(input, line);)
        {
            std::istringstream parser(line);
            std::string digest, name, extra;
            if (!(parser >> digest >> std::quoted(name)) || parser >> extra || !IsDigest(digest))
                throw std::runtime_error("Malformed Ace.install file record");
            const auto entry = files.extract(name);
            if (!entry || HashFile(entry.mapped()) != digest)
                throw std::runtime_error("Missing, duplicate or changed installed file " + name);
        }
        if (!input.eof() || !files.empty())
            throw std::runtime_error("Incomplete installation inventory or unlisted files");
        std::cout << "Verified Ace " << EngineVersion(directory) << ", " << count << " installed files\n";
    }

    void Install(const Options& options)
    {
        const auto& root = options.request.root;
        Projects::Descriptor distribution(root / "Engine/Build/Distribution.json");
        const auto examples = distribution.List("examples");
        const auto templates = distribution.List("templates");
        std::set<fs::path> files;
        for (const auto& file : distribution.List("files"))
        {
            Projects::RequireRelative(file);
            files.emplace(file);
        }
        distribution.Finish();
        const auto stage = Reserve(options.output);
        SelectCompiler();
        PrepareEnvironment();
        for (const auto* name : {"AceBuild.exe", "AceReflect.exe"})
            Copy(options.executable.parent_path() / name, stage / "Bin" / name);
        const auto hub = options.executable.parent_path() / "AceHub.exe";
        if (fs::is_regular_file(hub))
            Copy(hub, stage / "Bin/AceHub.exe");
        for (const auto* dll : {"libgcc_s_seh-1.dll", "libstdc++-6.dll", "libwinpthread-1.dll"})
            Copy(fs::path(Tools::Compiler).parent_path() / dll, stage / "Bin" / dll);
        CopyRuntimeNotices(stage);
        for (const auto& name : templates)
        {
            Projects::RequireName(name);
            const auto dir = fs::path("Engine/Build/Templates") / name;
            CopyTree(root / dir, stage / dir);
        }
        BuildLibraries(options, examples, stage, files);
        for (const auto& file : files)
        {
            const auto target = *file.begin() == "Games" ? fs::path("Examples") / file.lexically_relative("Games") : file;
            Copy(root / file, stage / target);
        }
        SaveManifest(stage);
        VerifyInstallation(stage);
        Publish(stage, options.output);
        std::cout << "Installed " << (options.output / "Bin/AceBuild.exe").generic_string() << '\n';
    }

    void Associate(const Request& request)
    {
        if (request.external.empty())
            throw std::invalid_argument("Use associate --project FILE.aceproject");
        const auto graph = Resolve(request);
        const auto file = request.external.parent_path() / Association;
        const auto temp = file.string() + ".part";
        WriteChanged(temp, "AceAssociation 1\n" + graph.version + "\n" + request.root.generic_string() + "\n");
        Replace(temp, file);
        std::cout << "Associated " << graph.project.name << " with Ace " << graph.version << '\n';
    }

    void CopyExample(const Options& options)
    {
        const auto& name = options.request.project;
        Projects::RequireName(name);
        if (!options.request.installed)
            throw std::runtime_error("Use the installed AceBuild to copy a bundled example");
        const auto source = options.request.root / "Examples" / name;
        if (!fs::is_regular_file(source / (name + ".aceproject")))
            throw std::runtime_error("Missing installed example " + name);
        const auto stage = Reserve(options.output);
        CopyTree(source, stage);
        auto request = options.request;
        request.tests = false;
        request.external = stage / (name + ".aceproject");
        Associate(request);
        Publish(stage, options.output);
        std::cout << "Created " << (options.output / request.external.filename()).generic_string() << '\n';
    }
}
