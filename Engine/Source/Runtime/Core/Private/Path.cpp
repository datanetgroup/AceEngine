#include <Core/Path.h>

#ifdef _WIN32
#ifndef NOMINMAX
#define NOMINMAX
#endif
#include <windows.h>
#endif

namespace Ace
{
    namespace fs = std::filesystem;

    fs::path ResolvedPath(const fs::path& path)
    {
#ifdef _WIN32
        // MinGW's weakly_canonical walks from the drive root. Windows can
        // allow a project to be opened without granting access to its parents.
        auto current = fs::absolute(path).lexically_normal();
        fs::path tail;
        std::wstring name(32768, L'\0');
        for (;;)
        {
            const auto file = CreateFileW(current.c_str(), 0, FILE_SHARE_READ | FILE_SHARE_WRITE | FILE_SHARE_DELETE,
                nullptr, OPEN_EXISTING, FILE_FLAG_BACKUP_SEMANTICS, nullptr);
            if (file != INVALID_HANDLE_VALUE)
            {
                const auto size = GetFinalPathNameByHandleW(file, name.data(), static_cast<DWORD>(name.size()), 0);
                const auto error = GetLastError();
                CloseHandle(file);
                if (!size || size >= name.size())
                    throw fs::filesystem_error("Cannot resolve path", current,
                        std::error_code(size ? ERROR_FILENAME_EXCED_RANGE : error, std::system_category()));
                name.resize(size);
                if (name.starts_with(L"\\\\?\\UNC\\"))
                    name = L"\\\\" + name.substr(8);
                else if (name.starts_with(L"\\\\?\\"))
                    name.erase(0, 4);
                return tail.empty() ? fs::path(name) : fs::path(name) / tail;
            }
            const auto error = GetLastError();
            if ((error != ERROR_FILE_NOT_FOUND && error != ERROR_PATH_NOT_FOUND)
                || current == current.parent_path() || GetFileAttributesW(current.c_str()) != INVALID_FILE_ATTRIBUTES)
                throw fs::filesystem_error("Cannot open path", current, std::error_code(error, std::system_category()));
            if (current.has_filename())
                tail = tail.empty() ? current.filename() : current.filename() / tail;
            current = current.parent_path();
        }
#else
        return fs::weakly_canonical(path);
#endif
    }

    bool Within(const fs::path& path, const fs::path& directory)
    {
        const auto relative = ResolvedPath(path).lexically_relative(ResolvedPath(directory));
        return !relative.empty() && *relative.begin() != "..";
    }
}
