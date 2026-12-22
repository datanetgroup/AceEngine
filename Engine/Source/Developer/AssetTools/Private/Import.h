#pragma once

#include <AssetTools/Cook.h>

namespace Ace::AssetTools
{
    struct ObjImport
    {
        Assets::Model model;
        std::map<std::string, Assets::Id> slots;
    };

    // Discovery keeps existing slot IDs and allocates new ones. Cooking requires an exact match.
    ObjImport ImportObj(const Recipe& recipe, const Assets::Bytes& bytes, bool discover = false);
    Assets::Model ImportGltf(const Recipe& recipe, const Assets::Bytes& bytes);
    Assets::Texture ImportTga(const Recipe& recipe, const Assets::Bytes& bytes);
    Assets::Texture ImportImage(const Recipe& recipe, Assets::Bytes& bytes);
    std::string Digest(const Assets::Bytes& bytes);
    Assets::Bytes SolidPng(std::uint32_t color);
}
