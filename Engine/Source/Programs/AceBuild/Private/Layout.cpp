#include "Executor.h"

namespace Ace::Build
{
    Paths Layout(const Request& request, const std::string& project, bool native)
    {
        const auto external = !request.external.empty();
        fs::path suffix = external ? fs::path(request.configuration) : fs::path(project) / request.configuration;
        if (native && !external)
            suffix /= "Native";
        if (request.shipping)
            suffix /= "Shipping";
        if (!request.client)
            suffix /= "Headless";
        if (!request.tests && request.targets.empty())
            suffix /= "NoTests";
        if (request.targets == Names{"AceEditor", "AceLauncher"})
            suffix /= "Editor";
        else
            for (const auto& target : request.targets)
                suffix /= target;
        const auto base = external ? request.external.parent_path() : request.root / "Engine";
        const auto bin = base / "Binaries" / request.platform;
        return {base / "Intermediate/AceBuild" / request.platform / suffix,
            (external ? bin : bin / "AceBuild") / suffix, base / "Intermediate/AceCache/Objects"};
    }
}
