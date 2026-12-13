#include <Core/BuildInfo.h>

#include <cstdio>

int main()
{
    const auto build = Ace::GetBuildIdentifier();
    std::printf("AceBench | %.*s\n", static_cast<int>(build.size()), build.data());
    return 0;
}
