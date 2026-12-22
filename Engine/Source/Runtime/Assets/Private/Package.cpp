#include <Assets/Package.h>

#include <algorithm>
#include <cmath>
#include <iterator>
#include <set>
#include <stdexcept>
#include <string>

namespace Ace::Assets
{
    namespace
    {
        template<class T>
        const T& Find(const std::vector<T>& list, Id id, const char* label)
        {
            const auto found = std::ranges::find(list, id, &T::id);
            if (found == list.end())
                throw std::invalid_argument(std::string("Unresolved ") + label + " " + std::to_string(id));
            return *found;
        }

        void Insert(std::set<Id>& seen, Id id)
        {
            if (!id || !seen.insert(id).second)
                throw std::invalid_argument("Invalid or duplicate ID " + std::to_string(id));
        }
    }

    void Texture::Validate() const
    {
        if (!id || !width || !height || width > 4096 || height > 4096 || pixels.size() != width * height)
            throw std::invalid_argument("Invalid texture dimensions or ID");
    }

    std::uint32_t Model::Version() const
    {
        return std::ranges::any_of(materials, [](const Material& m) { return m.finish.shading != Shading::Source; })
            ? SurfaceSchema : Schema;
    }

    std::uint32_t Package::Version() const
    {
        return std::ranges::any_of(models, [](const Model& model) { return model.Version() == SurfaceSchema; })
            ? SurfaceSchema : Schema;
    }

    const Material& Model::Surface(Id slot) const
    {
        const auto found = std::ranges::find(materials, slot, &Material::slot);
        if (found == materials.end())
            throw std::invalid_argument("Missing material slot " + std::to_string(slot));
        return *found;
    }

    std::vector<Scene::Transform> Model::Transforms() const
    {
        std::vector<Scene::Transform> result;
        result.reserve(nodes.size());
        for (const auto& node : nodes)
        {
            if (node.parent != NoParent && node.parent >= result.size())
                throw std::invalid_argument("Invalid mesh parent");
            const auto global = node.parent == NoParent ? node.local : result[node.parent] * node.local;
            global.Validate();
            result.push_back(global);
        }
        return result;
    }

    void Model::Validate() const
    {
        if (!id || parts.empty())
            throw std::invalid_argument("Model needs an ID and a visible part");
        Transforms();
        for (const auto& mesh : geometry)
        {
            if (mesh.indices.empty() || mesh.indices.size() % 3)
                throw std::invalid_argument("Expected indexed triangles");
            for (auto index : mesh.indices)
                if (index >= mesh.vertices.size())
                    throw std::invalid_argument("Vertex index outside mesh");
            for (const auto& vertex : mesh.vertices)
            {
                const auto p = vertex.position;
                const auto length2 = Dot(vertex.normal, vertex.normal);
                if (!std::isfinite(p.x) || !std::isfinite(p.y) || !std::isfinite(p.z)
                    || !std::isfinite(vertex.u) || !std::isfinite(vertex.v)
                    || !(std::abs(length2 - 1.f) < .002f))
                    throw std::invalid_argument("Nonfinite vertex or non-unit normal");
            }
        }
        std::set<Id> slots;
        for (const auto& material : materials)
        {
            Insert(slots, material.slot);
            const auto& finish = material.finish;
            if (material.color > 0xffffff || material.cutoff > 255 ||
                (material.cutoff && !material.texture && finish.shading == Shading::Source))
                throw std::invalid_argument("Invalid color or alpha cutoff");
            if (finish.shading > Shading::Translucent || finish.metallic > 255 || finish.roughness > 255 ||
                finish.opacity > 255 || finish.emission > 0xffffff ||
                (finish.shading == Shading::Source ? finish != Finish{} :
                    (finish.shading == Shading::Masked) != bool(material.cutoff)))
                throw std::invalid_argument("Invalid material parameters or blend mode");
        }
        for (const auto& part : parts)
            if (part.node >= nodes.size() || part.geometry >= geometry.size() || !slots.contains(part.slot))
                throw std::invalid_argument("Missing node, geometry or material slot on model " + std::to_string(id));
    }

    const Model& Package::FindModel(Id id) const { return Find(models, id, "model"); }
    const Texture& Package::FindTexture(Id id) const { return Find(textures, id, "texture"); }

    void Package::Validate() const
    {
        std::set<Id> ids, actors;
        for (const auto& texture : textures)
        {
            Insert(ids, texture.id);
            texture.Validate();
        }
        for (const auto& model : models)
        {
            Insert(ids, model.id);
            model.Validate();
            for (const auto& surface : model.materials)
                if (surface.texture)
                    FindTexture(surface.texture);
        }
        for (const auto& placement : placements)
        {
            Insert(actors, placement.id);
            FindModel(placement.model);
            placement.transform.Validate();
            if ((!placement.widthCm) != (!placement.depthCm))
                throw std::invalid_argument("Incomplete gameplay footprint");
        }
    }

    Package Merge(Package base, Package extension)
    {
        base.Validate();
        extension.Validate();
        std::ranges::move(extension.models, std::back_inserter(base.models));
        std::ranges::move(extension.textures, std::back_inserter(base.textures));
        std::ranges::move(extension.placements, std::back_inserter(base.placements));
        base.Validate();
        return base;
    }
}
