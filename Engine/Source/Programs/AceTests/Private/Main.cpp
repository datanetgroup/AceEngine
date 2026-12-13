#include <Core/BuildInfo.h>

#include <cstdio>

int main()
{
    const auto build = Ace::GetBuildIdentifier();
    if (!build.starts_with("Ace Engine ") || build.find(" |  | ") != std::string_view::npos)
    {
        std::fputs("Missing engine name or build configuration\n", stderr);
        return 1;
    }
    return 0;
}
