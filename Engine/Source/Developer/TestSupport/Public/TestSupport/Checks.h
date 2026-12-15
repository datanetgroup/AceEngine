#pragma once

#include <source_location>
#include <stdexcept>
#include <string>
#include <string_view>

namespace Ace::Test
{
    inline void Check(bool success, std::string_view message,
                      std::source_location where = std::source_location::current())
    {
        if (!success)
            throw std::runtime_error(std::string(where.file_name()) + ":" + std::to_string(where.line())
                + ": " + std::string(message));
    }

    template<class Exception = std::exception>
    void ExpectThrow(auto operation, std::string_view message,
                     std::source_location where = std::source_location::current())
    {
        try { operation(); }
        catch (const Exception&) { return; }
        Check(false, message, where);
    }
}
