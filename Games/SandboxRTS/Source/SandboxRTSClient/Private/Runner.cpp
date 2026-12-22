#include "Runner.h"
#include <SandboxRTSClient/Client.h>

#include <algorithm>
#include <fstream>
#include <stdexcept>

namespace Ace::Sandbox
{
    namespace
    {
        WorkloadFactory factory{};
        constexpr auto Period = std::chrono::milliseconds(1000 / Sim::FixedStepClock::Hz);
    }

    void SetWorkload(WorkloadFactory create) noexcept { factory = create; }

    std::unique_ptr<Workload> CreateWorkload()
    {
        if (!factory)
            throw std::runtime_error("March requires the development diagnostics module");
        return factory();
    }

    void WriteLog(const Session& session, const std::filesystem::path& output)
    {
        if (std::filesystem::exists(output))
            throw std::runtime_error("Choose a new command log path: " + output.string());
        if (output.has_parent_path())
            std::filesystem::create_directories(output.parent_path());
        std::ofstream out(output);
        out.exceptions(std::ios::badbit | std::ios::failbit);
        session.Record(out);
        out.close();
    }

    Runner::Runner(const Project& project, bool march, bool startPaused) : paused(startPaused),
        worker([this, project, march] {
            try
            {
                Run(project, march);
            }
            catch (...)
            {
                std::lock_guard lock(mutex);
                failure = std::current_exception();
                changed.notify_all();
            }
        })
    {
        std::unique_lock lock(mutex);
        changed.wait(lock, [&] { return display.current || failure; });
        if (failure)
        {
            lock.unlock();
            worker.join();
            std::rethrow_exception(failure);
        }
    }

    Runner::~Runner()
    {
        {
            std::lock_guard lock(mutex);
            closing = true;
        }
        changed.notify_one();
        worker.join();
    }

    void Runner::Submit(Command command)
    {
        std::lock_guard lock(mutex);
        commands.push_back(std::move(command));
    }

    void Runner::Pause()
    {
        std::lock_guard lock(mutex);
        paused = !paused;
        display.paused = paused;
        steps = 0;
        changed.notify_one();
    }

    void Runner::SingleStep()
    {
        std::lock_guard lock(mutex);
        display.paused = paused = true;
        ++steps;
        changed.notify_one();
    }

    void Runner::Save()
    {
        std::lock_guard lock(mutex);
        save = true;
        changed.notify_one();
    }

    Display Runner::Read()
    {
        std::lock_guard lock(mutex);
        if (failure)
            std::rethrow_exception(failure);
        return display;
    }

    void Runner::Run(const Project& project, bool march)
    {
        std::unique_ptr<Session> session;
        std::unique_ptr<Workload> workload;
        auto initial = std::make_shared<Frame>();
        if (march)
        {
            workload = CreateWorkload();
            const auto view = workload->Snapshot();
            initial->units.assign(view.begin(), view.end());
        }
        else
        {
            session = std::make_unique<Session>(project);
            *initial = session->Current();
        }
        std::unique_lock lock(mutex);
        display.current = display.previous = std::move(initial);
        display.published = Clock::now();
        display.paused = paused;
        auto due = display.published + Period;
        changed.notify_all();
        std::vector<Command> input;
        std::uint32_t tick = 0;
        for (;;)
        {
            if (save && session)
            {
                save = false;
                lock.unlock();
                const auto name = "Orders-" + std::to_string(Clock::now().time_since_epoch().count()) + ".aceorders";
                const auto path = project.root / "Saved/Replays" / name;
                WriteLog(*session, path);
                lock.lock();
                display.saved = path;
            }
            if (closing)
                return;
            if (paused && !steps)
            {
                changed.wait(lock, [&] { return closing || !paused || steps || (save && session); });
                due = Clock::now() + Period;
                continue;
            }
            if (!paused && changed.wait_until(lock, due, [&] { return closing || paused || (save && session); }))
                continue;
            const bool stepping = paused;
            if (stepping)
                --steps;
            commands.swap(input);
            lock.unlock();

            const auto start = Clock::now();
            auto next = std::make_shared<Frame>();
            std::size_t rejected = 0;
            ++tick;
            if (session)
            {
                rejected = session->Step(input);
                *next = session->Current();
            }
            else
            {
                next->tick = tick;
                next->hash = workload->Step(tick);
                const auto view = workload->Snapshot();
                next->units.assign(view.begin(), view.end());
            }
            input.clear();
            const auto done = Clock::now();
            due = (stepping ? done : due) + Period;
            lock.lock();
            display.previous = std::move(display.current);
            display.current = std::move(next);
            display.published = done;
            display.tickMs = Milliseconds(done - start);
            display.debtMs = std::max(0.0, Milliseconds(done - due));
            display.rejected += rejected;
        }
    }
}
