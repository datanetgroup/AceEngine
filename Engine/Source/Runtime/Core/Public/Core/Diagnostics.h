#pragma once

#include <source_location>
#include <string_view>

namespace Ace
{
    enum class LogLevel { Info, Warning, Error };

    // Diagnostics always go to stderr, leaving stdout available for program data.
    void Log(LogLevel level, std::string_view category, std::string_view message) noexcept;
    [[noreturn]] void AssertionFailed(const char* expression,
                                     std::source_location where = std::source_location::current()) noexcept;
}

#ifdef NDEBUG
#define ACE_ASSERT(condition) static_cast<void>(0)
#else
#define ACE_ASSERT(condition) ((condition) ? static_cast<void>(0) : ::Ace::AssertionFailed(#condition))
#endif
