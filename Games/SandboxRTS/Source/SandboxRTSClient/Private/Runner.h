#pragma once

#include <SandboxRTS/Session.h>

#include <chrono>
#include <condition_variable>
#include <memory>
#include <mutex>
#include <thread>

namespace Ace::Sandbox
{
    using Clock = std::chrono::steady_clock;

    inline double Milliseconds(Clock::duration elapsed)
    {
        return std::chrono::duration<double, std::milli>(elapsed).count();
    }

    struct Display
    {
        std::shared_ptr<const Frame> previous, current;
        Clock::time_point published{};
        double tickMs{}, debtMs{};
        bool paused{};
        std::size_t rejected{};
        std::filesystem::path saved;
    };

    // The worker is the sole writer of the session. Hold the lock only to
    // exchange inputs and immutable frame references with the window thread.
    class Runner
    {
    public:
        Runner(const Project& project, bool march, bool paused = false);
        ~Runner();
        void Submit(Command command);
        void Pause();
        void SingleStep();
        void Save();
        Display Read();

    private:
        void Run(const Project& project, bool march);
        std::mutex mutex;
        std::condition_variable changed;
        Display display;
        std::vector<Command> commands;
        bool closing{}, paused{}, save{};
        unsigned steps{};
        std::exception_ptr failure;
        std::thread worker;
    };

    void WriteLog(const Session& session, const std::filesystem::path& output);
}
