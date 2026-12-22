#include "Executor.h"
#include "Toolchain.h"

#include <array>
#include <iostream>
#include <stdexcept>
#include <syncstream>

#ifdef _WIN32
#ifndef NOMINMAX
#define NOMINMAX
#endif
#include <windows.h>
#endif

namespace Ace::Build
{
    // Windows argv quoting, also used for tools launched by Ninja.
    std::string Quote(const std::string& argument)
    {
        if (!argument.empty() && argument.find_first_of(" \t\"") == std::string::npos)
            return argument;
        std::string result = "\"";
        std::size_t slashes = 0;
        for (char c : argument)
        {
            if (c == '\\')
            {
                ++slashes;
                continue;
            }
            result.append(c == '"' ? 2 * slashes + 1 : slashes, '\\');
            result.push_back(c);
            slashes = 0;
        }
        result.append(2 * slashes, '\\');
        return result + "\"";
    }

    std::string CommandLine(const Names& command)
    {
        std::string text;
        for (const auto& arg : command)
        {
            if (!text.empty())
                text += ' ';
            text += Quote(arg);
        }
        return text;
    }

#ifdef _WIN32
    namespace
    {
        struct Handle
        {
            HANDLE value;
            ~Handle()
            {
                if (value && value != INVALID_HANDLE_VALUE)
                    CloseHandle(value);
            }
        };

        void MoveOutput(const fs::path& from, const fs::path& to, bool replace)
        {
            // A just-exited preview or a scanner can hold a file open briefly.
            // Retry only sharing errors. Never allow a racing publisher to
            // turn a fresh directory publication into a replacement.
            constexpr std::array<DWORD, 11> delays{10, 20, 40, 80, 160, 250, 250, 250, 250, 250, 250};
            const DWORD flags = MOVEFILE_WRITE_THROUGH | (replace ? MOVEFILE_REPLACE_EXISTING : 0);
            for (std::size_t attempt = 0;; ++attempt)
            {
                if (MoveFileExW(from.c_str(), to.c_str(), flags))
                    return;
                const auto error = GetLastError();
                if (!replace && (error == ERROR_ALREADY_EXISTS || error == ERROR_FILE_EXISTS || fs::exists(to)))
                    throw std::runtime_error("Refusing to overwrite " + to.string());
                if (attempt == delays.size() || (error != ERROR_SHARING_VIOLATION && error != ERROR_LOCK_VIOLATION
                    && error != ERROR_ACCESS_DENIED))
                    throw fs::filesystem_error("Cannot publish output", from, to,
                        std::error_code(error, std::system_category()));
                Sleep(delays[attempt]);
            }
        }

        // Parallel workers may have file streams open. Inheriting one of
        // those handles into an unrelated compiler would lock a temporary
        // object against publication until that other process exits.
        HANDLE ChildStream(HANDLE source, DWORD access)
        {
            HANDLE copy{};
            if (source && source != INVALID_HANDLE_VALUE && DuplicateHandle(GetCurrentProcess(), source,
                    GetCurrentProcess(), &copy, 0, TRUE, DUPLICATE_SAME_ACCESS))
                return copy;
            SECURITY_ATTRIBUTES security{sizeof(SECURITY_ATTRIBUTES), nullptr, TRUE};
            copy = CreateFileW(L"NUL", access, FILE_SHARE_READ | FILE_SHARE_WRITE, &security,
                OPEN_EXISTING, FILE_ATTRIBUTE_NORMAL, nullptr);
            if (copy == INVALID_HANDLE_VALUE)
                throw std::runtime_error("Cannot redirect child stream");
            return copy;
        }

        struct Attributes
        {
            std::vector<unsigned char> bytes;
            LPPROC_THREAD_ATTRIBUTE_LIST list{};
            Attributes()
            {
                SIZE_T size{};
                InitializeProcThreadAttributeList(nullptr, 1, 0, &size);
                bytes.resize(size);
                list = reinterpret_cast<LPPROC_THREAD_ATTRIBUTE_LIST>(bytes.data());
                if (!InitializeProcThreadAttributeList(list, 1, 0, &size))
                    throw std::runtime_error("Cannot initialize process attributes");
            }
            ~Attributes() { DeleteProcThreadAttributeList(list); }
        };
    }

    BuildLock::BuildLock(const fs::path& directory)
    {
        fs::create_directories(directory);
        const auto lock = directory / "AceBuild.lock";
        handle = CreateFileW(lock.c_str(), GENERIC_WRITE, 0, nullptr, OPEN_ALWAYS, FILE_ATTRIBUTE_NORMAL, nullptr);
        if (handle == INVALID_HANDLE_VALUE)
            throw std::runtime_error("Build directory busy or not writable: " + directory.string());
    }

    BuildLock::~BuildLock() { CloseHandle(handle); }

    void PrepareEnvironment()
    {
        const auto compilerDirectory = fs::path(Tools::Compiler).parent_path().wstring();
        std::wstring path(GetEnvironmentVariableW(L"PATH", nullptr, 0), L'\0');
        GetEnvironmentVariableW(L"PATH", path.data(), static_cast<DWORD>(path.size()));
        if (!SetEnvironmentVariableW(L"PATH", (compilerDirectory + L";" + path).c_str()))
            throw std::runtime_error("Cannot configure the compiler search path");
    }

    int Run(const Names& command, const fs::path& directory, bool verbose, const fs::path& log)
    {
        const auto text = CommandLine(command);
        if (verbose)
            std::osyncstream(std::cout) << text << std::endl;
        const fs::path tool(command.at(0));
        if (!tool.is_absolute() || !fs::is_regular_file(tool))
            throw std::runtime_error("Missing host tool " + tool.string());
        auto wide = fs::path(text).wstring();
        STARTUPINFOEXW startup{};
        startup.StartupInfo.cb = sizeof(startup);
        Handle output{};
        if (!log.empty())
        {
            SECURITY_ATTRIBUTES security{sizeof(SECURITY_ATTRIBUTES), nullptr, TRUE};
            output.value = CreateFileW(log.c_str(), GENERIC_WRITE, FILE_SHARE_READ | FILE_SHARE_WRITE, &security,
                CREATE_ALWAYS, FILE_ATTRIBUTE_NORMAL, nullptr);
            if (output.value == INVALID_HANDLE_VALUE)
                throw std::runtime_error("Cannot open command log " + log.string());
        }
        const Handle in{ChildStream(GetStdHandle(STD_INPUT_HANDLE), GENERIC_READ)};
        const Handle out{ChildStream(output.value ? output.value : GetStdHandle(STD_OUTPUT_HANDLE), GENERIC_WRITE)};
        const Handle err{ChildStream(output.value ? output.value : GetStdHandle(STD_ERROR_HANDLE), GENERIC_WRITE)};
        startup.StartupInfo.dwFlags = STARTF_USESTDHANDLES;
        startup.StartupInfo.hStdInput = in.value;
        startup.StartupInfo.hStdOutput = out.value;
        startup.StartupInfo.hStdError = err.value;
        std::array streams{in.value, out.value, err.value};
        Attributes attributes;
        if (!UpdateProcThreadAttribute(attributes.list, 0, PROC_THREAD_ATTRIBUTE_HANDLE_LIST,
                streams.data(), sizeof(streams), nullptr, nullptr))
            throw std::runtime_error("Cannot limit inherited process handles");
        startup.lpAttributeList = attributes.list;
        PROCESS_INFORMATION process{};
        // Always specify the executable. No shell, response file expansion
        // or metacharacter handling is delegated to the command processor.
        // A GUI host redirects output to its log. Avoid opening a terminal for
        // AceBuild or any compiler it starts when there is no parent console.
        const DWORD flags = EXTENDED_STARTUPINFO_PRESENT | (GetConsoleWindow() ? 0u : CREATE_NO_WINDOW);
        if (!CreateProcessW(tool.c_str(), wide.data(), nullptr, nullptr, TRUE, flags,
                nullptr, directory.c_str(), &startup.StartupInfo, &process))
            throw std::runtime_error("Cannot run " + text + ", error " + std::to_string(GetLastError()));
        const Handle thread{process.hThread}, child{process.hProcess};
        DWORD status = 1;
        if (WaitForSingleObject(child.value, INFINITE) != WAIT_OBJECT_0 || !GetExitCodeProcess(child.value, &status))
            throw std::runtime_error("Process failed " + tool.string());
        return static_cast<int>(status);
    }

    void Replace(const fs::path& from, const fs::path& to)
    {
        MoveOutput(from, to, true);
    }

    void Publish(const fs::path& temporary, const fs::path& destination)
    {
        MoveOutput(temporary, destination, false);
    }
#else
    BuildLock::BuildLock(const fs::path&) {}
    BuildLock::~BuildLock() = default;
    void PrepareEnvironment() {}
    int Run(const Names&, const fs::path&, bool, const fs::path&)
    {
        throw std::runtime_error("Native execution currently requires Windows");
    }

    void Replace(const fs::path& from, const fs::path& to) { fs::rename(from, to); }
    void Publish(const fs::path& temporary, const fs::path& destination)
    {
        if (fs::exists(destination))
            throw std::runtime_error("Refusing to overwrite " + destination.string());
        fs::rename(temporary, destination);
    }
#endif
}
