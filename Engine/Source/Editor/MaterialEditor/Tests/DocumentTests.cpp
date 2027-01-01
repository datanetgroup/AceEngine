#include <MaterialEditor/Document.h>
#include <TestSupport/Checks.h>

#include <sstream>

void RunMaterialEditorTests()
{
    using namespace Ace::Edit::Materials;
    using Ace::Assets::Shading;
    using Ace::Test::Check;
    using Ace::Test::ExpectThrow;
    const Surfaces imported{{"Inset", {0xcccccc, 0, {}}}, {"Rim", {0xffffff, 128, {}}}};
    Document doc({}, imported, "Inset");
    Check(!doc.Dirty() && doc.Valid() && !doc.Master() && doc.Preview() == imported, "Imported material view");
    doc.Create("Enamel");
    doc.SetValue(1, Parse("#209C96", true));
    doc.SetValue(2, Parse("0.3", false));
    doc.Select("Rim");
    doc.Bind("Enamel");
    doc.Override(1, Parse("E2A846", true));
    doc.Override(3, 1.f);
    Check(Format(doc.Master()->nodes.at(1).value) == "#209C96" &&
        doc.Preview().at("Rim").color == 0xe2a846 && doc.Preview().at("Rim").finish.metallic == 255 &&
        doc.Preview().at("Inset").color == 0x209c96 && !doc.Preview().at("Inset").finish.metallic, "Leaking overrides");
    ExpectThrow([&] { doc.Expose(1, {}); }, "Hid an overridden parameter");
    doc.Rename("Glaze");
    doc.Expose(1, "Tint color");
    Check(doc.Binding()->graph == "Glaze" && doc.ForSave().slots.at("Inset").graph == "Glaze" &&
        doc.Preview().at("Rim").color == 0xe2a846, "Rename lost references");
    doc.MarkSaved();
    const auto saved = doc.ForSave();
    const auto before = doc.Preview();
    doc.Move(2, 50, 90);
    Check(doc.Dirty() && doc.Preview() == before, "Moving changed the cooked result");
    doc.Undo();
    Check(!doc.Dirty(), "Save point not recovered");
    const auto multiply = doc.Add(Op::Multiply, 210, 230);
    const auto scale = doc.Add(Op::Scalar, 200, 320);
    doc.SetValue(scale, .6f);
    Check(!doc.Valid() && doc.Preview() == before && doc.Problem() == multiply && doc.ErrorGraph() == "Glaze",
        "In-progress edit replaced good preview");
    ExpectThrow([&] { doc.MarkSaved(); }, "Saved incomplete expression");
    doc.Connect({1, 0, true}, {multiply, 0, false});
    doc.Connect({multiply, 1, false}, {scale, 0, true});
    doc.Connect({multiply, 0, true}, {Surface, 0, false});
    Check(doc.Valid() && doc.Preview() != before && doc.Type({multiply, 0, true}) == "Color", "Typed multiplication");
    const auto invert = doc.Add(Op::Invert, 300, 240);
    doc.Connect({multiply, 0, true}, {invert, 0, false});
    const auto valid = doc.ForSave();
    const auto preview = doc.Preview();
    ExpectThrow([&] { doc.Connect({invert, 0, true}, {multiply, 0, false}); }, "Cycle");
    ExpectThrow([&] { doc.Connect({1, 0, true}, {Surface, 2, false}); }, "Color to metallic");
    ExpectThrow([&] { doc.Connect({1, 0, true}, {2, 0, true}); }, "Two outputs");
    ExpectThrow([&] { doc.SetValue(2, 0xffu); }, "Type conversion");
    Check(doc.ForSave() == valid, "Invalid connection changed the graph");
    doc.Disconnect({Surface, 1, false});
    Check(!doc.Valid() && doc.Problem() == Surface && doc.Preview() == preview, "Broken surface lost last valid preview");
    doc.Undo();
    Check(doc.ForSave() == valid, "Undo lost an expression");
    doc.Redo();
    Check(!doc.Valid(), "Redo failed to restore draft");
    doc.Connect({2, 0, true}, {Surface, 1, false});
    doc.SetShading(Shading::Translucent);
    Check(doc.Preview().at("Rim").finish.shading == Shading::Translucent, "Missing translucency");
    doc.SetShading(Shading::Masked);
    doc.SetCutoff(101);
    Check(doc.Preview().at("Inset").cutoff == 101, "Missing mask");
    doc.Remove(1);
    Check(!doc.Valid() && !doc.Binding()->overrides.contains(1), "Removed value kept an override");
    doc.Undo();
    Check(doc.Valid() && doc.Binding()->overrides.contains(1), "Undo removal lost override");
    doc.Override(1, {});
    doc.Unbind();
    Check(doc.Preview().at("Rim") == imported.at("Rim"), "Unbind did not restore the source");
    ExpectThrow([&] { doc.RemoveMaster("Glaze"); }, "Removed a bound master");
    doc.Select("Inset");
    doc.Unbind();
    doc.RemoveMaster("Glaze");
    Check(doc.ForSave() == Library{} && doc.Preview() == imported, "Orphaned master");
    std::stringstream file;
    saved.Write(file);
    Document reopened(Library::Read(file), imported, "Rim");
    Check(reopened.ForSave() == saved && reopened.Preview() == before && !reopened.CanUndo(), "Round trip");
    ExpectThrow([&] { Document missing(saved, {{"Rim", {}}}, "Rim"); }, "Missing bound slot");
    ExpectThrow([] { Parse("#A12", true); }, "Truncated color");
    ExpectThrow([] { Parse("nan", false); }, "Nonfinite scalar");
}
