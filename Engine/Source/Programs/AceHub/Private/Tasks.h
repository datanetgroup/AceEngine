#pragma once

#include "Library.h"
#include <future>

namespace Ace::Hub
{
    enum class Action { Open, Blank, Example, Verify, Associate, Upgrade, AddPlugin, Enable, Disable };

    struct Request
    {
        Action action{Action::Open};
        fs::path file, output;
        std::string name;
    };

    struct Step
    {
        std::wstring label;
        Projects::Names arguments;
        fs::path log;
    };

    // The UI can only execute a typed operation. Paths are individual argv
    // values, never shell text. No child is launched while inspecting a project.
    struct Plan
    {
        Engine engine;
        fs::path project, editor, logs, compiler;
        std::vector<Step> steps;
        Action action{};
        bool external{};
    };

    Plan Prepare(const Library& library, const Request& request);
    std::wstring ReadLog(const fs::path& path);
    void LaunchEditor(const Plan& plan, const fs::path& capture = {});

    // Advance one stage per poll, without blocking the message loop. Completion
    // must be acknowledged before another job can be started.
    class Runner
    {
    public:
        void Start(Plan job);
        bool Poll();
        size_t CompletedSteps() const { return stage; }
        bool Busy() const { return pending.valid(); }
        bool Succeeded() const { return !Busy() && error.empty() && stage == task.steps.size() && stage > 0; }
        const Plan& Task() const { return task; }
        std::wstring Status() const;
        std::wstring Output() const;

    private:
        void Next();
        Plan task;
        size_t stage{};
        std::wstring error;
        std::future<int> pending;
    };
}
