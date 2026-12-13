#include <RTSSim/Match.h>

#include <stdexcept>

namespace
{
    using namespace Ace::RTS;

    void Check(bool ok, const char* message)
    {
        if (!ok)
            throw std::runtime_error(message);
    }

    void Reject(Match& match, Command command)
    {
        const auto before = match.Snapshot();
        try { match.Submit(command); }
        catch (const std::invalid_argument&)
        {
            Check(match.Snapshot() == before, "Rejected command changed match state");
            return;
        }
        throw std::runtime_error("Invalid command was queued");
    }
}

void RunMatchTests()
{
    Match match(42);
    const Ace::Sim::Entity first{0, 1};
    match.Submit({2, 1, 4, Action::Stop, first});
    match.Submit({1, 2, 1, Action::Spawn});
    match.Submit({1, 1, 2, Action::Move, first, {100, 100}});
    match.Submit({1, 1, 1, Action::Spawn});
    Reject(match, {1, 1, 2, Action::Remove, first});
    Reject(match, {1, 0, 3, Action::Spawn});
    Reject(match, {1, 1, 0, Action::Spawn});
    Reject(match, {1, 1, 3, Action::Move, first, {MapLimit + 1, 0}});
    Reject(match, {1, 1, 3, Action::Move, {}});
    Reject(match, {1, 1, 3, Action::Spawn, first});

    Check(match.Step().empty(), "Same-tick commands failed");
    Check(match.Army().Owner(first) == 1 && match.Army().Position(first) == Point{25, 25},
          "Command order is not tick, player, sequence before movement");
    Reject(match, {1, 1, 3, Action::Stop, first});
    match.Submit({2, 2, 2, Action::Remove, first});
    const auto rejected = match.Step();
    Check(rejected.size() == 1 && rejected[0].reason == "Wrong owner", "Owner check failed");
    Check(match.Army().Position(first) == Point{25, 25}, "Stop arrived too late");

    match.Submit({3, 1, 5, Action::Remove, first});
    match.Submit({3, 1, 6, Action::Spawn, {}, {-40, 0}});
    match.Submit({3, 1, 7, Action::Move, first, {150, 0}});
    const auto stale = match.Step();
    Check(stale.size() == 1 && stale[0].reason == "Stale or unknown entity", "Stale order accepted");
    Check(match.Army().Position({0, 2}) == Point{-40, 0}, "Stale order affected replacement");

    Match a(42, 20), b(42, 20);
    a.Submit({1, 1, 1, Action::Spawn});
    for (auto* game : {&a, &b})
    {
        game->Submit({1, 2, 1, Action::Spawn});
        Check(game->Step().empty(), "Deployment failed");
    }
    Check(a.Army().Position({1, 1}) == b.Army().Position({0, 1}), "Players shared a random stream");
}
