#pragma once

#include <World/Map.h>

#include <string>

namespace Ace::AI
{
    // For a disposable command-line play world. Advances only character decisions.
    std::string Probe(Scene::World& world, const Scene::Map& cooked);
}
