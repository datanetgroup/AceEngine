#include <AceBench/ReplayLab.h>
#include <Core/BuildInfo.h>
#include "March.h"

#include <charconv>
#include <filesystem>
#include <fstream>
#include <iostream>
#include <map>
#include <stdexcept>

namespace
{
    namespace fs = std::filesystem;
    using namespace Ace::Bench;

    constexpr auto Usage =
        "AceBench --scenario ReplayLab [--seed N] [--record FILE [--save FILE]]\n"
        "AceBench --replay FILE [--resume FILE]\n"
        "AceBench --scenario March [--units N] [--seed N] [--hz 20] [--warmup-ticks N] [--ticks N]\n"
        "    [--runs N] [--layout lanes|crowd] [--pace realtime|fast] [--report text|json] [--output DIR]\n";

    std::string ReadFile(const fs::path& path)
    {
        std::ifstream in(path, std::ios::binary | std::ios::ate);
        const auto size = in.tellg();
        if (size <= 0 || size > 4 * 1024 * 1024)
            throw std::runtime_error("Missing, empty or oversized file: " + path.string());
        std::string data(static_cast<std::size_t>(size), '\0');
        if (!in.seekg(0).read(data.data(), size))
            throw std::runtime_error("Could not read " + path.string());
        // Editors on Windows may have converted the canonical LF lines to CRLF.
        std::size_t written = 0;
        for (std::size_t i = 0; i < data.size(); ++i)
        {
            if (data[i] == '\r' && i + 1 < data.size() && data[i + 1] == '\n')
                continue;
            data[written++] = data[i];
        }
        data.resize(written);
        return data;
    }

    void WriteFile(const fs::path& path, const std::string& data)
    {
        if (path.has_parent_path())
            fs::create_directories(path.parent_path());
        std::ofstream out(path, std::ios::binary);
        out << data;
        out.close();
        if (!out)
            throw std::runtime_error("Could not write " + path.string());
    }

    Arguments Parse(int argc, char** argv)
    {
        Arguments args;
        for (int i = 1; i < argc; i += 2)
        {
            const std::string_view key(argv[i]);
            if (!key.starts_with("--"))
                throw std::invalid_argument("Expected option: " + std::string(key));
            if (i + 1 == argc || !*argv[i + 1] || std::string_view(argv[i + 1]).starts_with("--"))
                throw std::invalid_argument("Missing value for " + std::string(key));
            if (!args.emplace(key, argv[i + 1]).second)
                throw std::invalid_argument("Duplicate option: " + std::string(key));
        }
        return args;
    }

    Result Execute(Arguments args)
    {
        for (const auto& [key, value] : args)
            if (key != "--scenario" && key != "--seed" && key != "--record" &&
                key != "--save" && key != "--replay" && key != "--resume")
                throw std::invalid_argument("Unknown option: " + std::string(key));
        if (args.contains("--replay"))
        {
            if (args.size() != (args.contains("--resume") ? 2u : 1u))
                throw std::invalid_argument("Only --resume can accompany --replay");
            const auto recording = DecodeReplay(ReadFile(args.at("--replay")));
            std::string snapshot;
            if (args.contains("--resume"))
                snapshot = DecodeSave(recording.scenario.seed, ReadFile(args.at("--resume")));
            return Run(recording.scenario, &recording.expected, snapshot);
        }
        if (args["--scenario"] != "ReplayLab" || args.contains("--resume"))
            throw std::invalid_argument(Usage);
        std::uint64_t seed = 42;
        if (args.contains("--seed"))
        {
            const auto& text = args.at("--seed");
            const auto end = text.data() + text.size();
            const auto [pos, error] = std::from_chars(text.data(), end, seed);
            if (error != std::errc{} || pos != end)
                throw std::invalid_argument("Expected an unsigned integer seed");
        }
        const fs::path replay = args["--record"];
        const fs::path save = args["--save"];
        if (!save.empty() && replay.empty())
            throw std::invalid_argument("--save requires --record");
        const auto checkOutputs = [&] {
            if (!save.empty() && (save == replay ||
                (fs::exists(save) && fs::exists(replay) && fs::equivalent(save, replay))))
                throw std::invalid_argument("Use different paths for --save and --record");
        };
        checkOutputs();
        const auto scenario = ReplayLab(seed);
        auto result = Run(scenario);
        if (!replay.empty())
            WriteFile(replay, EncodeReplay(scenario, result.hashes));
        if (!save.empty())
        {
            // A new path can only be checked for case aliases once the file exists.
            checkOutputs();
            WriteFile(save, EncodeSave(seed, result.halfway));
        }
        return result;
    }
}

int main(int argc, char** argv)
{
    try
    {
        const bool help = argc == 1 || (argc == 2 && std::string_view(argv[1]) == "--help");
        auto args = help ? Arguments{} : Parse(argc, argv);
        if (args.contains("--scenario") && args.at("--scenario") == "March")
            return RunMarch(args);
        std::cout << "AceBench | " << Ace::GetBuildIdentifier() << '\n';
        if (help)
        {
            std::cout << Usage;
            return 0;
        }
        const auto result = Execute(std::move(args));
        for (const auto tick : {100, 200, 300})
            if (result.hashes[tick] != 0)
                std::cout << "Checkpoint tick=" << tick << " hash=" << Ace::Bench::Hex(result.hashes[tick]) << '\n';
        std::cout << "ReplayLab tick=" << Ace::Bench::Duration << " units=" << result.finalUnits
                  << " hash=" << Ace::Bench::Hex(result.hashes.back()) << '\n';
        return 0;
    }
    catch (const std::exception& error)
    {
        std::cerr << "AceBench: " << error.what() << '\n';
        return 1;
    }
}
