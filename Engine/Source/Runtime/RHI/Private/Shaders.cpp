#include "Shaders.h"

#ifndef NOMINMAX
#define NOMINMAX
#endif
#include <windows.h>
#ifndef ACE_SHIPPING
#include <RHI/Cook.h>
#include "BoxShader.h"
#include "MeshShader.h"
#include <d3dcompiler.h>
#include <wrl/client.h>
#endif

#include <filesystem>
#include <fstream>
#include <stdexcept>
#include <string_view>

namespace Ace::RHI
{
    namespace
    {
        namespace fs = std::filesystem;

        fs::path ShaderDirectory()
        {
            std::wstring path(32768, L'\0');
            const auto length = GetModuleFileNameW(nullptr, path.data(), static_cast<DWORD>(path.size()));
            if (!length || length >= path.size())
                throw std::runtime_error("Cannot locate executable for shader loading");
            path.resize(length);
            return fs::path(path).parent_path() / "Engine/Shaders";
        }

#ifndef ACE_SHIPPING
        std::vector<char> Compile(const char* entry, const char* profile)
        {
            const bool box = std::string_view(entry) == "VS" || std::string_view(entry) == "PS";
            const std::string_view source = box ? BoxShader : MeshShader;
            Microsoft::WRL::ComPtr<ID3DBlob> code, errors;
            const auto result = D3DCompile(source.data(), source.size(), box ? "BoxShader" : "AceMesh", nullptr, nullptr,
                entry, profile, D3DCOMPILE_ENABLE_STRICTNESS, 0, &code, &errors);
            if (FAILED(result))
                throw std::runtime_error(std::string(entry) + ": " +
                    (errors ? static_cast<const char*>(errors->GetBufferPointer()) : "Shader compilation failed"));
            const auto* data = static_cast<const char*>(code->GetBufferPointer());
            return {data, data + code->GetBufferSize()};
        }
#endif
    }

    std::vector<char> Shader(const char* entry, const char* profile)
    {
        const auto directory = ShaderDirectory();
#ifndef ACE_SHIPPING
        if (!fs::exists(directory) && !fs::exists(directory.parent_path() / "Config/BaseEngine.ini"))
            return Compile(entry, profile);
#else
        (void)profile;
#endif
        const auto file = directory / (std::string(entry) + ".cso");
        std::ifstream input(file, std::ios::binary | std::ios::ate);
        const auto count = input.tellg();
        if (!input || count < 32 || count > std::streamoff(4 * 1024 * 1024))
            throw std::runtime_error("Missing or invalid cooked shader " + file.string());
        std::vector<char> code(static_cast<std::size_t>(count));
        input.seekg(0);
        if (!input.read(code.data(), count) || std::string_view(code.data(), 4) != "DXBC")
            throw std::runtime_error("Corrupt cooked shader " + file.string());
        return code;
    }

#ifndef ACE_SHIPPING
    void CookShaders(const fs::path& directory)
    {
        fs::create_directories(directory);
        for (const auto* entry : {"VS", "PS", "VSMesh", "VSGuide", "VSDepth", "VSOutline",
                                  "PSMesh", "PSDepth", "PSGuide", "PSOutline", "PSOpaque", "PSMasked", "PSTranslucent"})
        {
            const auto code = Compile(entry, entry[0] == 'V' ? "vs_5_0" : "ps_5_0");
            const auto file = directory / (std::string(entry) + ".cso");
            if (fs::exists(file))
                throw std::runtime_error("Refusing to overwrite " + file.string());
            std::ofstream output(file, std::ios::binary);
            output.write(code.data(), static_cast<std::streamsize>(code.size()));
            output.close();
            if (!output)
                throw std::runtime_error("Cannot write " + file.string());
        }
    }
#endif
}
