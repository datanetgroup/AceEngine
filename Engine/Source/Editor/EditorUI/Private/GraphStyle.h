#pragma once

#include "Workspace.h"
#include "PanelStyle.h"

namespace Ace::Edit::Ink
{
    using Style::Top, Style::Deep, Style::Tile, Style::Edge, Style::Text, Style::Subtle, Style::Dim;
    using Style::Mint, Style::Active, Style::Red;
    extern thread_local const Color &Panel, &Amber;
    constexpr Color Yellow = 0xffdb79;
    constexpr Color Purple = 0xb19afa, Blue = 0x71bfff, Pink = 0xff829f;

    inline Color Tint(Graph::Pin pin)
    {
        switch (pin)
        {
        case Graph::Pin::Bool: return Pink;
        case Graph::Pin::Int: return Blue;
        case Graph::Pin::Float: return Mint;
        case Graph::Pin::Text: return Purple;
        default: return 0xc6d1de;
        }
    }

    inline Color Accent(Graph::Op op)
    {
        using Graph::Op;
        switch (op)
        {
        case Op::Event:
        case Op::Receive:
        case Op::CustomEvent: return Amber;
        case Op::Read:
        case Op::Load:
        case Op::Literal: return Mint;
        case Op::Store:
        case Op::Write: return Purple;
        case Op::Send:
        case Op::Call: return Blue;
        default: return Yellow;
        }
    }

    inline std::string Category(Graph::Op op)
    {
        using Graph::Op;
        switch (op)
        {
        case Op::Event: return "EVENT";
        case Op::Read: return "PROPERTY";
        case Op::Write: return "SET PROPERTY";
        case Op::Call: return "CALL";
        case Op::Literal: return "LITERAL";
        case Op::Load: return "VARIABLE";
        case Op::Store: return "SET VARIABLE";
        case Op::Function: return "FUNCTION";
        case Op::Invoke: return "RUN FUNCTION";
        case Op::CustomEvent: return "CUSTOM EVENT";
        case Op::Emit: return "EMIT EVENT";
        case Op::Receive: return "RECEIVE";
        case Op::Send: return "SEND TO TARGET";
        default: return "FLOW";
        }
    }

    inline void Pill(Canvas& c, Rect r, const std::string& label, Color bg = Tile, Color fg = Text)
    {
        c.Fill(r, bg, 5);
        c.Text(r, label, fg, 12, true, Align::Center);
    }
}
