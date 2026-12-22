#include "Executor.h"

#ifndef NOMINMAX
#define NOMINMAX
#endif
#include <windows.h>

#include <chrono>
#include <fstream>
#include <iostream>
#include <stdexcept>
#include <thread>

namespace
{
    namespace fs = std::filesystem;
    using namespace std::chrono_literals;

    void Check(bool success, const char* message)
    {
        if (!success)
            throw std::runtime_error(message);
    }

    struct Lock
    {
        explicit Lock(const fs::path& path)
            : file(CreateFileW(path.c_str(), 0, FILE_SHARE_READ | FILE_SHARE_WRITE, nullptr,
                OPEN_EXISTING, FILE_FLAG_BACKUP_SEMANTICS, nullptr))
        {
            Check(file != INVALID_HANDLE_VALUE, "Cannot hold the test output open");
        }

        Lock(const Lock&) = delete;
        Lock& operator=(const Lock&) = delete;
        ~Lock() { Release(); }

        void Release()
        {
            if (file != INVALID_HANDLE_VALUE)
                CloseHandle(file);
            file = INVALID_HANDLE_VALUE;
        }

        HANDLE file;
    };

    std::string Read(const fs::path& path)
    {
        std::string text;
        std::ifstream input(path);
        Check(bool(input >> text), "Missing test data");
        return text;
    }
}

int main()
{
    using namespace Ace::Build;
    try
    {
        const auto id = std::chrono::steady_clock::now().time_since_epoch().count();
        const auto root = fs::current_path() / "Saved" / ("Publication-" + std::to_string(id));
        Check(fs::create_directories(root), "Test directory already in use");
        const auto staged = root / "Partial", published = root / "Published";
        fs::create_directory(staged);
        std::ofstream(staged / "Marker") << "first";
        {
            Lock lock(staged);
            std::jthread release([&] { std::this_thread::sleep_for(150ms); lock.Release(); });
            Publish(staged, published);
        }
        Check(!fs::exists(staged) && Read(published / "Marker") == "first", "Lost the staged directory");

        // A second publisher won the race after the original existence check.
        fs::create_directory(staged);
        std::ofstream(staged / "Marker") << "second";
        bool refused = false;
        try { Publish(staged, published); }
        catch (const std::runtime_error&) { refused = true; }
        Check(refused && Read(staged / "Marker") == "second" && Read(published / "Marker") == "first",
            "Replaced an existing package");

        const auto pending = root / "Pending", descriptor = root / "Project";
        std::ofstream(descriptor) << "original";
        std::ofstream(pending) << "edited";
        {
            Lock lock(descriptor);
            bool failed = false;
            try { Replace(pending, descriptor); }
            catch (const fs::filesystem_error&) { failed = true; }
            Check(failed && Read(descriptor) == "original" && Read(pending) == "edited",
                "A persistent lock damaged the original file");
            std::jthread release([&] { std::this_thread::sleep_for(150ms); lock.Release(); });
            Replace(pending, descriptor);
        }
        Check(!fs::exists(pending) && Read(descriptor) == "edited", "Lost the replacement file");
        std::cout << "Package publication, competing destination and descriptor lock recovery passed\n";
        return 0;
    }
    catch (const std::exception& error)
    {
        std::cerr << error.what() << '\n';
        return 1;
    }
}
