#pragma once

#include <RTSSim/Units.h>
#include <Reflection/Annotations.h>
#include <World/World.h>

namespace Ace::Reflect
{
    void RegisterRTSWorld(Registry& destination);
}

namespace Ace::RTS
{
    ACE_RECORD(Component, 5101, 1, "Army marker")
    struct Army
    {
        ACE_FIELD(1, "Team", "Formation", "", Edit | Save, 1, 2)
        int team = 1;

        ACE_FIELD(2, "Units", "Formation", "", Edit | Save, 1, 100000)
        int count = 25000;

        ACE_FIELD(3, "Columns", "Formation", "", Edit | Save, 1, 1000)
        int columns = 250;

        ACE_FIELD(4, "Spacing", "Formation", "cm", Edit | Save, 1, 10000)
        int spacing = 150;
    };

    // Convert authoring transforms once. No object handles survive into Units.
    Units CreateArmies(const Scene::World& world);
}
