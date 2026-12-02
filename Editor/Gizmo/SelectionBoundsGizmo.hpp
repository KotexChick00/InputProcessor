#pragma once
#include <ECS/ECS.hpp>
#include <Scene/Node.hpp>
#include <Systems/Renderer/RendererPrimitives.hpp>
#include <glm/glm.hpp>
#include <array>

namespace CoreEngine
{
    class CameraComponent;
}

namespace Editor
{
    // Orange wire box around the selected node:
    //   - a node with an enabled MeshComponent: the mesh's own bounding box, turned and scaled with the node;
    //   - otherwise (a group, an imported model's root): the world axis-aligned box around every enabled mesh below it;
    //   - hidden when there is no mesh at all.
    // The edges are thin tubes rebuilt every frame (in world space) so they keep about the same width on screen. Drawn
    // with depth test (hidden behind the scene) and before the transform handles. An editor actor outside the scene tree.
    class SelectionBoundsGizmo
    {
    public:
        void Create(const CoreEngine::RendererConfiguration& rendererConfiguration);
        // Every frame. viewportSize in logical pixels.
        void Update(const CoreEngine::Node* node, const CoreEngine::CameraComponent& camera, const glm::vec2& viewportSize);

    private:
        using Corners = std::array<glm::vec3, 8>; // Corner i: x from bit 0, y from bit 1, z from bit 2 (min / max)

        // World corners of the box to draw. False when the node has nothing to bound.
        static bool GetWorldCorners(const CoreEngine::Node& node, Corners& corners);
        // World size of one pixel at point.
        static float GetWorldPerPixel(const CoreEngine::CameraComponent& camera, const glm::vec3& point, float viewportHeight);

    private:
        CoreEngine::ECS::Actor mActor;
    };
}
