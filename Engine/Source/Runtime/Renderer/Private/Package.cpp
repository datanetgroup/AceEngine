#include <Renderer/Renderer.h>

namespace Ace::Render
{
    std::vector<Item> Renderer::Load(RHI::Device& device, const Assets::Package& package)
    {
        package.Validate();
        std::map<Id, Id> images{{0, White}};
        std::map<Id, std::vector<Id>> geometry;
        std::map<Id, std::vector<Transform>> nodes;
        std::vector<Item> items;
        for (const auto& texture : package.textures)
        {
            while (textures.contains(nextTexture))
                ++nextTexture;
            Register(device, nextTexture, static_cast<int>(texture.width), static_cast<int>(texture.height), texture.pixels);
            images.emplace(texture.id, nextTexture++);
        }
        for (const auto& model : package.models)
        {
            nodes.emplace(model.id, model.Transforms());
            auto& ids = geometry[model.id];
            for (const auto& mesh : model.geometry)
            {
                Geometry copy;
                copy.indices = mesh.indices;
                copy.vertices.reserve(mesh.vertices.size());
                for (const auto& v : mesh.vertices)
                    copy.vertices.push_back({v.position.x, v.position.y, v.position.z,
                        v.normal.x, v.normal.y, v.normal.z, v.u, v.v});
                while (meshes.contains(nextMesh))
                    ++nextMesh;
                Register(device, nextMesh, std::move(copy));
                ids.push_back(nextMesh++);
            }
        }
        for (const auto& placement : package.placements)
        {
            const auto& model = package.FindModel(placement.model);
            for (const auto& part : model.parts)
            {
                const auto& surface = model.Surface(part.slot);
                items.push_back({placement.id, geometry.at(model.id).at(part.geometry),
                    placement.transform * nodes.at(model.id).at(part.node),
                    {surface.color, images.at(surface.texture), 1, 1, false, surface.cutoff, surface.finish},
                    false, placement.transform});
            }
        }
        return items;
    }

    void Library::Load(Renderer& renderer, RHI::Device& device, const Assets::Package& package)
    {
        auto models = package;
        models.placements.clear();
        for (const auto& model : models.models)
            models.placements.push_back({model.id, model.id, {}});
        std::map<Id, std::vector<Item>> next;
        for (const auto& part : renderer.Load(device, models))
            next[part.id].push_back(part);
        parts = std::move(next);
    }

    bool Library::Contains(Id mesh) const
    {
        return mesh == Box || mesh == Spindle || parts.contains(mesh);
    }

    std::vector<Item> Library::Expand(std::span<const Item> items) const
    {
        std::vector<Item> result;
        result.reserve(items.size());
        for (auto item : items)
        {
            if (const auto found = parts.find(item.mesh); found != parts.end())
            {
                for (auto part : found->second)
                {
                    part.id = item.id;
                    part.hidden = item.hidden;
                    part.selectable = item.selectable;
                    // A placed model keeps its imported materials. Modulate
                    // each surface by the actor's mesh tint, including overrides.
                    const auto channel = [&](unsigned shift) {
                        const auto a = (part.material.tint >> shift) & 255u;
                        const auto b = (item.material.tint >> shift) & 255u;
                        return ((a * b + 127u) / 255u) << shift;
                    };
                    part.material.tint = channel(16) | channel(8) | channel(0);
                    part.material.unlit = part.material.unlit || item.material.unlit;
                    part.pivot = item.pivot.value_or(item.transform);
                    part.transform = item.transform * part.transform;
                    result.push_back(part);
                }
            }
            else
            {
                if (!Contains(item.mesh))
                {
                    item.mesh = Box;
                    item.material = {0xef4087, Checker, 5, 5};
                }
                result.push_back(item);
            }
        }
        return result;
    }
}
