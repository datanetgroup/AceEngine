#include "Workspace.h"
#include "PanelStyle.h"

namespace Ace::Edit
{
    using namespace Style;

    void Workspace::DrawDefinition(Canvas& c)
    {
        const auto& item = created.library.At(definition.id);
        using AssetsUI::Kind;
        const bool board = item.kind == Kind::Blackboard;
        const bool data = item.kind == Kind::Data || board;
        const auto color = AssetsUI::IsAI(item.kind) ? Mint : data ? Orange : 0xbc9afdu;
        c.Fill({0, 0, width + 2, height + 2}, Paper);
        c.Fill({0, 0, width, 59}, Top);
        AssetButton(c, {16, 14, 88, 30}, Action::DefinitionBack, 0, parentTree ? "< Tree" : "< Assets", "Go back    Esc");
        Separator(c, 121, 15, 28);
        c.Mark(data ? Icon::List : item.kind == Kind::Query ? Icon::Focus : Icon::Link, {138, 12, 32, 34}, color);
        c.Text({182, 7, width - 506, 25}, item.name, Text, 16, true);
        c.Text({182, 30, width - 506, 20}, std::string(AssetsUI::Describe(item.kind).name) +
            "    /    Content/" + item.folder, Subtle, 12);
        AssetButton(c, {width - 279, 14, 71, 30}, Action::DefinitionUndo, 0, "Undo", "Undo the last asset edit",
            false, !definition.undo.empty());
        AssetButton(c, {width - 201, 14, 71, 30}, Action::DefinitionRedo, 0, "Redo", "Restore an undone asset edit",
            false, !definition.redo.empty());
        AssetButton(c, {width - 123, 14, 107, 30}, Action::DefinitionSave, 0, "Save / check", "Validate this asset and save", true);
        Rule(c, 0, 59, width);
        if (item.kind == Kind::StateTree)
            DrawStateTree(c, item);
        else if (item.kind == Kind::Query)
            DrawQuery(c, item);
        else if (!data)
            DrawStates(c, item);
        else
        {
            const int split = width - 304;
            const int column = std::clamp(split / 2, 290, 500);
            c.Fill({0, 60, split, height - 93}, Deep);
            Separator(c, split, 60, height - 93);
            c.Text({22, 75, 186, 36}, (board ? "Keys    " : "Fields    ") + std::to_string(item.fields.size()), Text, 18, true);
            for (unsigned i = 0; i < 4; ++i)
            {
                const auto type = AssetsUI::FieldType(AssetsUI::DefaultField(i));
                AssetButton(c, {split - 357 + int(i) * 86, 77, 80, 31}, Action::AddField, i, std::string("+ ") + type,
                    std::string("Add a ") + type + " field", false, item.fields.size() < 128);
            }
            const int top = 159, rows = (height - top - 40) / 52;
            c.Text({34, 121, column - 58, 28}, board ? "KEY NAME" : "FIELD NAME", Dim, 11, true);
            c.Text({column, 121, 85, 28}, "TYPE", Dim, 11, true);
            c.Text({column + 92, 121, 125, 28}, board ? "DEFAULT" : "VALUE", Dim, 11, true);
            Rule(c, 20, 151, split - 40);
            definition.scroll = std::clamp(definition.scroll, 0, std::max(0, int(item.fields.size()) - rows));
            int i = -definition.scroll;
            for (const auto& [key, field] : item.fields)
            {
                const auto row = i++;
                if (row < 0 || row >= rows)
                    continue;
                const auto y = top + row * 52;
                c.Fill({20, y, split - 40, 47}, Paper, 5);
                InputBox(c, {30, y + 8, column - 48, 31}, Action::FieldName, field.name, key);
                c.Text({column, y, 85, 47}, AssetsUI::FieldType(field.value), Orange, 13, true);
                const Rect box{column + 92, y + 8, split - column - 171, 31};
                const auto label = Reflect::Format(field.value);
                if (const auto* flag = std::get_if<bool>(&field.value))
                    AssetButton(c, box, Action::FieldValue, key, label, "Toggle this value", *flag);
                else
                    InputBox(c, box, Action::FieldValue, label, key);
                Tool(c, {split - 62, y + 8, 31, 31}, Action::RemoveField, Icon::Close, "Remove this field", key);
            }
            if (item.fields.empty())
                c.Text({20, top + 44, split - 40, 28}, "Choose a field type above to add the first value.",
                    Subtle, 14, false, Align::Center);
            Scrollbar(c, {0, top, split - 6, height - top - 40}, definition.scroll, rows, int(item.fields.size()));
            if (board)
                DrawBlackboard(c, {split + 21, 81, width - split - 42, height - 120}, item.id);
            else
            {
                const int x = split + 21, w = width - x - 21;
                c.Text({x, 81, w, 26}, "Apply to actors", Text, 16, true);
                c.Text({x, 119, w, 22}, "Match the exact name and type of an", Subtle);
                c.Text({x, 141, w, 22}, "exposed variable in the actor graph.", Subtle);
                c.Text({x, 176, w, 22}, "Each selected actor receives a copy.", Subtle);
                c.Text({x, 198, w, 22}, "Later edits here leave copies unchanged.", Subtle);
                c.Text({x, 236, w, 24}, "Level selection", Dim, 12, true);
                c.Text({x, 262, w, 30}, std::to_string(document->Selected().size()) + " selected", Text, 15, true);
                AssetButton(c, {x, 305, w, 34}, Action::ApplyRecord, 0, "Apply to selection",
                    "Apply as one level edit. Return to the level to undo it.", true,
                    !document->Selected().empty() && !item.fields.empty());
                Rule(c, x, 364, w);
                c.Text({x, 380, w, 22}, "New Character and Pawn classes", Orange, 12, true);
                c.Text({x, 405, w, 22}, "Set the Float field Move speed, then", Subtle, 12);
                c.Text({x, 426, w, 22}, "apply it before starting play.", Subtle, 12);
            }
        }
        c.Fill({0, height - 33, width, 33}, Top);
        const auto hover = Hit(cursor);
        const auto hint = Clock::now() < noticeUntil ? notice : !hover.hint.empty() ? hover.hint :
            item.kind == Kind::StateTree ? "Top child has priority    Right-click a state to add a child or transition    Wheel to scroll" :
            item.kind == Kind::Query ? "Live preview of this level    First result wins    Distances include height" :
            data ? "Enter to apply    Esc to cancel    Ctrl + Z to undo" :
            "Click a state to edit    Drag its output onto another state    Wheel to zoom    F to frame";
        c.Text({16, height - 33, width - 245, 33}, hint, Subtle, 12);
        c.Text({width - 220, height - 33, 202, 33}, "Automatic save    /    Esc to exit", Mint, 12, true, Align::Right);
    }
}
