#pragma once

#include <World/Transform.h>

#include <cstdint>
#include <span>
#include <vector>

namespace Ace::AssetTools
{
    // One winding-preserving triangulation and area-weighted normal per OBJ face.
    struct ObjFace
    {
        static constexpr std::size_t MaxCorners = 128;
        Scene::Vec3 area;
        std::vector<std::uint32_t> corners;
    };

    ObjFace Triangulate(std::span<const Scene::Vec3> polygon);
}
