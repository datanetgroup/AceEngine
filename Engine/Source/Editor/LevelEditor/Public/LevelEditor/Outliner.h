#pragma once

#include <LevelEditor/Document.h>

namespace Ace::Edit
{
    struct OutlineRow
    {
        Id actor{}; // Zero denotes a folder.
        std::string name, folder;
        int depth{};
        bool branch{}, expanded{}, match{};
    };

    // Folding and filtering belong to the view, separate from undoable edits.
    struct Outliner
    {
        Selection folded;
        std::set<std::string> closed;
        std::vector<OutlineRow> Rows(const Document& doc, const std::string& filter) const;
    };
}
