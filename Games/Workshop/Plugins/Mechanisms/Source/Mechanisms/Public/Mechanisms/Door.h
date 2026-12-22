#pragma once

#include <Reflection/Annotations.h>
#include <Reflection/Registry.h>

namespace Ace::Reflect
{
    // Defined by the module's generated translation unit.
    void RegisterMechanisms(Registry& destination);
}

namespace Ace::Mechanisms
{
    ACE_ENUM(4100, 1, "Door state")
    enum class DoorState { Closed = 0, Open = 1 };

    ACE_RECORD(Component, 4201, 1, "Task light")
    struct Lamp
    {
        ACE_FIELD(1, "Illuminated", "State", "", Edit | Save | Script)
        bool lit = false;
    };

    ACE_RECORD(Component, 4101, 2, "Workshop door")
    struct Door
    {
        ACE_FIELD(11, "Opening angle", "Motion", "deg", Edit | Save | Script, 0, 105, 1)
        float angle = 80.f;

        ACE_FIELD(12, "Locked", "State", "", Edit | Save)
        bool locked = false;

        ACE_FIELD(13, "Open", "State", "", Edit | Save | Script)
        bool open = false;

        ACE_CALL(21, "Open", Script)
        void Open();

        ACE_CALL(22, "Close", Script)
        void Close();

        ACE_EVENT(23, "Switch changed", Script)
        void ReceiveSwitch(bool enabled);

        ACE_CALL(24, "Service latch", Internal)
        void Service();

    private:
        void ReleaseLatch();
    };
}
