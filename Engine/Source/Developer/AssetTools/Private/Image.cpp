#include "Import.h"

#ifndef NOMINMAX
#define NOMINMAX
#endif
#ifndef _WIN32_WINNT
#define _WIN32_WINNT 0x0A00
#endif
#include <windows.h>
#include <bcrypt.h>
#include <wincodec.h>
#include <wrl/client.h>

#include <array>
#include <atomic>
#include <fstream>
#include <stdexcept>
#include <system_error>

namespace Ace::AssetTools
{
    namespace
    {
        using Microsoft::WRL::ComPtr;

        void Require(HRESULT result, const char* operation)
        {
            if (FAILED(result))
                throw std::runtime_error(std::string(operation) + " failed (" + std::to_string(result) + ")");
        }

        struct Apartment
        {
            HRESULT status = CoInitializeEx(nullptr, COINIT_MULTITHREADED);
            Apartment()
            {
                if (status != RPC_E_CHANGED_MODE)
                    Require(status, "COM startup");
            }
            ~Apartment()
            {
                if (SUCCEEDED(status))
                    CoUninitialize();
            }
        };
    }

    Assets::Texture ImportImage(const Recipe& recipe, Assets::Bytes& bytes)
    {
        if (bytes.empty() || bytes.size() > 64 * 1024 * 1024)
            throw std::invalid_argument("Invalid PNG size");
        Apartment apartment;
        ComPtr<IWICImagingFactory> factory;
        Require(CoCreateInstance(CLSID_WICImagingFactory, nullptr, CLSCTX_INPROC_SERVER, IID_PPV_ARGS(&factory)),
            "Create WIC factory");
        ComPtr<IWICStream> stream;
        Require(factory->CreateStream(&stream), "Create image stream");
        Require(stream->InitializeFromMemory(bytes.data(), static_cast<DWORD>(bytes.size())), "Open image stream");
        ComPtr<IWICBitmapDecoder> decoder;
        Require(factory->CreateDecoder(GUID_ContainerFormatPng, nullptr, &decoder), "Create PNG decoder");
        Require(decoder->Initialize(stream.Get(), WICDecodeMetadataCacheOnDemand), "Decode PNG");
        ComPtr<IWICBitmapFrameDecode> frame;
        Require(decoder->GetFrame(0, &frame), "Get PNG frame");
        UINT width{}, height{};
        Require(frame->GetSize(&width, &height), "Get PNG size");
        if (!width || !height || width > 4096 || height > 4096)
            throw std::invalid_argument("PNG dimensions exceed 4096");
        ComPtr<IWICFormatConverter> convert;
        Require(factory->CreateFormatConverter(&convert), "Create pixel converter");
        Require(convert->Initialize(frame.Get(), GUID_WICPixelFormat32bppBGRA, WICBitmapDitherTypeNone,
            nullptr, 0, WICBitmapPaletteTypeCustom), "Convert PNG to straight BGRA");
        Assets::Texture texture{recipe.id, width, height, std::vector<std::uint32_t>(width * height)};
        Require(convert->CopyPixels(nullptr, width * 4, width * height * 4,
            reinterpret_cast<BYTE*>(texture.pixels.data())), "Copy PNG pixels");
        return texture;
    }

    Assets::Bytes SolidPng(std::uint32_t color)
    {
        Apartment apartment;
        ComPtr<IWICImagingFactory> factory;
        Require(CoCreateInstance(CLSID_WICImagingFactory, nullptr, CLSCTX_INPROC_SERVER, IID_PPV_ARGS(&factory)),
            "Create WIC factory");
        Assets::Bytes bytes(65536);
        ComPtr<IWICStream> stream;
        Require(factory->CreateStream(&stream), "Create texture stream");
        Require(stream->InitializeFromMemory(bytes.data(), static_cast<DWORD>(bytes.size())), "Open texture stream");
        ComPtr<IWICBitmapEncoder> encoder;
        Require(factory->CreateEncoder(GUID_ContainerFormatPng, nullptr, &encoder), "Create PNG encoder");
        Require(encoder->Initialize(stream.Get(), WICBitmapEncoderNoCache), "Initialize PNG encoder");
        ComPtr<IWICBitmapFrameEncode> frame;
        Require(encoder->CreateNewFrame(&frame, nullptr), "Create texture frame");
        Require(frame->Initialize(nullptr), "Initialize texture frame");
        Require(frame->SetSize(16, 16), "Set texture size");
        auto format = GUID_WICPixelFormat32bppBGRA;
        Require(frame->SetPixelFormat(&format), "Set texture format");
        if (format != GUID_WICPixelFormat32bppBGRA)
            throw std::runtime_error("PNG writer does not support BGRA");
        std::array<std::uint32_t, 256> pixels;
        pixels.fill(0xff000000u | color);
        Require(frame->WritePixels(16, 64, sizeof(pixels), reinterpret_cast<BYTE*>(pixels.data())), "Write texture");
        Require(frame->Commit(), "Finish texture frame");
        Require(encoder->Commit(), "Finish PNG");
        ULARGE_INTEGER position{};
        Require(stream->Seek({}, STREAM_SEEK_CUR, &position), "Read PNG length");
        bytes.resize(static_cast<std::size_t>(position.QuadPart));
        return bytes;
    }

    std::string Digest(const Assets::Bytes& bytes)
    {
        std::array<unsigned char, 32> hash{};
        BCRYPT_ALG_HANDLE algorithm{};
        BCRYPT_HASH_HANDLE state{};
        if (BCryptOpenAlgorithmProvider(&algorithm, BCRYPT_SHA256_ALGORITHM, nullptr, 0) < 0)
            throw std::runtime_error("Cannot open SHA-256 provider");
        const bool ok = BCryptCreateHash(algorithm, &state, nullptr, 0, nullptr, 0, 0) >= 0
            && BCryptHashData(state, const_cast<PUCHAR>(bytes.data()), static_cast<ULONG>(bytes.size()), 0) >= 0
            && BCryptFinishHash(state, hash.data(), static_cast<ULONG>(hash.size()), 0) >= 0;
        if (state)
            BCryptDestroyHash(state);
        BCryptCloseAlgorithmProvider(algorithm, 0);
        if (!ok)
            throw std::runtime_error("Cannot hash asset input");
        constexpr char hex[] = "0123456789abcdef";
        std::string key;
        key.reserve(64);
        for (auto byte : hash)
        {
            key += hex[byte >> 4];
            key += hex[byte & 15];
        }
        return key;
    }

    void Publish(const fs::path& path, const Assets::Bytes& bytes)
    {
        if (path.has_parent_path())
            fs::create_directories(path.parent_path());
        static std::atomic_uint sequence{};
        auto staging = path;
        staging += ".new-" + std::to_string(GetCurrentProcessId()) + "-" + std::to_string(++sequence);
        if (fs::exists(staging))
            throw std::runtime_error("Staging file already exists " + staging.string());
        try
        {
            std::ofstream out(staging, std::ios::binary);
            out.write(reinterpret_cast<const char*>(bytes.data()), static_cast<std::streamsize>(bytes.size()));
            out.close();
            if (!out)
                throw std::runtime_error("Write failed for " + staging.string());
            if (!MoveFileExW(staging.c_str(), path.c_str(), MOVEFILE_REPLACE_EXISTING | MOVEFILE_WRITE_THROUGH))
                throw std::system_error(static_cast<int>(GetLastError()), std::system_category(), path.string());
        }
        catch (...)
        {
            std::error_code ignored;
            fs::remove(staging, ignored);
            throw;
        }
    }
}
