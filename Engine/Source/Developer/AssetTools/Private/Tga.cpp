#include "Import.h"

#include <stdexcept>

namespace Ace::AssetTools
{
    Assets::Texture ImportTga(const Recipe& recipe, const Assets::Bytes& bytes)
    {
        if (bytes.size() < 18 || bytes[1] != 0 || (bytes[2] != 2 && bytes[2] != 10)
            || (bytes[16] != 24 && bytes[16] != 32) || (bytes[17] & 0xc0))
            throw std::invalid_argument("Expected a 24 or 32 bit true-color TGA (raw or RLE)");
        const auto attributes = bytes[17] & 15;
        if (attributes && !(attributes == 8 && bytes[16] == 32))
            throw std::invalid_argument("Unsupported TGA alpha channel");
        Assets::Texture image;
        image.id = recipe.id;
        image.width = bytes[12] + std::uint32_t(bytes[13]) * 256;
        image.height = bytes[14] + std::uint32_t(bytes[15]) * 256;
        if (!image.width || !image.height || image.width > 4096 || image.height > 4096)
            throw std::invalid_argument("Expected TGA dimensions from 1 to 4096");
        const auto count = image.width * image.height;
        const bool compressed = bytes[2] == 10;
        const auto stride = std::size_t(bytes[16] / 8);
        std::size_t cursor = 18u + bytes[0]; // Optional image ID.
        const auto minimum = compressed ? ((count + 127u) / 128u) * (stride + 1) : count * stride;
        if (cursor + minimum > bytes.size())
            throw std::invalid_argument("Truncated TGA pixels");
        image.pixels.resize(count);
        for (std::uint32_t written = 0; written < count;)
        {
            if (cursor >= bytes.size())
                throw std::invalid_argument("Truncated TGA packet");
            const auto code = compressed ? bytes[cursor++] : 0;
            const auto length = compressed ? std::uint32_t(code & 127) + 1 : count;
            const bool repeat = (code & 128) != 0;
            if (length > count - written || cursor + (repeat ? 1u : length) * stride > bytes.size())
                throw std::invalid_argument("TGA packet exceeds image or file size");
            for (std::uint32_t i = 0; i < length; ++i, ++written)
            {
                const auto* p = bytes.data() + cursor + (repeat ? 0 : i * stride);
                const auto alpha = attributes ? std::uint32_t(p[3]) : 255u;
                const auto pixel = (alpha << 24) | (std::uint32_t(p[2]) << 16) | (std::uint32_t(p[1]) << 8) | p[0];
                const auto x = written % image.width, y = written / image.width;
                const auto col = bytes[17] & 16 ? image.width - 1 - x : x;
                const auto row = bytes[17] & 32 ? y : image.height - 1 - y;
                image.pixels[row * image.width + col] = pixel;
            }
            cursor += (repeat ? 1u : length) * stride;
        }
        image.Validate();
        return image;
    }
}
