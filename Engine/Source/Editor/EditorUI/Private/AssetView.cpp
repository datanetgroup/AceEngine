#include "AssetView.h"
#include <AssetEditor/TexturePreview.h>

#include <algorithm>
#include <cmath>
#include <stdexcept>

namespace Ace::Edit
{
    Assets::Id AssetViewState::Companion(const AssetTools::Entry& entry) const
    {
        if (page == Page::Collision)
            return entry.proxy;
        const auto level = std::min(lodIndex, entry.lods.size());
        return page == Page::Lods && level ? entry.lods[level - 1] : 0;
    }

    void AssetView::SetComparison(Assets::Model mesh)
    {
        comparison = std::move(mesh);
        comparisonTriangles = 0;
        for (const auto& piece : comparison.parts)
            comparisonTriangles += comparison.geometry.at(piece.geometry).indices.size() / 3;
        Invalidate();
    }

    void AssetView::Load(const AssetTools::Entry& entry, Assets::Package& package)
    {
        const auto oldSlot = slots.empty() ? 0 : slots.at(slot).second;
        id = entry.recipe.id;
        lodIndex = std::min(lodIndex, entry.lods.size());
        if (const auto linked = Companion(entry))
        {
            const auto other = std::ranges::find(package.models, linked, &Assets::Model::id);
            if (other == package.models.end())
                throw std::invalid_argument("Mesh comparison is missing from the preview package");
            SetComparison(std::move(*other));
        }
        else
            SetComparison({});
        if (entry.recipe.kind == AssetTools::Kind::Texture)
        {
            const auto it = std::ranges::find(package.textures, id, &Assets::Texture::id);
            if (it == package.textures.end())
                throw std::invalid_argument("Texture is missing from the preview package");
            texture = std::move(*it);
            maxMip = AssetsUI::LastMip(texture);
            mip = std::clamp(mip, 0, maxMip);
            PrepareTexture();
            return;
        }
        const auto it = std::ranges::find(package.models, id, &Assets::Model::id);
        if (it == package.models.end())
            throw std::invalid_argument("Mesh is missing from the preview package");
        model = std::move(*it);
        slots.assign(entry.recipe.slots.begin(), entry.recipe.slots.end());
        slot = std::min(slot, slots.size() - 1);
        if (slots.size() < 2)
            isolate = false;
        for (std::size_t i = 0; i < slots.size(); ++i)
            if (slots[i].second == oldSlot)
                slot = i;
        vertices = triangles = 0;
        const auto transforms = model.Transforms();
        for (const auto& geometry : model.geometry)
            vertices += geometry.vertices.size();
        for (const auto& part : model.parts)
        {
            const auto& geometry = model.geometry.at(part.geometry);
            const auto& transform = transforms.at(part.node);
            for (const auto index : geometry.indices)
            {
                const auto point = transform.Point(geometry.vertices[index].position);
                if (!triangles)
                    bounds = {point, point};
                else
                    bounds.Include(point);
                ++triangles;
            }
        }
        triangles /= 3;
    }

    void AssetView::Reset()
    {
        frame = true;
        zoom = 1;
        panX = panY = 0;
        Invalidate();
    }

    void AssetView::Zoom(int steps)
    {
        if (UV())
            return;
        if (Mesh())
            camera.Zoom(float(steps));
        else
        {
            const auto old = zoom;
            zoom = std::clamp(zoom * std::pow(1.25f, float(steps)), .25f, 256.f);
            panX *= zoom / old;
            panY *= zoom / old;
        }
        Invalidate();
    }

    void AssetView::Drag(Point point)
    {
        if (UV() || (point.x == last.x && point.y == last.y))
            return;
        const auto dx = float(point.x - last.x), dy = float(point.y - last.y);
        if (Mesh())
            camera.Orbit(.01f * dx, -.01f * dy);
        else
        {
            panX = std::clamp(panX + dx, -float(viewport.w) * zoom * .5f, float(viewport.w) * zoom * .5f);
            panY = std::clamp(panY + dy, -float(viewport.h) * zoom * .5f, float(viewport.h) * zoom * .5f);
        }
        last = point;
        Invalidate();
    }

    void AssetView::RenderMesh(const Render::Renderer& renderer, const Render::Library& gallery, RHI::Device& device,
                               const std::map<std::string, AssetTools::Materials::Compiled>& surfaces)
    {
        const auto w = viewport.w, h = viewport.h;
        if (image.width == w && image.height == h)
            return;
        if (!target)
            target = std::make_unique<RHI::Device>(device, nullptr, w, h);
        else
            target->Resize(w, h);
        camera.Resize(w, h);
        if (frame)
        {
            camera.Focus(bounds);
            frame = false;
        }
        const auto proxy = page == Page::Collision && comparison.id;
        const auto edges = proxy && overlay && comparisonTriangles <= OverlayLimit;
        const auto shown = !edges && comparison.id ? comparison.id : id;
        const std::array single{Render::Item{1, shown, {}, {}}};
        auto parts = gallery.Expand(single);
        if (!surfaces.empty())
        {
            if (parts.size() != model.parts.size())
                throw std::invalid_argument("Mesh parts changed during material preview");
            std::map<Id, const AssetTools::Materials::Compiled*> bindings;
            for (const auto& [name, key] : slots)
            {
                const auto& surface = surfaces.at(name);
                // Isolating one slot must not let an unrenderable sibling through Save.
                try
                {
                    target->PrepareSurface(Render::SurfacePassFor(surface.finish.shading));
                }
                catch (const std::runtime_error& error)
                {
                    throw SurfacePreviewError(name, surface.finish.shading, error.what());
                }
                bindings.emplace(key, &surface);
            }
            for (std::size_t i = 0; i < parts.size(); ++i)
            {
                const auto& source = *bindings.at(model.parts[i].slot);
                auto& material = parts[i].material;
                material.tint = source.color;
                material.cutoff = source.cutoff;
                material.finish = source.finish;
            }
        }
        if (isolate && page == Page::Materials && parts.size() == model.parts.size())
            for (std::size_t i = 0; i < parts.size(); ++i)
                parts[i].hidden = model.parts[i].slot != Selected().slot;
        Render::Options options;
        options.shadows = false;
        options.unlit = mode == 1;
        options.wireframe = mode == 2;
        options.worldNormals = mode == 3;
        options.bounds = boxes;
        Render::Lines lines;
        if (edges)
        {
            const auto transforms = comparison.Transforms();
            for (const auto& part : comparison.parts)
            {
                const auto& mesh = comparison.geometry.at(part.geometry);
                const auto point = [&](std::size_t i) {
                    return transforms.at(part.node).Point(mesh.vertices[mesh.indices[i]].position);
                };
                for (std::size_t i = 0; i < mesh.indices.size(); i += 3)
                {
                    Render::Line(lines, point(i), point(i + 1), 0x68ecc6);
                    Render::Line(lines, point(i + 1), point(i + 2), 0x68ecc6);
                    Render::Line(lines, point(i + 2), point(i), 0x68ecc6);
                }
            }
        }
        else if (proxy)
            for (auto& part : parts)
                part.material = {0x68ecc6, Render::White};
        if (pivot)
        {
            const auto length = std::max(.01f, .22f * Render::Length(bounds.high - bounds.low));
            Render::Line(lines, {}, {length, 0, 0}, 0xff776a);
            Render::Line(lines, {}, {0, length, 0}, 0x68ecc6);
            Render::Line(lines, {}, {0, 0, length}, 0x6ab7ff);
        }
        renderer.Draw(*target, camera, parts, options, lines);
        image = {w, h, target->ReadPixels(0, 0, w, h)};
    }

    void AssetView::RenderUV(const Thumbnail* background)
    {
        const auto w = viewport.w, h = viewport.h;
        if (image.width == w && image.height == h)
            return;
        const auto surface = Selected().slot;
        double u0 = 0, u1 = 1, v0 = 0, v1 = 1;
        for (const auto& part : model.parts)
            if (part.slot == surface)
                for (const auto& v : model.geometry[part.geometry].vertices)
                {
                    u0 = std::min(u0, double(v.u));
                    u1 = std::max(u1, double(v.u));
                    v0 = std::min(v0, double(v.v));
                    v1 = std::max(v1, double(v.v));
                }
        const double scale = std::min((w - 48) / (u1 - u0), (h - 48) / (v1 - v0));
        const double left = (w - (u1 + u0) * scale) * .5, top = (h - (v1 + v0) * scale) * .5;
        image = {w, h, std::vector<Color>(std::size_t(w * h), 0x11161c)};
        const auto x0 = int(left), x1 = int(left + scale), y0 = int(top), y1 = int(top + scale);
        for (int y = y0; y <= y1; ++y)
            for (int x = x0; x <= x1; ++x)
            {
                auto& color = image.pixels[std::size_t(y * w + x)];
                if (x == x0 || y == y0 || x == x1 || y == y1)
                    color = 0x778698;
                else if (background)
                {
                    const int tx = (x - x0) * background->width / (x1 - x0);
                    const int ty = (y - y0) * background->height / (y1 - y0);
                    color = (background->pixels[std::size_t(ty * background->width + tx)] >> 1) & 0x7f7f7f;
                }
                else
                    color = ((x - x0) * 8 / (x1 - x0) + (y - y0) * 8 / (y1 - y0)) % 2 ? 0x293340 : 0x202832;
            }

        // Draw into a cached image instead of issuing a UI draw call per triangle every frame.
        const auto project = [&](const Assets::Vertex& v) {
            return Point{int(left + scale * v.u), int(top + scale * v.v)};
        };
        for (const auto& part : model.parts)
        {
            if (part.slot != surface)
                continue;
            const auto& mesh = model.geometry[part.geometry];
            for (std::size_t i = 0; i < mesh.indices.size(); ++i)
            {
                const auto a = project(mesh.vertices[mesh.indices[i]]);
                const auto b = project(mesh.vertices[mesh.indices[i % 3 == 2 ? i - 2 : i + 1]]);
                const auto dx = b.x - a.x, dy = b.y - a.y;
                const int steps = std::max({std::abs(dx), std::abs(dy), 1});
                for (int j = 0; j <= steps; ++j)
                {
                    const auto x = a.x + dx * j / steps, y = a.y + dy * j / steps;
                    image.pixels[std::size_t(y * w + x)] = 0x72f4d0;
                }
            }
        }
    }
}
