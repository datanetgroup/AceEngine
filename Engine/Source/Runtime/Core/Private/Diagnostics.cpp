#include <Core/Diagnostics.h>

#include <cstdio>
#include <cstdlib>

namespace Ace
{
    void Log(LogLevel level, std::string_view category, std::string_view message) noexcept
    {
        const char* severity = level == LogLevel::Error ? "error" : level == LogLevel::Warning ? "warning" : "info";
        std::fprintf(stderr, "[%s] ", severity);
        if (!category.empty())
        {
            std::fwrite(category.data(), 1, category.size(), stderr);
            std::fputs(": ", stderr);
        }
        if (!message.empty())
            std::fwrite(message.data(), 1, message.size(), stderr);
        std::fputc('\n', stderr);
    }

    void AssertionFailed(const char* expression, std::source_location where) noexcept
    {
        std::fprintf(stderr, "[assert] %s:%u in %s: %s\n", where.file_name(), where.line(),
                     where.function_name(), expression);
        std::fflush(stderr);
        std::abort();
    }
}
