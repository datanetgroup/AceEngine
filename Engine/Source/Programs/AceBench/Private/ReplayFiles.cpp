#include <AceBench/ReplayLab.h>
#include <Core/BuildInfo.h>

#include <iomanip>
#include <locale>
#include <sstream>
#include <stdexcept>

namespace Ace::Bench
{
    // FNV-1a over canonical text. This is a regression check, not authentication.
    std::uint64_t Digest(std::string_view data)
    {
        std::uint64_t hash = 14695981039346656037ULL;
        for (const unsigned char byte : data)
            hash = (hash ^ byte) * 1099511628211ULL;
        return hash;
    }

    std::string Hex(std::uint64_t hash)
    {
        std::ostringstream out;
        out.imbue(std::locale::classic());
        out << std::hex << std::setfill('0') << std::setw(16) << hash;
        return std::move(out).str();
    }

    namespace
    {
        std::string Rules()
        {
            std::ostringstream out;
            out.imbue(std::locale::classic());
            out << "scenario ReplayLab 1 commands 1 hz " << Sim::FixedStepClock::Hz
                << " ticks " << Duration << " spread " << SpawnSpread
                << " mapLimit " << RTS::MapLimit << " axisStep " << RTS::StepLimit
                << " maxUnits " << RTS::MaxUnits;
            return std::move(out).str();
        }

        std::string Header(std::string_view format, std::uint64_t seed)
        {
            const auto rules = Rules();
            return std::string(format) + " 1\nbuild " + std::string(GetBuildIdentifier())
                + "\n" + rules + "\ncontent " + Hex(Digest(rules)) + "\nseed " + std::to_string(seed) + "\n";
        }

        std::uint64_t ReadHeader(std::istream& in, std::string_view format)
        {
            const auto require = [&](const std::string& expected, const char* message) {
                std::string line;
                if (!std::getline(in, line) || line != expected)
                    throw std::runtime_error(message);
            };
            require(std::string(format) + " 1", "Invalid file type or unsupported schema version");
            require("build " + std::string(GetBuildIdentifier()), "Incompatible engine build");
            require(Rules(), "Incompatible scenario, settings or command version");
            require("content " + Hex(Digest(Rules())), "Content digest mismatch");
            std::string key;
            std::uint64_t seed;
            if (!(in >> key >> seed) || key != "seed" || in.get() != '\n')
                throw std::runtime_error("Malformed seed");
            return seed;
        }
    }

    std::string EncodeReplay(const Scenario& scenario, const Hashes& hashes)
    {
        std::ostringstream out;
        out.imbue(std::locale::classic());
        out << Header("AceReplay", scenario.seed);
        for (Sim::Tick tick = 1; tick <= Duration; ++tick)
        {
            out << "tick " << tick << ' ' << Hex(hashes[tick]) << ' ' << scenario.inputs[tick].size() << '\n';
            for (const auto& command : scenario.inputs[tick])
                command.Write(out);
        }
        return std::move(out).str();
    }

    Recording DecodeReplay(std::string_view bytes)
    {
        std::istringstream in{std::string(bytes)};
        in.imbue(std::locale::classic());
        Recording record{};
        record.scenario.seed = ReadHeader(in, "AceReplay");
        for (Sim::Tick tick = 1; tick <= Duration; ++tick)
        {
            std::string label;
            Sim::Tick number;
            std::size_t count;
            if (!(in >> label >> number >> std::hex >> record.expected[tick] >> std::dec >> count)
                || label != "tick" || number != tick || count > 100)
                throw std::runtime_error("Malformed ReplayLab frame at tick " + std::to_string(tick));
            for (std::size_t i = 0; i < count; ++i)
            {
                const auto command = RTS::Command::Read(in);
                if (command.tick < tick || command.tick > Duration)
                    throw std::runtime_error("Command execution outside remaining ticks");
                record.scenario.inputs[tick].push_back(command);
            }
        }
        if (EncodeReplay(record.scenario, record.expected) != bytes)
            throw std::runtime_error("Noncanonical or trailing replay data");
        return record;
    }

    std::string EncodeSave(std::uint64_t seed, std::string_view snapshot)
    {
        return Header("AceSave", seed) + std::string(snapshot);
    }

    std::string DecodeSave(std::uint64_t seed, std::string_view bytes)
    {
        std::istringstream in{std::string(bytes)};
        in.imbue(std::locale::classic());
        if (ReadHeader(in, "AceSave") != seed || !bytes.starts_with(Header("AceSave", seed)))
            throw std::runtime_error("Save and replay seed mismatch or malformed header");
        const auto snapshot = bytes.substr(Header("AceSave", seed).size());
        if (snapshot.empty())
            throw std::runtime_error("Missing match snapshot");
        return std::string(snapshot);
    }
}
