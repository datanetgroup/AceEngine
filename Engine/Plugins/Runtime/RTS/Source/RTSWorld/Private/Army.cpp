#include <RTSWorld/Army.h>

#include <cmath>
#include <stdexcept>

namespace Ace::RTS
{
    namespace
    {
        std::int32_t Centimeters(float meters)
        {
            const auto cm = std::round(double(meters) * 100.0);
            if (!std::isfinite(cm) || cm < -MapLimit || cm > MapLimit)
                throw std::invalid_argument("Army placement outside the simulation map");
            return static_cast<std::int32_t>(cm);
        }
    }

    Units CreateArmies(const Scene::World& world)
    {
        Units result;
        for (auto handle : world.Actors())
        {
            for (const auto& part : world.Read(handle).components)
            {
                const auto* object = std::get_if<Reflect::Object>(&part.data);
                if (!object || object->Describe().id != 5101)
                    continue;
                const auto& army = object->Read<Army>();
                if (static_cast<std::size_t>(army.count) > MaxUnits - result.Dense().size())
                    throw std::length_error("Combined army markers exceed the unit limit");
                const auto placement = world.Global(handle, part.id);
                const auto spacing = float(army.spacing) / 100.f;
                for (int i = 0; i < army.count; ++i)
                {
                    const auto p = placement.Point({float(i % army.columns) * spacing, 0, float(i / army.columns) * spacing});
                    result.Spawn(static_cast<std::uint32_t>(army.team), {Centimeters(p.x), Centimeters(p.z)});
                }
            }
        }
        return result;
    }
}
