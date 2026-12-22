#pragma once

#include <SandboxRTS/Session.h>

#include <memory>
#include <span>

namespace Ace::Sandbox
{
    // Development modules can feed snapshots to the regular client. The
    // shipping link has no dependency on performance fixtures.
    struct Workload
    {
        virtual ~Workload() = default;
        virtual std::uint64_t Step(std::uint32_t tick) = 0;
        virtual std::span<const RTS::UnitSnapshot> Snapshot() const = 0;
    };
    using WorkloadFactory = std::unique_ptr<Workload> (*)();
    void SetWorkload(WorkloadFactory create) noexcept;
    std::unique_ptr<Workload> CreateWorkload();

    void Play(const Project& project, bool march);
    void Exercise(const Project& project, const std::filesystem::path& output);
    void CheckViewport(const Project& project);
    void CheckMarch();
    void Capture(const Project& project, const std::filesystem::path& output);
}
