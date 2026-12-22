#pragma once

#include <LevelEditor/Project.h>

namespace Ace::Edit
{
    int Run(Project project, const fs::path& executable, std::span<const std::string> arguments);
}
