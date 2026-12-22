#include <SandboxRTSClient/Client.h>
#include <ScaleScenarios/March.h>

namespace Ace::Projects
{
    namespace
    {
        class March final : public Sandbox::Workload
        {
        public:
            std::uint64_t Step(std::uint32_t tick) override { return scenario.Step(tick, {}, false).hash; }
            std::span<const RTS::UnitSnapshot> Snapshot() const override { return scenario.Snapshot(); }
        private:
            Scale::March scenario{50000, 42, false};
        };
    }

    void StartSandboxRTSDiagnostics(Services&)
    {
        Sandbox::SetWorkload([]() -> std::unique_ptr<Sandbox::Workload> { return std::make_unique<March>(); });
    }

    void StopSandboxRTSDiagnostics() noexcept { Sandbox::SetWorkload(nullptr); }
}
