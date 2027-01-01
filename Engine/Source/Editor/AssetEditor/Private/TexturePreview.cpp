#include <AssetEditor/TexturePreview.h>

#include <algorithm>
#include <array>
#include <cmath>
#include <stdexcept>

namespace Ace::Edit::AssetsUI
{
    namespace
    {
        using Color = std::uint32_t;

        unsigned Byte(Color color, unsigned shift) { return (color >> shift) & 255u; }

        const auto Decode = [] {
            std::array<float, 256> values;
            for (std::size_t i = 0; i < values.size(); ++i)
            {
                const auto x = float(i) / 255;
                values[i] = x <= .04045f ? x / 12.92f : std::pow((x + .055f) / 1.055f, 2.4f);
            }
            return values;
        }();

        unsigned Encode(float x)
        {
            static const auto values = [] {
                std::array<unsigned, 4097> result;
                for (std::size_t i = 0; i < result.size(); ++i)
                {
                    const auto v = float(i) / 4096;
                    const float srgb = v <= .0031308f ? v * 12.92f : 1.055f * std::pow(v, 1.f / 2.4f) - .055f;
                    result[i] = unsigned(srgb * 255 + .5f);
                }
                return result;
            }();
            return values[std::size_t(std::clamp(x, 0.f, 1.f) * 4096 + .5f)];
        }

        // Include odd edge texels and average premultiplied linear colors to avoid dark cutout borders.
        Assets::Texture Half(const Assets::Texture& input)
        {
            Assets::Texture result{input.id, std::max(1u, input.width / 2), std::max(1u, input.height / 2), {}};
            result.pixels.reserve(result.width * result.height);
            for (auto y = 0u; y < result.height; ++y)
                for (auto x = 0u; x < result.width; ++x)
                {
                    const auto x0 = x * input.width / result.width, x1 = (x + 1) * input.width / result.width;
                    const auto y0 = y * input.height / result.height, y1 = (y + 1) * input.height / result.height;
                    unsigned alpha = 0;
                    float r = 0, g = 0, b = 0;
                    for (auto j = y0; j < y1; ++j)
                        for (auto i = x0; i < x1; ++i)
                        {
                            const auto color = input.pixels[j * input.width + i], a = color >> 24;
                            alpha += a;
                            r += Decode[Byte(color, 16)] * float(a);
                            g += Decode[Byte(color, 8)] * float(a);
                            b += Decode[Byte(color, 0)] * float(a);
                        }
                    const auto count = (x1 - x0) * (y1 - y0);
                    const auto sum = float(std::max(1u, alpha));
                    result.pixels.push_back((((alpha + count / 2) / count) << 24) | (Encode(r / sum) << 16)
                        | (Encode(g / sum) << 8) | Encode(b / sum));
                }
            return result;
        }

        // Reconstruct a BC1 palette for each block. This comparison never replaces cooked pixels.
        unsigned Pack565(Color c)
        {
            return ((c >> 8) & 0xf800) | ((c >> 5) & 0x7e0) | ((c >> 3) & 31);
        }

        Color Unpack565(unsigned v)
        {
            const auto r = v >> 11, g = (v >> 5) & 63, b = v & 31;
            return 0xff000000u | ((r * 8 + r / 4) << 16) | ((g * 4 + g / 16) << 8) | (b * 8 + b / 4);
        }

        unsigned Distance(Color a, Color b)
        {
            const auto red = int(Byte(a, 16)) - int(Byte(b, 16));
            const auto green = int(Byte(a, 8)) - int(Byte(b, 8));
            const auto blue = int(Byte(a, 0)) - int(Byte(b, 0));
            return unsigned(red * red + green * green + blue * blue);
        }

        Color Mix(Color a, Color b, unsigned weight)
        {
            Color out = 0xff000000u;
            for (const auto shift : {0u, 8u, 16u})
                out |= ((Byte(a, shift) * weight + Byte(b, shift)) / (weight + 1)) << shift;
            return out;
        }

        void BlockPreview(Assets::Texture& level)
        {
            for (auto y = 0u; y < level.height; y += 4)
                for (auto x = 0u; x < level.width; x += 4)
                {
                    std::array<Color*, 16> block;
                    unsigned count = 0;
                    bool cutout = false;
                    for (auto row = y; row < std::min(y + 4, level.height); ++row)
                        for (auto col = x; col < std::min(x + 4, level.width); ++col)
                        {
                            auto& pixel = level.pixels[row * level.width + col];
                            if (pixel >> 24 < 128)
                            {
                                cutout = true;
                                pixel = 0;
                            }
                            else
                                block[count++] = &pixel;
                        }
                    if (!count)
                        continue;
                    const auto farthest = [&](Color start) {
                        auto selected = *block[0];
                        unsigned best = 0;
                        for (auto i = 0u; i < count; ++i)
                        {
                            const auto distance = Distance(start, *block[i]);
                            if (distance > best)
                            {
                                best = distance;
                                selected = *block[i];
                            }
                        }
                        return selected;
                    };
                    const auto a = farthest(*block[0]), b = farthest(a);
                    auto left = Pack565(a), right = Pack565(b);
                    if (cutout ? left > right : left < right)
                        std::swap(left, right);
                    const auto p = Unpack565(left), q = Unpack565(right);
                    const std::array palette{p, q, Mix(p, q, cutout ? 1u : 2u), Mix(q, p, 2)};
                    for (auto i = 0u; i < count; ++i)
                    {
                        const auto pixel = *block[i];
                        auto choice = p, best = Distance(pixel, p);
                        for (auto j = 1u; j < (cutout ? 3u : 4u); ++j)
                        {
                            const auto distance = Distance(pixel, palette[j]);
                            if (distance < best)
                            {
                                best = distance;
                                choice = palette[j];
                            }
                        }
                        *block[i] = choice;
                    }
                }
        }

        struct ImageArea
        {
            float left, top, scale;

            bool Map(const Assets::Texture& level, int x, int y, float& u, float& v) const
            {
                u = (float(x) + .5f - left) / scale;
                v = (float(y) + .5f - top) / scale;
                return u >= 0 && u < float(level.width) && v >= 0 && v < float(level.height);
            }
        };

        ImageArea Area(const Assets::Texture& level, const TextureView& view)
        {
            level.Validate();
            if (view.width <= 0 || view.height <= 0 || view.width > 16384 || view.height > 16384 ||
                !(view.zoom > 0) || !std::isfinite(view.zoom) || !std::isfinite(view.panX) || !std::isfinite(view.panY))
                throw std::invalid_argument("Invalid texture preview area");
            const auto w = float(view.width), h = float(view.height);
            const auto scale = std::min(std::max(1.f, w - 48) / float(level.width),
                std::max(1.f, h - 48) / float(level.height)) * view.zoom;
            return {(w - float(level.width) * scale) * .5f + view.panX,
                    (h - float(level.height) * scale) * .5f + view.panY, scale};
        }

        Color Bilinear(const Assets::Texture& level, float u, float v)
        {
            const auto x = std::max(0.f, u - .5f), y = std::max(0.f, v - .5f);
            const auto x0 = unsigned(x), y0 = unsigned(y);
            const auto x1 = std::min(x0 + 1, level.width - 1), y1 = std::min(y0 + 1, level.height - 1);
            const auto a = level.pixels[y0 * level.width + x0], b = level.pixels[y0 * level.width + x1];
            const auto c = level.pixels[y1 * level.width + x0], d = level.pixels[y1 * level.width + x1];
            const auto s = x - float(x0), t = y - float(y0);
            Color result = 0;
            for (const auto shift : {0u, 8u, 16u, 24u})
            {
                const auto row = float(Byte(a, shift)) * (1 - s) + float(Byte(b, shift)) * s;
                const auto next = float(Byte(c, shift)) * (1 - s) + float(Byte(d, shift)) * s;
                result |= unsigned(row * (1 - t) + next * t + .5f) << shift;
            }
            return result;
        }

        Color Display(Color color, int channel, bool linear, unsigned bg)
        {
            if (channel == 5)
                return (color >> 24) * 0x010101;
            const auto value = [&](unsigned bit) {
                const auto sample = Byte(color, bit);
                return linear ? unsigned(Decode[sample] * 255 + .5f) : sample;
            };
            if (channel >= 2 && channel <= 4)
                return value(unsigned(4 - channel) * 8) * 0x010101;
            const auto alpha = channel == 0 ? color >> 24 : 255u;
            const auto blend = [&](unsigned bit) {
                return ((value(bit) * alpha + bg * (255 - alpha) + 127) / 255) << bit;
            };
            return blend(16) | blend(8) | blend(0);
        }
    }

    int LastMip(const Assets::Texture& texture)
    {
        int mip = 0;
        for (auto size = std::max(texture.width, texture.height); size > 1; size /= 2)
            ++mip;
        return mip;
    }

    Assets::Texture PreviewLevel(const Assets::Texture& texture, int mip, bool compress)
    {
        texture.Validate();
        if (mip < 0 || mip > LastMip(texture))
            throw std::invalid_argument("Invalid preview mip");
        auto level = mip ? Half(texture) : texture;
        for (int i = 1; i < mip; ++i)
            level = Half(level);
        if (compress)
            BlockPreview(level);
        return level;
    }

    std::size_t PreviewBytes(const Assets::Texture& level, bool compress)
    {
        return compress ? ((level.width + 3) / 4) * ((level.height + 3) / 4) * 8 : level.pixels.size() * 4;
    }

    std::optional<TextureView::Sample> TextureView::Probe(const Assets::Texture& level, int x, int y) const
    {
        float u{}, v{};
        if (x >= 0 && x < width && y >= 0 && y < height && Area(level, *this).Map(level, x, y, u, v))
            return Sample{int(u), int(v), level.pixels[unsigned(v) * level.width + unsigned(u)]};
        return {};
    }

    std::vector<std::uint32_t> TextureView::Render(const Assets::Texture& level) const
    {
        const auto area = Area(level, *this);
        std::vector<std::uint32_t> image(std::size_t(width * height), 0x11161c);
        for (int y = 0; y < height; ++y)
            for (int x = 0; x < width; ++x)
            {
                float u{}, v{};
                if (!area.Map(level, x, y, u, v))
                    continue;
                const auto pixel = nearest ? level.pixels[unsigned(v) * level.width + unsigned(u)] : Bilinear(level, u, v);
                const auto bg = ((x / 14 + y / 14) % 2) ? 61u : 41u;
                image[std::size_t(y * width + x)] = Display(pixel, channel, linear, bg);
            }
        return image;
    }
}
