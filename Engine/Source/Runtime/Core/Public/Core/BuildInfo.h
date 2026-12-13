#pragma once

#include <string_view>

namespace Ace
{
    [[nodiscard]] std::string_view GetBuildIdentifier() noexcept;
}
