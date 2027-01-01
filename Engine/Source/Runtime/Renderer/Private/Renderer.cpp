#include <Renderer/Renderer.h>

#include <algorithm>
#include <chrono>
#include <cmath>
#include <limits>
#include <stdexcept>

namespace Ace::Render
{
    RHI::SurfacePass SurfacePassFor(Assets::Shading shading)
    {
        switch (shading)
        {
        case Assets::Shading::Source: return RHI::SurfacePass::Source;
        case Assets::Shading::Opaque: return RHI::SurfacePass::Opaque;
        case Assets::Shading::Masked: return RHI::SurfacePass::Masked;
        case Assets::Shading::Translucent: return RHI::SurfacePass::Translucent;
        }
        throw std::invalid_argument("Unknown surface shader");
    }

    namespace
    {
        RHI::Model Pack(const Item& item, const Options& options)
        {
            const auto& m = item.transform;
            const auto& material = item.material;
            const auto flags = (options.selected.contains(item.id) ? RHI::Selected : 0u)
                | (options.worldNormals ? RHI::WorldNormals : 0u)
                | (options.unlit || material.unlit ? RHI::Unlit : 0u) | (material.cutoff << RHI::CutoffShift);
            return {{m.x.x, m.y.x, m.z.x, m.position.x}, {m.x.y, m.y.y, m.z.y, m.position.y},
                {m.x.z, m.y.z, m.z.z, m.position.z}, material.tint, flags, material.tileU, material.tileV};
        }

        RHI::ViewUniforms Uniforms(const View& view, const Options& options, Bounds bounds)
        {
            const auto sun = Unit(options.sun);
            const auto up = std::abs(sun.y) > .98f ? Vec3{0, 0, 1} : Vec3{0, 1, 0};
            const auto x = Unit(Cross(up, sun)), y = Cross(sun, x);
            const auto pivot = bounds.Center();
            const auto radius = std::max(.01f, .52f * Length(bounds.high - bounds.low));
            const auto row = [&](Vec3 basis, float offset) {
                const auto scaled = basis * (1.f / radius);
                return RHI::Float4{scaled.x, scaled.y, scaled.z, offset - Dot(pivot, scaled)};
            };
            return {view.Clip(), {row(x, 0), row(y, 0), row(sun * -.5f, .5f)},
                {sun.x, sun.y, sun.z, options.intensity}};
        }

        void DrawBounds(Lines& lines, Bounds box)
        {
            const auto corners = box.Corners();
            for (unsigned i = 0; i < corners.size(); ++i)
                for (auto bit : {1u, 2u, 4u})
                    if (!(i & bit))
                        Line(lines, corners[i], corners[i | bit], 0xfcc46a);
        }

        void Grid(Lines& lines, const View& view)
        {
            const auto pivot = view.State().pivot;
            const float scale = std::pow(10.f, std::floor(std::log10(view.MetersPerPixel(pivot) * 90)));
            const float x = std::floor(pivot.x / scale) * scale, z = std::floor(pivot.z / scale) * scale;
            const float half = 40 * scale;
            for (int i = -40; i <= 40; ++i)
            {
                const float d = float(i) * scale;
                const auto color = i % 5 == 0 ? 0x304355u : 0x192a38u;
                Line(lines, {x + d, 0, z - half}, {x + d, 0, z + half}, color);
                Line(lines, {x - half, 0, z + d}, {x + half, 0, z + d}, color);
            }
            Line(lines, {-half, .0005f, 0}, {half, .0005f, 0}, 0xc35a4b);
            Line(lines, {0, 0, 0}, {0, half, 0}, 0x60b585);
            Line(lines, {0, .0005f, -half}, {0, .0005f, half}, 0x467cbb);
        }

        bool CrossesBox(Bounds box, Ray ray, float nearest, float farthest)
        {
            const auto slab = [&](float origin, float direction, float low, float high) {
                if (direction == 0)
                    return low <= origin && origin <= high;
                const auto a = (low - origin) / direction;
                const auto b = (high - origin) / direction;
                nearest = std::max(nearest, std::min(a, b));
                farthest = std::min(farthest, std::max(a, b));
                return nearest <= farthest;
            };
            return slab(ray.origin.x, ray.direction.x, box.low.x, box.high.x)
                && slab(ray.origin.y, ray.direction.y, box.low.y, box.high.y)
                && slab(ray.origin.z, ray.direction.z, box.low.z, box.high.z);
        }

        // Test in local mesh space. Do not normalize the transformed ray.
        // Its parameter must remain a distance along the original world ray.
        float Intersect(const Geometry& mesh, Ray ray, float nearest, float farthest,
                        const Material& material, const auto& texture, Vec3& normal)
        {
            const auto at = [&](std::size_t corner) {
                const auto& v = mesh.vertices[mesh.indices[corner]];
                return Vec3{v.x, v.y, v.z};
            };
            float closest = farthest;
            for (std::size_t i = 0; i < mesh.indices.size(); i += 3)
            {
                const auto a = at(i), u = at(i + 1) - a, v = at(i + 2) - a;
                const auto p = Cross(ray.direction, v);
                const float determinant = Dot(u, p);
                if (std::abs(determinant) < 1e-8f)
                    continue;
                const auto origin = ray.origin - a;
                const float s = Dot(origin, p) / determinant;
                if (s < 0 || s > 1)
                    continue;
                const auto q = Cross(origin, u);
                const float t = Dot(ray.direction, q) / determinant;
                if (t < 0 || s + t > 1)
                    continue;
                const float d = Dot(v, q) / determinant;
                if (d < nearest || d >= closest)
                    continue;
                const bool translucent = material.finish.shading == Assets::Shading::Translucent;
                if (material.cutoff || translucent)
                {
                    const auto& va = mesh.vertices[mesh.indices[i]];
                    const auto& vb = mesh.vertices[mesh.indices[i + 1]];
                    const auto& vc = mesh.vertices[mesh.indices[i + 2]];
                    const float uCoord = va.u * (1 - s - t) + vb.u * s + vc.u * t;
                    const float vCoord = va.v * (1 - s - t) + vb.v * s + vc.v * t;
                    const auto alpha = texture.Alpha(uCoord * material.tileU, vCoord * material.tileV);
                    if (translucent ? alpha * float(material.finish.opacity) < 255.f : alpha < float(material.cutoff))
                        continue;
                }
                closest = d;
                normal = Cross(u, v);
            }
            return closest;
        }
    }

    void Line(Lines& lines, Vec3 start, Vec3 end, std::uint32_t color)
    {
        lines.push_back({start.x, start.y, start.z, color});
        lines.push_back({end.x, end.y, end.z, color});
    }

    Stats Renderer::Draw(RHI::Device& output, const View& view, std::span<const Item> scene,
                         const Options& options, std::span<const RHI::LineVertex> overlay) const
    {
        using Clock = std::chrono::steady_clock;
        const auto start = Clock::now();
        output.Resize(view.Width(), view.Height());
        if (!view.Ready())
            return {};
        if (options.intensity < 0 || !std::isfinite(options.intensity))
            throw std::invalid_argument("Invalid sunlight intensity");

        struct Group
        {
            Id mesh, texture;
            Assets::Finish finish;
            auto operator<=>(const Group&) const = default;
        };
        struct Pane
        {
            float distance;
            Group group;
            RHI::Model model;
        };
        std::map<Group, std::vector<RHI::Model>> groups;
        std::vector<Pane> transparent;
        const auto eye = view.Eye(), forward = view.Forward();
        Bounds bounds{view.State().pivot, view.State().pivot};
        Lines lines;
        if (options.grid)
            Grid(lines, view);
        const auto volume = view.Volume();
        std::size_t visible = 0;
        for (const auto& item : scene)
        {
            if (item.hidden)
                continue;
            const auto extent = Extent(item);
            if (!volume.Intersects(extent))
                continue;
            item.transform.Validate();
            if (!item.id || item.material.cutoff > 255 || !std::isfinite(item.material.tileU) || !std::isfinite(item.material.tileV))
                throw std::invalid_argument("Invalid item ID, alpha cutoff or texture scale");
            bounds.Include(extent.low);
            bounds.Include(extent.high);
            const Group group{item.mesh, item.material.texture, item.material.finish};
            if (group.finish.shading == Assets::Shading::Translucent)
                transparent.push_back({Dot(extent.Center() - eye, forward), group, Pack(item, options)});
            else
                groups[group].push_back(Pack(item, options));
            ++visible;
            if (options.bounds && (options.selected.empty() || options.selected.contains(item.id)))
                DrawBounds(lines, extent);
        }
        std::vector<RHI::Batch> batches;
        batches.reserve(groups.size() + transparent.size());
        const auto camera = view.State().projection == Projection::Orthographic
            ? RHI::Float4{-forward.x, -forward.y, -forward.z, 0} : RHI::Float4{eye.x, eye.y, eye.z, 1};
        const auto submit = [&](const Group& key, std::span<const RHI::Model> models) {
            const auto& f = key.finish;
            const auto pass = SurfacePassFor(f.shading);
            batches.push_back({meshes.at(key.mesh).gpu, textures.at(key.texture).gpu, models, pass,
                {camera, float(f.metallic) / 255, float(f.roughness) / 255, float(f.opacity) / 255, f.emission}});
        };
        for (const auto& [key, models] : groups)
            submit(key, models);
        // Translucent submeshes must blend back to front even across textures and geometry.
        std::ranges::stable_sort(transparent, std::greater{}, &Pane::distance);
        for (const auto& part : transparent)
            submit(part.group, {&part.model, 1});
        const auto submission = output.Render({Uniforms(view, options, bounds), batches, lines, overlay,
            options.wireframe, options.shadows && !options.unlit && !options.wireframe && !options.worldNormals});
        const auto cpu = std::chrono::duration<double, std::milli>(Clock::now() - start).count();
        return {visible, submission.draws, submission.uploadedBytes, cpu, output.GpuMilliseconds()};
    }

    float Renderer::LowestPoint(std::span<const Item> scene) const
    {
        // A transformed bounding box can extend below a rotated mesh. Use the
        // indexed geometry so a placed prefab actually touches the surface.
        auto lowest = std::numeric_limits<float>::infinity();
        for (const auto& item : scene)
        {
            if (item.hidden)
                continue;
            const auto& mesh = meshes.at(item.mesh).source;
            for (auto index : mesh.indices)
            {
                const auto& v = mesh.vertices[index];
                lowest = std::min(lowest, item.transform.Point({v.x, v.y, v.z}).y);
            }
        }
        return std::isfinite(lowest) ? lowest : 0.f;
    }

    std::optional<Hit> Renderer::Pick(const View& view, std::span<const Item> scene, Pixel pixel, bool includeLocked) const
    {
        if (!view.Ready() || pixel.x < 0 || pixel.y < 0 || pixel.x >= float(view.Width()) || pixel.y >= float(view.Height()))
            return {};
        const auto volume = view.Volume();
        const auto ray = view.ScreenRay(pixel);
        const float cosine = Dot(view.Forward(), ray.direction);
        const float nearDistance = view.State().nearPlane / cosine;
        float best = view.State().farPlane / cosine;
        std::optional<Hit> hit;
        for (const auto& item : scene)
        {
            if (item.hidden || (!includeLocked && !item.selectable))
                continue;
            const auto bounds = Extent(item);
            if (!volume.Intersects(bounds) || !CrossesBox(bounds, ray, nearDistance, best))
                continue;
            const auto inverse = item.transform.Inverse();
            Ray local{inverse.Point(ray.origin), inverse.Vector(ray.direction)};
            Vec3 face;
            const auto distance = Intersect(meshes.at(item.mesh).source, local, nearDistance, best,
                item.material, textures.at(item.material.texture), face);
            if (distance < best)
            {
                best = distance;
                auto normal = Unit({Dot(inverse.x, face), Dot(inverse.y, face), Dot(inverse.z, face)});
                if (Dot(normal, ray.direction) > 0)
                    normal = normal * -1.f;
                hit = Hit{item.id, ray.origin + ray.direction * best, best, normal};
            }
        }
        return hit;
    }

    std::set<Id> Renderer::Marquee(const View& view, std::span<const Item> scene, Pixel a, Pixel b) const
    {
        std::set<Id> selected;
        if (!view.Ready())
            return selected;
        const auto volume = view.Volume();
        for (const auto& item : scene)
        {
            if (item.hidden || !item.selectable)
                continue;
            const auto bounds = Extent(item);
            if (!volume.Intersects(bounds))
                continue;
            constexpr float infinity = std::numeric_limits<float>::infinity();
            Pixel low{infinity, infinity}, high{-infinity, -infinity};
            for (auto corner : bounds.Corners())
                if (auto pixel = view.Project(corner))
                {
                    low.x = std::min(low.x, pixel->x);
                    low.y = std::min(low.y, pixel->y);
                    high.x = std::max(high.x, pixel->x);
                    high.y = std::max(high.y, pixel->y);
                }
            if (low.x <= std::max(a.x, b.x) && high.x >= std::min(a.x, b.x)
                && low.y <= std::max(a.y, b.y) && high.y >= std::min(a.y, b.y))
                selected.insert(item.id);
        }
        return selected;
    }
}
