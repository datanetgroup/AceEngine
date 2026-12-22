#pragma once

#include <World/World.h>

namespace Ace::Scene
{
    // Native components use the same property descriptions and Level overrides
    // as reflected components. Type zero is reserved for these fixed field IDs.
    enum BuiltinField : Reflect::Id
    {
        MeshAsset = 1, MeshTint, LightColor, LightIntensity, CameraFov, CameraNear, CameraFar,
        VolumeWidth, VolumeHeight, VolumeDepth, VolumeEnabled
    };

    const Reflect::Type& DescribePart(const Component& part);
    Reflect::Value ReadField(const Component& part, Reflect::Id field);
    void WriteField(Component& part, Reflect::Id field, const Reflect::Value& value);
}
