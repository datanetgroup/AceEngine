#pragma once

#include "Studio.h"

#include <Renderer/Renderer.h>

namespace Ace::Workshop
{
    void Finish(std::span<Render::Item> parts);
    std::vector<Render::Item> ExtractStudio(const Studio& room, Travel travel);
    Render::Camera Lens(const Studio& room, Render::Projection projection, int width, int height);
    void Preview(const Studio& room);
    void CapturePreview(const Studio& room, const std::string& path);
    void CheckViews(const Studio& room, bool hardware);
    int Gallery(std::span<const std::string> args);
}
