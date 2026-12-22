#include <AceBench/ReplayLab.h>
#include <AceBench/Hold.h>
#include <Core/BuildInfo.h>
#include <Core/Diagnostics.h>
#include "March.h"
#include "NavigationLab.h"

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
        "    [--runs N] [--layout lanes|crowd] [--pace realtime|fast] [--report text|json] [--output DIR]\n"
        "AceBench --scenario Hold --graph FILE [--units N] [--seed N] [--render-hz N] [--cook FILE]\n"
        "    [--record FILE [--save FILE] | --replay FILE [--resume FILE]]\n"
        "AceBench --scenario Crossing|Blockade [--units N] [--runs N] [--pace fast|realtime]\n"
        "    [--opening normal|wide] [--layout scaled|crowd] [--output DIR]\n";

    std::string ReadFile(const fs::path& path)
    {
        if (!fs::is_regular_file(path))
            throw std::runtime_error("Expected an existing input file: " + path.string());
        std::ifstream in(path, std::ios::binary | std::ios::ate);
        const auto size = in.tellg();
        if (size < 0)
            throw std::runtime_error("Could not open or measure " + path.string());
        if (size == 0 || size > 4 * 1024 * 1024)
            throw std::runtime_error("Expected 1 byte to 4 MiB: " + path.string());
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

    void CheckOutput(const fs::path& path)
    {
        if (!path.has_filename() || (fs::exists(path) && !fs::is_regular_file(path)))
            throw std::invalid_argument("Expected an output file: " + path.string());
        if (path.has_parent_path())
            fs::create_directories(path.parent_path());
        // Append mode checks write access without truncation. Creating any new
        // files also lets equivalent() catch case aliases before writing data.
        if (!std::ofstream(path, std::ios::binary | std::ios::app))
            throw std::runtime_error("Could not open for writing: " + path.string());
    }

    void WriteFile(const fs::path& path, const std::string& data)
    {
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
        if (!save.empty() && save == replay)
            throw std::invalid_argument("Use different paths for --save and --record");
        if (!replay.empty())
            CheckOutput(replay);
        if (!save.empty())
        {
            CheckOutput(save);
            if (fs::equivalent(save, replay))
                throw std::invalid_argument("Use different paths for --save and --record");
        }
        const auto scenario = ReplayLab(seed);
        auto result = Run(scenario);
        if (!replay.empty())
            WriteFile(replay, EncodeReplay(scenario, result.hashes));
        if (!save.empty())
            WriteFile(save, EncodeSave(seed, result.halfway));
        return result;
    }
}

int main(int argc, char** argv)
{
    try
    {
        const bool help = argc == 1 || (argc == 2 && std::string_view(argv[1]) == "--help");
        auto args = help ? Arguments{} : Parse(argc, argv);
        if (args.contains("--scenario") && args.at("--scenario") == "Hold")
            return RunHold(args);
        if (args.contains("--scenario") && args.at("--scenario") == "March")
            return RunMarch(args);
        if (args.contains("--scenario") &&
            (args.at("--scenario") == "Crossing" || args.at("--scenario") == "Blockade"))
            return RunNavigation(args);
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
        Ace::Log(Ace::LogLevel::Error, "AceBench", error.what());
        return 1;
    }
}
