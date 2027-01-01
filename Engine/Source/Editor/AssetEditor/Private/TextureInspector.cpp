#include <AssetEditor/Inspectors.h>

#include <algorithm>
#include <iomanip>
#include <sstream>

namespace Ace::Edit::AssetsUI
{
    namespace
    {
        std::string Size(std::size_t bytes)
        {
            if (bytes < 1024)
                return std::to_string(bytes) + " B";
            const bool large = bytes >= 1048576;
            std::ostringstream result;
            result << std::fixed << std::setprecision(2) << double(bytes) / (large ? 1048576. : 1024.)
                << (large ? " MiB" : " KiB");
            return result.str();
        }

        std::string Dimensions(unsigned width, unsigned height)
        {
            return std::to_string(width) + " x " + std::to_string(height) + " px";
        }
    }

    Panel DescribeTexture(const Snapshot& view)
    {
        const auto mip = "Mip " + std::to_string(view.mip) + " / " + std::to_string(view.lastMip);
        Panel rows{
            Heading{"Cooked texture"},
            Property{"Dimensions", Dimensions(view.width, view.height)},
            Property{"Format", "RGBA8    /    Straight alpha"},
            Property{"Color data", "sRGB    /    Linear alpha"},
            Property{"Sampling", "Bilinear    /    Repeat"},
            Property{"Full level", Size(std::size_t(view.width) * view.height * 4)},
            Heading{"Preview only"},
            Note{"Only the original level ships with the mesh."},
            Property{mip, Dimensions(view.previewWidth, view.previewHeight)},
            Controls{{
                {Preview::Mip, "Larger mip", "Preview a larger mip level", std::size_t(std::max(0, view.mip - 1)), false, view.mip > 0},
                {Preview::Mip, "Smaller mip", "Preview a smaller mip level", std::size_t(view.mip + 1), false, view.mip < view.lastMip}}},
            Controls{{
                {Preview::Sampling, view.nearest ? "Nearest" : "Bilinear", "Change texture filtering", 0, view.nearest},
                {Preview::ColorSpace, view.linear ? "Linear values" : "sRGB values", "Compare color spaces", 0, view.linear}}},
            Controls{{
                {Preview::Compression, view.compressed ? "BC1 preview" : "Uncompressed",
                    "Compare with a BC1 block palette and one-bit alpha", 0, view.compressed}}, Size(view.bytes)},
            Heading{"Texel"}
        };
        if (view.texelX < 0)
            rows.emplace_back(Note{"Move over the image to sample RGBA."});
        else
        {
            const auto channel = [&](unsigned bit) { return std::to_string((view.pixel >> bit) & 255); };
            rows.emplace_back(Sample{view.pixel & 0xffffff,
                "X " + std::to_string(view.texelX) + "    Y " + std::to_string(view.texelY),
                "R " + channel(16) + "   G " + channel(8) + "   B " + channel(0) + "   A " + channel(24)});
        }
        return rows;
    }
}
