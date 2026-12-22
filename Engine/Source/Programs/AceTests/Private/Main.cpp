#include <Core/Diagnostics.h>

#include <exception>
#include <iostream>
#include <string_view>

#define ACE_SUITE(name, entry) void entry();
#include "TestSuites.inc"
#undef ACE_SUITE

int main(int argc, char** argv)
{
    const struct { std::string_view name; void (*run)(); } suites[] = {
#define ACE_SUITE(name, entry) {name, entry},
#include "TestSuites.inc"
#undef ACE_SUITE
    };
    bool ran = false;
    for (const auto& suite : suites)
    {
        if (argc != 1 && (argc != 2 || suite.name != argv[1]))
            continue;
        try
        {
            suite.run();
            ran = true;
            std::cout << suite.name << " passed\n";
        }
        catch (const std::exception& error)
        {
            Ace::Log(Ace::LogLevel::Error, suite.name, error.what());
            return 1;
        }
    }
    if (!ran)
    {
        Ace::Log(Ace::LogLevel::Error, "AceTests", "Expected zero arguments or a single test suite name");
        return 1;
    }
    return 0;
}
