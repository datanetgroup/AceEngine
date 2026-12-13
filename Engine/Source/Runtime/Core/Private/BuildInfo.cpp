#include <Core/BuildInfo.h>

namespace Ace
{
    std::string_view GetBuildIdentifier() noexcept
    {
        return "Ace Engine " ACE_VERSION " | " ACE_CONFIG " | " ACE_COMPILER;
    }
}
