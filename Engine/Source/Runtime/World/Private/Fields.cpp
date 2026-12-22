#include <World/Fields.h>

#include <cmath>
#include <stdexcept>

namespace Ace::Scene
{
    namespace
    {
        Reflect::Property Property(BuiltinField id, const char* name, const char* label, const char* category,
                                   const char* units, Reflect::Value initial)
        {
            return {{id, name, label, category, units, true, true, false, {}, 0}, std::move(initial)};
        }

        std::uint32_t Color(const Reflect::Value& value)
        {
            const auto v = std::get<int>(value);
            if (v < 0 || v > 0xffffff)
                throw std::invalid_argument("Expected a 24-bit RGB color");
            return std::uint32_t(v);
        }
    }

    const Reflect::Type& DescribePart(const Component& part)
    {
        if (const auto* object = std::get_if<Reflect::Object>(&part.data))
            return object->Describe();
        static const Reflect::Type mesh{0, 1, Reflect::Kind::Component, "Mesh", "Mesh", {
            Property(MeshAsset, "asset", "Mesh", "Appearance", "", Reflect::AssetRef{1, 0}),
            Property(MeshTint, "color", "Tint", "Appearance", "", 0xffffff)}, {}, {}};
        static const Reflect::Type light{0, 1, Reflect::Kind::Component, "Light", "Light", {
            Property(LightColor, "color", "Color", "Lighting", "", 0xffffff),
            Property(LightIntensity, "intensity", "Intensity", "Lighting", "", 1.f)}, {}, {}};
        static const Reflect::Type camera{0, 1, Reflect::Kind::Component, "Camera", "Camera", {
            Property(CameraFov, "verticalDegrees", "Vertical FOV", "Lens", "deg", 60.f),
            Property(CameraNear, "nearMeters", "Near clip", "Lens", "m", .1f),
            Property(CameraFar, "farMeters", "Far clip", "Lens", "m", 1000.f)}, {}, {}};
        static const Reflect::Type volume{0, 1, Reflect::Kind::Component, "Volume", "Box volume", {
            Property(VolumeWidth, "width", "Width", "Bounds", "m", 2.f),
            Property(VolumeHeight, "height", "Height", "Bounds", "m", 2.f),
            Property(VolumeDepth, "depth", "Depth", "Bounds", "m", 2.f),
            Property(VolumeEnabled, "enabled", "Enabled", "Bounds", "", true)}, {}, {}};
        static const Reflect::Type trigger{0, 1, Reflect::Kind::Component, "Trigger", "Box trigger",
            volume.properties, {}, {}};
        if (const auto* box = std::get_if<Volume>(&part.data)) return box->trigger ? trigger : volume;
        if (std::holds_alternative<Mesh>(part.data)) return mesh;
        if (std::holds_alternative<Light>(part.data)) return light;
        return camera;
    }

    Reflect::Value ReadField(const Component& part, Reflect::Id field)
    {
        if (const auto* object = std::get_if<Reflect::Object>(&part.data))
            return object->Get(field);
        if (const auto* mesh = std::get_if<Mesh>(&part.data))
        {
            if (field == MeshAsset) return Reflect::AssetRef{mesh->asset, 0};
            if (field == MeshTint) return int(mesh->color);
        }
        else if (const auto* light = std::get_if<Light>(&part.data))
        {
            if (field == LightColor) return int(light->color);
            if (field == LightIntensity) return light->intensity;
        }
        else if (const auto* camera = std::get_if<Camera>(&part.data))
        {
            if (field == CameraFov) return camera->verticalDegrees;
            if (field == CameraNear) return camera->nearMeters;
            if (field == CameraFar) return camera->farMeters;
        }
        else if (const auto* box = std::get_if<Volume>(&part.data))
        {
            if (field == VolumeWidth) return box->size.x;
            if (field == VolumeHeight) return box->size.y;
            if (field == VolumeDepth) return box->size.z;
            if (field == VolumeEnabled) return box->enabled;
        }
        throw std::invalid_argument("Unknown field on " + DescribePart(part).name);
    }

    void WriteField(Component& part, Reflect::Id field, const Reflect::Value& value)
    {
        if (auto* object = std::get_if<Reflect::Object>(&part.data))
        {
            object->Set(field, value);
            return;
        }
        if (ReadField(part, field).index() != value.index())
            throw std::invalid_argument("Incompatible component value");
        if (auto* number = std::get_if<float>(&value); number && !std::isfinite(*number))
            throw std::invalid_argument("Expected a finite component value");
        switch (field)
        {
        case MeshAsset:
        {
            const auto id = std::get<Reflect::AssetRef>(value).id;
            if (!id)
                throw std::invalid_argument("Choose a mesh asset");
            std::get<Mesh>(part.data).asset = id;
            break;
        }
        case MeshTint: std::get<Mesh>(part.data).color = Color(value); break;
        case LightColor: std::get<Light>(part.data).color = Color(value); break;
        case LightIntensity: std::get<Light>(part.data).intensity = std::get<float>(value); break;
        case CameraFov: std::get<Camera>(part.data).verticalDegrees = std::get<float>(value); break;
        case CameraNear: std::get<Camera>(part.data).nearMeters = std::get<float>(value); break;
        case CameraFar: std::get<Camera>(part.data).farMeters = std::get<float>(value); break;
        case VolumeWidth: std::get<Volume>(part.data).size.x = std::get<float>(value); break;
        case VolumeHeight: std::get<Volume>(part.data).size.y = std::get<float>(value); break;
        case VolumeDepth: std::get<Volume>(part.data).size.z = std::get<float>(value); break;
        case VolumeEnabled: std::get<Volume>(part.data).enabled = std::get<bool>(value); break;
        default: throw std::invalid_argument("Unknown component field");
        }
    }
}
