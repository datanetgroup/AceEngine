#include "Compiler.h"

#include <fstream>
#include <iostream>
#include <stdexcept>

int main(int argc, char** argv)
{
    using namespace Ace::ReflectTool;
    try
    {
        std::string module;
        fs::path output;
        bool check = false, strip = false;
        std::vector<fs::path> headers;
        for (int i = 1; i < argc; ++i)
        {
            const std::string arg = argv[i];
            if (arg == "--module" && i + 1 < argc)
                module = argv[++i];
            else if (arg == "--output" && i + 1 < argc)
                output = argv[++i];
            else if (arg == "--check")
                check = true;
            else if (arg == "--strip-editor")
                strip = true;
            else if (arg.starts_with("--"))
                throw std::invalid_argument("Unknown or incomplete option " + arg);
            else
                headers.emplace_back(arg);
        }
        if (output.extension() != ".cpp" || module.empty() || headers.empty())
            throw std::invalid_argument("AceReflect --module NAME --output FILE.cpp [--strip-editor] [--check] Public/NAME/Type.h ...");
        const auto generated = Compile(module, headers, strip);
        std::ifstream old(output, std::ios::binary);
        if (old && std::string(std::istreambuf_iterator<char>{old}, {}) == generated)
            return 0;
        old.close();
        if (check)
            throw std::runtime_error("Stale generated file " + output.string());
        if (!output.parent_path().empty())
            fs::create_directories(output.parent_path());
        std::ofstream file(output, std::ios::binary);
        file << generated;
        file.close();
        if (!file)
            throw std::runtime_error("Cannot write " + output.string());
        return 0;
    }
    catch (const std::exception& error)
    {
        std::cerr << "AceReflect: " << error.what() << '\n';
        return 1;
    }
}
