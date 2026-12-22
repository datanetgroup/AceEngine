#pragma once

#include <map>
#include <string>
#include <string_view>

namespace Ace::Bench
{
    int RunHold(const std::map<std::string_view, std::string>& args);
}
