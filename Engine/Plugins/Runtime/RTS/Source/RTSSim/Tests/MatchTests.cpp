#include <RTSSim/Match.h>
#include <TestSupport/Checks.h>

#include <stdexcept>

namespace
{
    using namespace Ace::RTS;

    using Ace::Test::Check;
    using Ace::Test::ExpectThrow;

    void Reject(Match& match, Command command)
    {
        const auto before = match.Snapshot();
        ExpectThrow<std::invalid_argument>([&] { match.Submit(command); }, "Invalid command was queued");
        Check(match.Snapshot() == before, "Rejected command changed match state");
    }

    void TestSnapshotValidation()
    {
        Match match(42);
        match.Submit({1, 2, 1, Action::Spawn});
        const auto snapshot = match.Snapshot();
        Check(Match::Restore(snapshot).Snapshot() == snapshot, "Pending command changed on restore");
        for (auto damaged : {snapshot.substr(0, snapshot.size() - 1), snapshot + "extra",
                             snapshot.substr(0, snapshot.find("spawn")) + "jump 0 0 0 0\n",
                             snapshot.substr(0, snapshot.find("spawn")) + "spawn 0 0 0 1000001\n"})
        {
            ExpectThrow([&] { (void)Match::Restore(damaged); }, "Malformed snapshot accepted");
        }
    }

    void TestExhaustedGeneration()
    {
        auto match = Match::Restore("AceMatch 1\n0 0 10 20\n1 1 4294967295 0\n1 100 0 0 0 0 0 0\n0\n");
        const Ace::Sim::Entity last{0, UINT32_MAX};
        match.Submit({1, 1, 1, Action::Remove, last});
        match.Submit({1, 1, 2, Action::Move, last, {100, 0}});
        match.Submit({2, 1, 3, Action::Stop, last});
        const auto rejected = match.Step();
        Check(rejected.size() == 1 && rejected[0].reason == "Entity generation exhausted",
              "Exhaustion did not reject exactly one removal");
        Check(match.Step().empty() && match.Army().Position(last) == Point{25, 0},
              "Exhaustion blocked later commands or changed entity identity");
    }
}

void RunMatchTests()
{
    TestSnapshotValidation();
    TestExhaustedGeneration();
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
