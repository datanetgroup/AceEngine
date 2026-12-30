#include "Releases.h"

#include <zlib.h>

#include <algorithm>
#include <array>
#include <fstream>
#include <stdexcept>

namespace Ace::Hub
{
    namespace
    {
        // Accept the single-volume ZIP32 subset emitted by PrepareRelease.cmake.
        // Only create ordinary files under Ace-<version>. Never restore links,
        // device nodes, permissions, or paths from ZIP extension records.
        constexpr std::uint64_t ExpandedLimit = 4ull * 1024 * 1024 * 1024;
        constexpr size_t EntryLimit = 16384;

        void Require(bool good)
        {
            if (!good)
                throw std::runtime_error("Invalid, unsafe or unsupported SDK ZIP. Refresh and retry.");
        }

        template<size_t N> struct Record
        {
            std::array<unsigned char, N> bytes;
            explicit Record(std::ifstream& input)
            {
                Require(static_cast<bool>(input.read(reinterpret_cast<char*>(bytes.data()), N)));
            }
            std::uint32_t Word(size_t offset) const
            {
                return bytes[offset] | (std::uint32_t{bytes[offset + 1]} << 8);
            }
            std::uint32_t Dword(size_t offset) const
            {
                return Word(offset) | (Word(offset + 2) << 16);
            }
        };

        std::string Name(std::ifstream& input, std::uint32_t count)
        {
            Require(count && count <= 220);
            std::string name(count, '\0');
            Require(static_cast<bool>(input.read(name.data(), count)));
            return name;
        }

        void CheckPath(std::string_view path, const std::string& prefix)
        {
            Require(path.starts_with(prefix) && path.find_first_not_of(
                "abcdefghijklmnopqrstuvwxyzABCDEFGHIJKLMNOPQRSTUVWXYZ0123456789_-. /+()") == path.npos);
            while (!path.empty())
            {
                const auto part = path.substr(0, path.find('/'));
                Require(!part.empty() && part.back() != '.' && part.back() != ' ');
                auto stem = std::string(part.substr(0, part.find_first_of(". ")));
                for (auto& ch : stem)
                    if (ch >= 'a' && ch <= 'z')
                        ch = static_cast<char>(ch - 'a' + 'A');
                Require(stem != "CON" && stem != "AUX" && stem != "NUL" && stem != "PRN"
                    && !(stem.size() == 4 && (stem.starts_with("COM") || stem.starts_with("LPT"))
                        && stem.back() >= '0' && stem.back() <= '9'));
                if (part.size() == path.size())
                    break;
                path.remove_prefix(part.size() + 1);
            }
        }

        struct Inflater
        {
            z_stream stream{};
            Inflater() { Require(inflateInit2(&stream, -MAX_WBITS) == Z_OK); }
            ~Inflater() { inflateEnd(&stream); }
        };

        void Extract(std::ifstream& input, const fs::path& path, const Record<46>& entry, const Transfer& transfer)
        {
            auto remaining = entry.Dword(20);
            auto expected = entry.Dword(24);
            const bool compressed = entry.Word(10) == 8;
            fs::create_directories(path.parent_path());
            Require(!fs::exists(path));
            std::ofstream file(path, std::ios::binary);
            if (!file)
                throw std::runtime_error("Cannot create the extracted SDK file. Check disk space and permissions.");

            std::array<Bytef, 65536> source, output;
            uLong crc = crc32(0, nullptr, 0);
            const auto write = [&](const Bytef* bytes, uInt size) {
                Require(size <= expected);
                expected -= size;
                crc = crc32(crc, bytes, size);
                if (!file.write(reinterpret_cast<const char*>(bytes), size))
                    throw std::runtime_error("Cannot unpack the SDK. Check available disk space.");
            };
            Inflater inflater;
            auto& stream = inflater.stream;
            for (;;)
            {
                transfer.Check();
                if (remaining && !stream.avail_in)
                {
                    stream.next_in = source.data();
                    stream.avail_in = (std::min)(remaining, static_cast<uInt>(source.size()));
                    Require(static_cast<bool>(input.read(reinterpret_cast<char*>(stream.next_in), stream.avail_in)));
                    remaining -= stream.avail_in;
                }
                if (!compressed)
                {
                    write(source.data(), stream.avail_in);
                    stream.avail_in = 0;
                    if (!remaining)
                        break;
                    continue;
                }
                stream.next_out = output.data();
                stream.avail_out = static_cast<uInt>(output.size());
                const auto code = inflate(&stream, Z_NO_FLUSH);
                Require(code == Z_OK || code == Z_STREAM_END);
                write(output.data(), static_cast<uInt>(output.size()) - stream.avail_out);
                if (code == Z_STREAM_END)
                    break;
            }
            Require(!expected && !remaining && !stream.avail_in && crc == entry.Dword(16));
            file.close();
            if (!file)
                throw std::runtime_error("Cannot finish writing the SDK.");
        }
    }

    void ExtractSdk(const fs::path& archive, const fs::path& stage, const std::string& version, const Transfer& transfer)
    {
        const auto prefix = "Ace-" + version + "/";
        const auto length = fs::file_size(archive);
        Require(length >= 22);
        std::ifstream input(archive, std::ios::binary);
        input.seekg(-22, std::ios::end);
        const Record<22> end(input);
        const auto count = end.Word(10);
        const auto central = end.Dword(16);
        Require(end.Dword(0) == 0x06054b50 && !end.Dword(4) && !end.Word(20)
            && count && count <= EntryLimit && end.Word(8) == count
            && std::uint64_t{central} + end.Dword(12) == length - 22);

        std::uint64_t expanded{};
        input.seekg(central);
        for (std::uint32_t i = 0; i < count; ++i)
        {
            transfer.Check();
            const Record<46> entry(input);
            const auto flags = entry.Word(8), method = entry.Word(10);
            Require(entry.Dword(0) == 0x02014b50 && !(flags & ~0x080eu) && (method == 0 || method == 8)
                && !entry.Word(34) && entry.Dword(42) < central);
            const auto name = Name(input, entry.Word(28));
            CheckPath(name, prefix);
            const auto mode = entry.Dword(38) >> 28;
            const bool directory = name.ends_with('/');
            Require(!mode || mode == (directory ? 4u : 8u));
            input.seekg(entry.Word(30) + entry.Word(32), std::ios::cur);
            const auto next = input.tellg();
            expanded += entry.Dword(24);
            Require(expanded <= ExpandedLimit);

            input.seekg(entry.Dword(42));
            const Record<30> local(input);
            Require(local.Dword(0) == 0x04034b50 && local.Word(6) == flags && local.Word(8) == method
                && Name(input, local.Word(26)) == name);
            input.seekg(local.Word(28), std::ios::cur);
            Require(input && static_cast<std::uint64_t>(input.tellg()) + entry.Dword(20) <= central);
            if (directory)
                Require(!entry.Dword(20) && !entry.Dword(24));
            else
                Extract(input, stage / name, entry, transfer);
            input.seekg(next);
        }
        Require(static_cast<std::uint64_t>(input.tellg()) == length - 22);
    }
}
