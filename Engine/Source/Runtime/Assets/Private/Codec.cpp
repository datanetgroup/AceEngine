#include <Assets/Package.h>

#include <bit>
#include <cstring>
#include <fstream>
#include <limits>
#include <stdexcept>
#include <type_traits>

namespace Ace::Assets
{
    namespace
    {
        static_assert(std::endian::native == std::endian::little);
        static_assert(sizeof(float) == 4 && std::numeric_limits<float>::is_iec559);
        constexpr std::size_t Limit = 256 * 1024 * 1024;
        constexpr std::uint32_t Magic = 0x41454341; // ACEA
        enum class Type : std::uint32_t { Scene = 1, Model, Texture };

        // Detect truncated or damaged cache records before allocating arrays.
        std::uint64_t Checksum(std::span<const std::uint8_t> bytes)
        {
            std::uint64_t hash = 14695981039346656037ull;
            for (auto byte : bytes)
                hash = (hash ^ byte) * 1099511628211ull;
            return hash;
        }

        struct Writer
        {
            Bytes bytes;
            std::uint32_t version = Schema;
            template<class T>
            void Scalar(const T& value)
            {
                static_assert(std::is_arithmetic_v<T>);
                if (bytes.size() > Limit - sizeof(T))
                    throw std::length_error("Package exceeds 256 MiB");
                const auto offset = bytes.size();
                bytes.resize(offset + sizeof(T));
                std::memcpy(bytes.data() + offset, &value, sizeof(T));
            }

            template<class T>
            void Count(const std::vector<T>& list)
            {
                if (list.size() > Limit / sizeof(T))
                    throw std::length_error("Asset array too large");
                Scalar(static_cast<std::uint32_t>(list.size()));
            }
        };

        struct Reader
        {
            std::span<const std::uint8_t> bytes;
            std::size_t budget = Limit;
            std::uint32_t version = Schema;

            template<class T>
            void Scalar(T& value)
            {
                static_assert(std::is_arithmetic_v<T>);
                if (bytes.size() < sizeof(T))
                    throw std::invalid_argument("Truncated asset record");
                std::memcpy(&value, bytes.data(), sizeof(T));
                bytes = bytes.subspan(sizeof(T));
            }

            template<class T>
            void Count(std::vector<T>& list)
            {
                std::uint32_t size{};
                Scalar(size);
                if (size > budget / sizeof(T) || size > bytes.size() / sizeof(std::uint32_t))
                    throw std::invalid_argument("Invalid asset array length");
                budget -= size * sizeof(T);
                list.resize(size);
            }
        };

        // The layout is explicit. Padding, addresses and C++ container internals
        // never appear in the stream. Reading and writing share the same order.
        void Record(auto& io, auto& value)
        {
            using T = std::remove_cvref_t<decltype(value)>;
            if constexpr (std::is_arithmetic_v<T>)
                io.Scalar(value);
            else if constexpr (std::is_same_v<T, Scene::Vec3>)
            {
                io.Scalar(value.x);
                io.Scalar(value.y);
                io.Scalar(value.z);
            }
            else if constexpr (std::is_same_v<T, Scene::Transform>)
            {
                Record(io, value.x);
                Record(io, value.y);
                Record(io, value.z);
                Record(io, value.position);
            }
            else if constexpr (std::is_same_v<T, Vertex>)
            {
                Record(io, value.position);
                Record(io, value.normal);
                io.Scalar(value.u);
                io.Scalar(value.v);
            }
            else if constexpr (std::is_same_v<T, Geometry>)
            {
                Record(io, value.vertices);
                Record(io, value.indices);
            }
            else if constexpr (std::is_same_v<T, Material>)
            {
                io.Scalar(value.slot);
                io.Scalar(value.texture);
                io.Scalar(value.color);
                io.Scalar(value.cutoff);
                if (io.version == SurfaceSchema)
                {
                    std::uint32_t mode = std::uint32_t(value.finish.shading);
                    io.Scalar(mode);
                    if constexpr (!std::is_const_v<std::remove_reference_t<decltype(value)>>)
                        value.finish.shading = Shading(mode);
                    io.Scalar(value.finish.metallic);
                    io.Scalar(value.finish.roughness);
                    io.Scalar(value.finish.opacity);
                    io.Scalar(value.finish.emission);
                }
            }
            else if constexpr (std::is_same_v<T, Node>)
            {
                io.Scalar(value.parent);
                Record(io, value.local);
            }
            else if constexpr (std::is_same_v<T, Part>)
            {
                io.Scalar(value.node);
                io.Scalar(value.geometry);
                io.Scalar(value.slot);
            }
            else if constexpr (std::is_same_v<T, Model>)
            {
                io.Scalar(value.id);
                Record(io, value.geometry);
                Record(io, value.materials);
                Record(io, value.nodes);
                Record(io, value.parts);
            }
            else if constexpr (std::is_same_v<T, Texture>)
            {
                io.Scalar(value.id);
                io.Scalar(value.width);
                io.Scalar(value.height);
                Record(io, value.pixels);
            }
            else if constexpr (std::is_same_v<T, Placement>)
            {
                io.Scalar(value.id);
                io.Scalar(value.model);
                Record(io, value.transform);
                io.Scalar(value.widthCm);
                io.Scalar(value.depthCm);
            }
            else if constexpr (std::is_same_v<T, Package>)
            {
                Record(io, value.models);
                Record(io, value.textures);
                Record(io, value.placements);
            }
            else
            {
                io.Count(value);
                for (auto& item : value)
                    Record(io, item);
            }
        }

        Bytes Write(const auto& value, Type type)
        {
            value.Validate();
            Writer io;
            if constexpr (requires { value.Version(); })
                io.version = value.Version();
            io.Scalar(Magic);
            io.Scalar(io.version);
            io.Scalar(static_cast<std::uint32_t>(type));
            Record(io, value);
            io.Scalar(Checksum(io.bytes));
            return std::move(io.bytes);
        }

        template<class T>
        T Read(std::span<const std::uint8_t> data, Type type)
        {
            if (data.size() < 20 || data.size() > Limit)
                throw std::invalid_argument("Invalid asset size");
            Reader io{data.first(data.size() - 8)};
            std::uint32_t magic{}, tag{};
            io.Scalar(magic);
            io.Scalar(io.version);
            io.Scalar(tag);
            const bool compatible = io.version == Schema || (io.version == SurfaceSchema && type != Type::Texture);
            if (magic != Magic || !compatible || tag != static_cast<std::uint32_t>(type))
                throw std::invalid_argument("Incompatible asset schema or record kind");
            std::uint64_t saved{};
            Reader{data.last(8)}.Scalar(saved);
            if (saved != Checksum(data.first(data.size() - 8)))
                throw std::invalid_argument("Asset checksum mismatch");
            T value;
            Record(io, value);
            if (!io.bytes.empty())
                throw std::invalid_argument("Trailing asset data");
            value.Validate();
            return value;
        }
    }

    Bytes Encode(const Package& package) { return Write(package, Type::Scene); }
    Bytes Encode(const Model& model) { return Write(model, Type::Model); }
    Bytes Encode(const Texture& texture) { return Write(texture, Type::Texture); }
    Package Decode(std::span<const std::uint8_t> bytes) { return Read<Package>(bytes, Type::Scene); }
    Model DecodeModel(std::span<const std::uint8_t> bytes) { return Read<Model>(bytes, Type::Model); }
    Texture DecodeTexture(std::span<const std::uint8_t> bytes) { return Read<Texture>(bytes, Type::Texture); }

    Package Load(const std::filesystem::path& path)
    {
        try
        {
            std::ifstream input(path, std::ios::binary | std::ios::ate);
            const auto length = input.tellg();
            if (!input || length < 0 || length > std::streamoff(Limit))
                throw std::runtime_error("Cannot open package or file too large");
            Bytes bytes(static_cast<std::size_t>(length));
            input.seekg(0);
            if (!input.read(reinterpret_cast<char*>(bytes.data()), length))
                throw std::runtime_error("Package read failed");
            return Decode(bytes);
        }
        catch (const std::exception& error)
        {
            throw std::runtime_error(path.string() + " - " + error.what());
        }
    }
}
