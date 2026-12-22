#include <Core/BuildInfo.h>
#include <Core/Path.h>
#include <TestSupport/Checks.h>

void CheckBuild()
{
    const auto build = Ace::GetBuildIdentifier();
    Ace::Test::Check(build.starts_with("Ace Engine ") && build.find(" |  | ") == std::string_view::npos,
        "Missing engine name or build configuration");

    namespace fs = std::filesystem;
    const auto location = fs::current_path();
    const auto next = location / "New project" / "Saved" / "Level.acescene";
    Ace::Test::Check(Ace::Within(location, location) && Ace::Within(next, location)
        && Ace::ResolvedPath(next) == Ace::ResolvedPath(location) / next.lexically_relative(location),
        "Resolving a missing output must retain all the path components");
    Ace::Test::Check(!Ace::Within(next, location / "New") && !Ace::Within(location, location / "Child"),
        "A similar prefix is not a parent directory");
}
