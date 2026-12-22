#include "Executor.h"

#include <array>
#include <fstream>
#include <stdexcept>

#ifdef _WIN32
#ifndef NOMINMAX
#define NOMINMAX
#endif
#include <windows.h>
#include <bcrypt.h>
#endif

namespace Ace::Build
{
#ifdef _WIN32
    namespace
    {
        struct Provider
        {
            BCRYPT_ALG_HANDLE handle{};
            Provider()
            {
                if (BCryptOpenAlgorithmProvider(&handle, BCRYPT_SHA256_ALGORITHM, nullptr, 0) < 0)
                    throw std::runtime_error("Cannot open SHA-256 provider");
            }
            ~Provider() { BCryptCloseAlgorithmProvider(handle, 0); }
        };

        class Digest
        {
        public:
            Digest()
            {
                static const Provider provider;
                if (BCryptCreateHash(provider.handle, &handle, nullptr, 0, nullptr, 0, 0) < 0)
                    throw std::runtime_error("Cannot create SHA-256 digest");
            }
            ~Digest() { BCryptDestroyHash(handle); }

            void Add(const char* bytes, std::size_t count)
            {
                if (count > MAXDWORD || BCryptHashData(handle, reinterpret_cast<PUCHAR>(const_cast<char*>(bytes)),
                        static_cast<ULONG>(count), 0) < 0)
                    throw std::runtime_error("Cannot update SHA-256 digest");
            }
            std::string Finish() const
            {
                std::array<unsigned char, 32> bytes{};
                if (BCryptFinishHash(handle, bytes.data(), static_cast<ULONG>(bytes.size()), 0) < 0)
                    throw std::runtime_error("Cannot finish SHA-256 digest");
                constexpr auto hex = "0123456789abcdef";
                std::string result;
                for (auto byte : bytes)
                {
                    result.push_back(hex[byte >> 4]);
                    result.push_back(hex[byte & 15]);
                }
                return result;
            }

        private:
            BCRYPT_HASH_HANDLE handle{};
        };
    }

    bool IsDigest(std::string_view text)
    {
        return text.size() == 64 && text.find_first_not_of("0123456789abcdef") == text.npos;
    }

    std::string HashText(std::string_view text)
    {
        Digest hash;
        hash.Add(text.data(), text.size());
        return hash.Finish();
    }

    std::string HashFile(const fs::path& file)
    {
        std::ifstream input(file, std::ios::binary);
        if (!input)
            throw std::runtime_error("Missing input " + file.string());
        Digest hash;
        std::array<char, 65536> bytes;
        do
        {
            input.read(bytes.data(), bytes.size());
            hash.Add(bytes.data(), static_cast<std::size_t>(input.gcount()));
        } while (input);
        if (input.bad() || !input.eof())
            throw std::runtime_error("Cannot read " + file.string());
        return hash.Finish();
    }
#else
    std::string HashText(std::string_view) { throw std::runtime_error("Native builds require Windows"); }
    std::string HashFile(const fs::path&) { throw std::runtime_error("Native builds require Windows"); }
#endif
}
