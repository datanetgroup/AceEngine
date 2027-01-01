#include <AssetEditor/Inspectors.h>
#include <AssetEditor/TexturePreview.h>
#include <TestSupport/Checks.h>

#include <algorithm>
#include <memory>

void RunInspectorTests()
{
    using namespace Ace::Edit::AssetsUI;
    using Ace::Test::Check;
    using Ace::Test::ExpectThrow;
    const auto lifetime = std::make_shared<int>(0);
    {
        Inspectors registry;
        registry.Add({"demo.slots", "Slot inspector", Subject::Mesh, [lifetime](const Snapshot& info) {
            ++*lifetime;
            Panel rows{Heading{info.name}};
            for (const auto& slot : info.slots)
                rows.emplace_back(Property{slot.name, std::to_string(slot.texture)});
            return rows;
        }});
        Check(registry.Keys(Subject::Mesh).size() == 1, "Missing mesh provider");
        ExpectThrow([&] { registry.Add({"DEMO.SLOTS", "Duplicate", Subject::Texture, DescribeTexture}); },
            "Case-insensitive duplicate key");
        ExpectThrow([&] { registry.Add({"broken", "No callback", Subject::Mesh, {}}); }, "No inspector builder");
        Snapshot mesh{};
        mesh.name = "Medallion";
        mesh.slots.push_back({"Rim", 7});
        const auto info = registry.Build("demo.slots", mesh);
        Check(*lifetime == 1 && std::get<Property>(info.at(1)).label == "Rim", "Wrong inspector data");
        ExpectThrow([&] { registry.Build("ace.texture", mesh); }, "Applied a texture inspector to a mesh");
        registry.Add({"invalid.slot", "Invalid", Subject::Mesh, [](const Snapshot&) {
            return Panel{Controls{{{Preview::SelectSlot, "Pick", "", 4}}}};
        }});
        ExpectThrow([&] { registry.Build("invalid.slot", mesh); }, "Invalid preview request");
        Snapshot texture{};
        texture.subject = Subject::Texture;
        texture.texelX = texture.texelY = 3;
        texture.pixel = 0x7f421123;
        const auto result = registry.Build("ace.texture", texture);
        Check(std::get<Sample>(result.back()).color == 0x421123 && lifetime.use_count() == 2, "Inspector snapshot");
    }
    Check(lifetime.use_count() == 1, "Inspector callbacks escaped project lifetime");

    const Ace::Assets::Texture source{42, 3, 1, {0xff123456, 0x00000000, 0xff123456}};
    const auto mip = PreviewLevel(source, 1, false);
    Check(LastMip(source) == 1 && mip.width == 1 && mip.height == 1 && mip.pixels.at(0) == 0xaa123456,
        "Odd size or premultiplied filtering");
    const auto compressed = PreviewLevel(source, 0, true);
    Check(PreviewBytes(compressed, true) == 8 && source.pixels.front() == 0xff123456, "Preview changed source");
    ExpectThrow([&] { PreviewLevel(source, 2, false); }, "Invalid mip");
    const TextureView view{96, 80, 5};
    Check(!view.Probe(source, 0, 0) && view.Probe(source, 48, 40)->color == 0 &&
          view.Render(source).at(40 * 96 + 48) < 0x202020, "Alpha channel and texel probe disagree");
}
