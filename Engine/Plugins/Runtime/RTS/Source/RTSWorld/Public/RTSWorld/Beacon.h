#pragma once

#include <Reflection/Annotations.h>
#include <Reflection/Registry.h>

namespace Ace::RTS
{
    // Signature-only bindings. The gameplay policy supplies sampled values
    // and intercepts requests before any reflected implementation can run.
    ACE_RECORD(Component, 5102, 1, "Capture beacon")
    struct Beacon
    {
        ACE_EVENT(1, "Control changed", Script)
        void Control(bool held);

        ACE_EVENT(2, "Hold complete", Script)
        void Deadline();

        ACE_CALL(3, "Start hold timer", Script)
        void Start(int ticks);

        ACE_CALL(4, "Cancel hold timer", Script)
        void Cancel();

        ACE_CALL(5, "Claim points", Script)
        void Claim(int points);

        ACE_FIELD(6, "Friendly units", "Zone", "", Script)
        int friendly = 0;

        ACE_FIELD(7, "Reward draw", "Zone", "", Script)
        int reward = 0;
    };
}
