#pragma once

#include <Mechanisms/Door.h>
#include <Projects/Host.h>
#include <RHI/Device.h>
#include <World/World.h>

#include <array>

namespace Ace::Workshop
{
    struct Panel
    {
        Scene::Handle owner;
        Scene::Vec3 hinge;
        Scene::Mesh mesh;
        Mechanisms::Door door;
    };

    using Travel = std::array<float, 2>;

    struct Fixture
    {
        std::string name;
        std::size_t first;
        Scene::Vec3 origin;
    };

    void Leaf(std::vector<RHI::Instance>& boxes, Scene::Vec3 hinge, float side, float angle, unsigned color);

    struct Studio
    {
        float yaw, tilt, span;
        std::uint32_t wall;
        std::array<Panel, 2> panels;
        bool lamp;

        std::vector<RHI::Instance> Draw(Travel travel, std::vector<Fixture>* groups = nullptr) const;
        Travel Target() const;
        void Sync(Scene::World& world);
        void Switch(Scene::World& world, std::size_t panel, bool open);
    };

    Studio Read(const Projects::Project& project);
    void OpenLevel(const Projects::Project& project, Scene::Engine& engine, Scene::GameInstance& game, bool verify);
}
