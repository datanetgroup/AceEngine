#include <Mechanisms/Door.h>

namespace Ace::Mechanisms
{
    void Door::Open()
    {
        if (!locked)
            open = true;
    }

    void Door::Close() { open = false; }

    void Door::ReceiveSwitch(bool enabled)
    {
        if (enabled)
            Open();
        else
            Close();
    }

    void Door::Service() { ReleaseLatch(); }
    void Door::ReleaseLatch() { locked = false; }
}
