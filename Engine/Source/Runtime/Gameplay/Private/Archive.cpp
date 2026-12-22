#include <Gameplay/Timeline.h>

#include <locale>
#include <set>
#include <sstream>

namespace Ace::Graph
{
    namespace
    {
        void Require(bool good, const char* message = "Malformed gameplay snapshot")
        {
            if (!good)
                throw std::invalid_argument(message);
        }

        std::uint64_t Digest(std::string_view bytes)
        {
            std::uint64_t hash = 14695981039346656037ULL;
            for (unsigned char c : bytes)
                hash = (hash ^ c) * 1099511628211ULL;
            return hash;
        }

        std::optional<Value> ReadValue(std::istream& in, Pin pin)
        {
            std::string text;
            Require(bool(in >> text));
            if (pin == Pin::None)
            {
                Require(text == "-");
                return {};
            }
            return Reflect::Parse(Default(pin), text);
        }
    }

    std::uint64_t Timeline::Identify(const Scene::Map& cooked, std::uint64_t seed) const
    {
        std::ostringstream data;
        data.imbue(std::locale::classic());
        data << "FixedGraph 1 " << Sim::FixedStepClock::Hz << ' ' << seed << ' ' << policy.revision << ' '
            << policy.type << ' ' << policy.component << ' ' << policy.limits.instructions << ' ' << policy.limits.depth
            << ' ' << policy.limits.iterations << ' ' << policy.maxEvents << ' ' << policy.capacity << '\n';
        for (const auto& [id, slot] : policy.channels)
            data << id << ' ' << int(slot.role) << ' ' << int(slot.pin) << ' ' << slot.minimum << ' '
                 << slot.maximum << ' ' << slot.timer << '\n';
        data << cooked.Encode();
        return Digest(data.view());
    }

    std::string Timeline::Snapshot() const
    {
        Boundary();
        std::ostringstream out;
        out.imbue(std::locale::classic());
        out.exceptions(std::ios::badbit | std::ios::failbit);
        out << "AceTimeline 1 " << signature << ' ' << tick << ' ' << sequence << '\n';
        for (const auto& [actor, state] : vm->instances)
        {
            out << "instance " << actor << ' ' << state.asset << ' ' << streams.at(actor).State() << '\n';
            for (const auto& [id, value] : state.variables)
                out << "var " << id << ' ' << Reflect::Format(value) << '\n';
        }
        out << "samples " << queries.size() << '\n';
        for (const auto& [member, value] : queries)
            out << member.first << ' ' << member.second << ' ' << Reflect::Format(value) << '\n';
        out << "events " << queue.size() << '\n';
        for (const auto& [order, msg] : queue)
            out << order.due << ' ' << order.timer << ' ' << order.actor << ' ' << order.serial << ' '
                << msg.event << ' ' << (msg.data ? Reflect::Format(*msg.data) : "-") << '\n';
        out << "end\n";
        return std::move(out).str();
    }

    std::uint64_t Timeline::Hash() const { return Digest(Snapshot()); }

    std::unique_ptr<Timeline> Timeline::Resume(const Scene::Map& cooked, Policy rules, std::uint64_t seed,
                                               std::string_view data)
    {
        auto result = std::make_unique<Timeline>(cooked, std::move(rules), seed);
        result->Restore(data);
        return result;
    }

    void Timeline::Restore(std::string_view data)
    {
        Require(data.size() <= 32 * 1024 * 1024, "Oversized gameplay snapshot");
        std::istringstream in{std::string(data)};
        in.imbue(std::locale::classic());
        std::string tag;
        unsigned version{};
        std::uint64_t identity{};
        Require(bool(in >> tag >> version >> identity >> tick >> sequence) && tag == "AceTimeline" && version == 1,
            "Unsupported gameplay snapshot version");
        Require(identity == signature, "Incompatible gameplay graph, policy or seed");
        for (auto& [actor, instance] : vm->instances)
        {
            Id owner{}, asset{};
            std::uint64_t state{};
            Require(bool(in >> tag >> owner >> asset >> state) && tag == "instance"
                && actor == owner && asset == instance.asset, "Stale gameplay instance");
            streams.at(actor) = Sim::RandomStream(state);
            for (auto& [id, value] : instance.variables)
            {
                Key variable{};
                Require(bool(in >> tag >> variable) && tag == "var" && id == variable);
                value = ReadValue(in, TypeOf(value)).value();
            }
        }
        std::size_t count{};
        Require(bool(in >> tag >> count) && tag == "samples" && count <= streams.size() * policy.channels.size());
        for (std::size_t i = 0; i < count; ++i)
        {
            Id actor{};
            Key member{};
            Require(bool(in >> actor >> member) && !queries.contains({actor, member}));
            Sample(actor, member, ReadValue(in, policy.channels.at(member).pin).value());
        }
        Require(bool(in >> tag >> count) && tag == "events" && count <= policy.capacity);
        std::set<std::uint64_t> serials;
        std::set<std::pair<Id, Key>> timers;
        for (std::size_t i = 0; i < count; ++i)
        {
            Order order{};
            Key event{};
            Require(bool(in >> order.due >> order.timer >> order.actor >> order.serial >> event)
                && order.due && order.serial && order.serial <= sequence && serials.insert(order.serial).second,
                "Invalid pending gameplay event");
            if (order.timer)
                Require(timers.emplace(order.actor, event).second, "Duplicate gameplay timer");
            auto value = ReadValue(in, policy.channels.at(event).pin);
            ValidateEvent(order.actor, event, value, order.timer);
            queue.emplace(order, Message{event, std::move(value)});
        }
        Require(bool(in >> tag) && tag == "end" && Snapshot() == data, "Noncanonical or trailing gameplay snapshot");
    }
}
