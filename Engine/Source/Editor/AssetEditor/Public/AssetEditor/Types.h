#pragma once

#include <array>
#include <cstdint>
#include <string>
#include <string_view>

namespace Ace::Edit::AssetsUI
{
    // Stable keys are used in project content. Display text may change independently.
    enum class Kind { Actor, Pawn, Character, Camera, Light, Trigger, Data, Animation, Blackboard, StateTree, Query };

    struct Type
    {
        Kind kind;
        const char* key;
        const char* name;
        const char* description;
        Kind parent;
        bool placeable;
    };

    inline constexpr std::array Types{
        Type{Kind::Actor, "actor", "Actor", "Place a scripted object in the world", Kind::Actor, true},
        Type{Kind::Pawn, "pawn", "Pawn", "Control movement and a camera", Kind::Actor, true},
        Type{Kind::Character, "character", "Character", "Walk a pawn with a body and eye camera", Kind::Pawn, true},
        Type{Kind::Camera, "camera", "Camera actor", "Frame a view from a camera component", Kind::Actor, true},
        Type{Kind::Light, "light", "Point light", "Edit a light's color and intensity", Kind::Actor, true},
        Type{Kind::Trigger, "trigger", "Trigger volume", "Define a region for spatial queries", Kind::Actor, true},
        Type{Kind::Data, "data", "Data Asset", "Store reusable typed properties", Kind::Data, false},
        Type{Kind::Animation, "animation", "Animation Graph", "Preview transitions between motion states", Kind::Animation, false},
        Type{Kind::Blackboard, "blackboard", "Blackboard", "Set private memory defaults for each AI agent", Kind::Blackboard, false},
        Type{Kind::StateTree, "statetree", "State Tree", "Create a hierarchy of AI states and transitions", Kind::StateTree, false},
        Type{Kind::Query, "query", "Environment Query", "Find and rank targets around an actor", Kind::Query, false}
    };

    constexpr bool IsAI(Kind kind)
    {
        return kind == Kind::Blackboard || kind == Kind::StateTree || kind == Kind::Query;
    }

    const Type& Describe(Kind kind);
    Kind ParseKind(std::string_view key);
    bool IsA(Kind kind, Kind base);
    std::string LogicalPath(std::string_view folder, std::string_view name);
    std::string Fold(std::string value);
    // Strip only a known source suffix, keeping periods in the user's own label.
    std::string DisplayPath(std::string path);
    std::string RenamePath(std::string name, const std::string& original);
}
