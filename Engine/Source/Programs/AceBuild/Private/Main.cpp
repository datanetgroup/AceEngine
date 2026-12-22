#include "Executor.h"
#include "Distribution.h"
#include "Toolchain.h"

#include <algorithm>
#include <charconv>
#include <iostream>
#include <stdexcept>
#include <string_view>

namespace Ace::Build
{
    namespace
    {
        void Help()
        {
            std::cout << R"(AceBuild new|list|generate|build|test|clean|package --project NAME
  --root DIR                  Engine checkout or versioned installation
  --project NAME|FILE         Game name or .aceproject path (absolute for external projects)
  --config Debug|Release      Default Debug
  --platform Windows          Native compiler comes from the bootstrap
  --plugins none|NAME,...     Select the exact project plugins, or set them for new
  --target NAME               Build one program, e.g. AceBench or AceLauncher
  --headless                  Exclude the Windows client and its graphics tests
  --no-tests                  Omit test objects and the runner
  --flag OPTION               Additional GCC compile flag, repeatable
  --executor native|ninja     Select the built-in executor or Ninja (default)
  --profile NAME              Native editor, development, shipping or headless build
  package --output NEW_DIR    Stage a shipping game, symbols and diagnostics
  --scene FILE.acescene       Package an editable scene instead of the project default
  verify --output DIR         Verify a package against its file manifest
  install --output NEW_DIR    Build an engine installation from this checkout
  verify-install --root DIR   Verify installed headers, libraries, tools and examples
  new --output NEW_DIR        Create an external game (--template basic or blank)
  example --output NEW_DIR    Copy a bundled example selected by --project NAME
  associate --project FILE    Associate a compatible external project with this engine
  add-module --name NAME      Add a runtime module to the selected project
  add-plugin --name NAME      Add a local runtime and editor plugin to the project
  enable-plugin --name NAME   Enable a plugin in the project descriptor
  disable-plugin --name NAME  Remove a plugin reference without deleting any assets
  upgrade --output NEW_DIR    Migrate a copy of --project FILE and preserve originals
  --no-cache                  Skip reading and writing the native object cache
  --jobs N                    Maximum simultaneous actions
  --explain                   Show why an action was scheduled
  --verbose                   Print complete commands
  resolve --output DIR        Write CMake compatibility inputs for a selected graph
)";
        }

        Names ParsePlugins(std::string_view list)
        {
            Names result;
            if (list == "none")
                return result;
            for (;;)
            {
                const auto comma = list.find(',');
                const std::string name(list.substr(0, comma));
                Projects::RequireName(name);
                if (std::ranges::find(result, name) != result.end())
                    throw std::invalid_argument("Duplicate plugin " + name);
                result.push_back(name);
                if (comma == list.npos)
                    return result;
                list.remove_prefix(comma + 1);
            }
        }

        Options Parse(const std::string& action, int argc, char** argv)
        {
            Options options;
            auto& request = options.request;
            options.executable = Executable(argv[0]);
            request.root = fs::current_path();
            request.platform = Tools::System;
            request.configuration = "Debug";
            std::set<std::string> seen;
            for (int i = 2; i < argc; ++i)
            {
                const std::string option = argv[i];
                if (option != "--flag" && !seen.insert(option).second)
                    throw std::invalid_argument("Repeated option " + option);
                const auto value = [&]() {
                    if (++i >= argc || !*argv[i] || std::string_view(argv[i]).starts_with("--"))
                        throw std::invalid_argument("Missing value for " + option);
                    return std::string(argv[i]);
                };
                if (option == "--project")
                    request.project = value();
                else if (option == "--root")
                {
                    request.root = fs::absolute(value()).lexically_normal();
                    if (!fs::is_directory(request.root))
                        throw std::invalid_argument("Missing engine directory " + request.root.string());
                }
                else if (option == "--output" && (action == "resolve" || action == "package" || action == "verify"
                    || action == "new" || action == "install" || action == "example" || action == "upgrade"))
                    options.output = fs::absolute(value()).lexically_normal();
                else if (option == "--name" && (action == "add-plugin" || action == "add-module"
                    || action == "enable-plugin" || action == "disable-plugin"))
                    options.name = value();
                else if (option == "--template" && action == "new")
                    options.projectTemplate = value();
                else if (option == "--scene" && action == "package")
                    options.scene = fs::absolute(value()).lexically_normal();
                else if (option == "--profile")
                    options.profile = value();
                else if (option == "--platform")
                    request.platform = value();
                else if (option == "--config")
                    request.configuration = value();
                else if (option == "--target")
                    request.targets.push_back(value());
                else if (option == "--headless")
                    request.client = false;
                else if (option == "--no-tests")
                    request.tests = false;
                else if (option == "--plugins")
                {
                    options.selectPlugins = true;
                    options.plugins = ParsePlugins(value());
                }
                else if (option == "--executor")
                {
                    const auto name = value();
                    if (name != "native" && name != "ninja")
                        throw std::invalid_argument("Expected --executor native or ninja");
                    options.native = name == "native";
                }
                else if (option == "--no-cache")
                    options.cache = false;
                else if (option == "--explain")
                    options.explain = true;
                else if (option == "--verbose")
                    options.verbose = true;
                else if (option == "--jobs")
                {
                    const auto text = value();
                    const auto end = text.data() + text.size();
                    const auto [pos, error] = std::from_chars(text.data(), end, options.jobs);
                    if (error != std::errc{} || pos != end || options.jobs < 1 || options.jobs > 1024)
                        throw std::invalid_argument("Expected --jobs between 1 and 1024");
                }
                else if (option == "--flag")
                {
                    const auto flag = value();
                    if (flag.size() < 2 || flag[0] != '-' || flag.find_first_not_of(
                        "-+_.,=ABCDEFGHIJKLMNOPQRSTUVWXYZabcdefghijklmnopqrstuvwxyz0123456789") != flag.npos
                        || std::string_view("WDOgf").find(flag[1]) == std::string_view::npos)
                        throw std::invalid_argument("Expected a single -W, -D, -O, -g or -f compile option");
                    options.flags.push_back(flag);
                }
                else
                    throw std::invalid_argument("Unknown option " + option);
            }
            if ((action == "package" || action == "verify" || action == "install" || action == "example"
                || action == "upgrade" || action == "resolve") && options.output.empty())
                throw std::invalid_argument("Specify --output DIR");
            if (action == "verify")
                return options;
            SelectEngine(options, action, seen.contains("--root"));
            if (action == "install" || action == "verify-install")
            {
                if (!request.project.empty() || !options.profile.empty() || seen.contains("--config")
                    || !request.targets.empty() || seen.contains("--plugins") || seen.contains("--executor")
                    || !request.client || !request.tests || !options.flags.empty() || request.platform != "Windows")
                    throw std::invalid_argument("Installation uses the complete Windows tool and library set");
                options.native = true;
                request.tests = false;
                return options;
            }
            if (!request.external.empty())
            {
                if (action == "resolve" || action == "test" || (seen.contains("--executor") && !options.native))
                    throw std::invalid_argument("External projects use native builds. Run program checks directly");
                options.native = true;
                request.tests = false;
            }
            if (action == "add-plugin" || action == "add-module" || action == "enable-plugin" || action == "disable-plugin")
                Projects::RequireName(options.name);
            if (action == "package")
            {
                if (options.profile.empty())
                    options.profile = "shipping";
                if (options.profile != "shipping" && options.profile != "development")
                    throw std::invalid_argument("Packaging expects shipping or development");
                if (fs::exists(options.output))
                    throw std::invalid_argument("Refusing to overwrite " + options.output.string());
            }
            if (!options.profile.empty())
            {
                if ((action != "build" && action != "generate" && action != "clean"
                    && action != "package" && action != "list") || seen.contains("--target")
                    || seen.contains("--headless") || (seen.contains("--executor") && !options.native))
                    throw std::invalid_argument("Use --profile with a native build, package, generate, list or clean");
                options.native = true;
                request.tests = false;
                if (options.profile == "editor")
                    request.targets = {"AceEditor", "AceLauncher"};
                else if (options.profile == "development" || options.profile == "shipping")
                {
                    request.targets = {"AceLauncher"};
                    request.shipping = options.profile == "shipping";
                    if (request.shipping)
                    {
                        if (seen.contains("--config") && request.configuration != "Release")
                            throw std::invalid_argument("Shipping requires Release");
                        request.configuration = "Release";
                    }
                }
                else if (options.profile == "headless")
                    request.client = false;
                else
                    throw std::invalid_argument("Expected profile editor, development, shipping or headless");
            }
            if (!options.cache && !options.native)
                throw std::invalid_argument("--no-cache requires --executor native");
            if (request.project.empty())
                throw std::invalid_argument("Select --project NAME or FILE.aceproject");
            if (request.targets == Names{"AceTests"})
            {
                if (!request.tests)
                    throw std::invalid_argument("AceTests requires tests enabled");
                request.targets.clear();
            }
            else if (!request.targets.empty())
                request.tests = false;
            if (request.configuration != "Debug" && request.configuration != "Release")
                throw std::invalid_argument("Expected Debug or Release");
            Projects::RequireName(request.platform);
            return options;
        }
    }
}

int main(int argc, char** argv)
{
    using namespace Ace::Build;
    try
    {
        const std::string action = argc > 1 ? argv[1] : "--help";
        if (action == "--help")
        {
            Help();
            return 0;
        }
        const Names actions{"list", "resolve", "generate", "build", "test", "clean", "new", "package", "verify",
            "install", "verify-install", "associate", "example", "upgrade", "add-module", "add-plugin",
            "enable-plugin", "disable-plugin"};
        if (std::ranges::find(actions, action) == actions.end())
            throw std::invalid_argument("Unknown action " + action);
        return Execute(action, Parse(action, argc, argv));
    }
    catch (const std::exception& error)
    {
        std::cerr << "AceBuild: " << error.what() << '\n';
        return 1;
    }
}
