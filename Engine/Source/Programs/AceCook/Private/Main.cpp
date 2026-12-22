#include <AssetTools/Cook.h>
#include <RHI/Cook.h>

#include <iostream>
#include <stdexcept>
#include <string_view>

namespace
{
    void Describe(const Ace::Assets::Package& package)
    {
        std::cout << "AceAssets " << package.Version() << " models=" << package.models.size()
                  << " textures=" << package.textures.size() << " placements=" << package.placements.size() << '\n';
        for (const auto& model : package.models)
        {
            std::size_t triangles = 0;
            for (const auto& part : model.parts)
                triangles += model.geometry.at(part.geometry).indices.size() / 3;
            std::cout << "model " << model.id << " geometry=" << model.geometry.size()
                      << " instances=" << model.parts.size() << " triangles=" << triangles << '\n';
            for (const auto& surface : model.materials)
            {
                std::cout << "  slot " << surface.slot << " texture=" << surface.texture
                          << " cutoff=" << surface.cutoff;
                const auto& finish = surface.finish;
                if (finish.shading != Ace::Assets::Shading::Source)
                    std::cout << " shading=" << (finish.shading == Ace::Assets::Shading::Masked ? "masked" :
                        finish.shading == Ace::Assets::Shading::Opaque ? "opaque" : "translucent")
                        << " tint=" << surface.color << " roughness=" << finish.roughness
                        << " metallic=" << finish.metallic << " opacity=" << finish.opacity << " emission=" << finish.emission;
                std::cout << '\n';
            }
        }
        for (const auto& texture : package.textures)
            std::cout << "texture " << texture.id << " size=" << texture.width << 'x' << texture.height << '\n';
        for (const auto& part : package.placements)
            std::cout << "placement " << part.id << " model=" << part.model << " footprintCm="
                      << part.widthCm << "x" << part.depthCm << '\n';
    }
}

int main(int argc, char** argv)
{
    using namespace Ace;
    try
    {
        if (argc == 3 && std::string_view(argv[1]) == "--shaders")
        {
            RHI::CookShaders(argv[2]);
            std::cout << "Cooked D3D11 shaders into " << argv[2] << '\n';
        }
        else if (argc == 3 && std::string_view(argv[1]) == "--inspect")
            Describe(Assets::Load(argv[2]));
        else if (argc == 6 && std::string_view(argv[2]) == "--out" && std::string_view(argv[4]) == "--cache")
        {
            const auto catalog = AssetTools::ReadCatalog(argv[1]);
            const auto result = AssetTools::Cook(catalog, argv[5], argv[3]);
            for (const auto& step : result.actions)
                std::cout << (step.rebuilt ? "built " : "cached ") << step.id << ' ' << step.key << '\n';
            std::cout << (result.changed ? "wrote " : "unchanged ") << argv[3] << '\n';
            Describe(result.package);
        }
        else
        {
            std::cout << "AceCook FILE.acecatalog --out FILE.acepack --cache DIRECTORY\n"
                         "AceCook --inspect FILE.acepack\n"
                         "AceCook --shaders NEW_DIRECTORY\n";
            return argc == 2 && std::string_view(argv[1]) == "--help" ? 0 : 2;
        }
        return 0;
    }
    catch (const std::exception& error)
    {
        std::cerr << "AceCook failed - " << error.what() << '\n';
        return 1;
    }
}
