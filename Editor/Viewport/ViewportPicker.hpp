#pragma once
#include <Scene/Node.hpp>
#include <glm/glm.hpp>

namespace CoreEngine
{
    class CameraComponent;
}

namespace Editor
{
    // Finds the node under the mouse: casts a ray from the camera through the cursor and tests it against the local
    // bounding box of every enabled MeshComponent in the tree (in the node's own space, so rotation and scale are exact).
    class ViewportPicker
    {
    public:
        // mouse and viewportSize in the same (logical) pixels, origin top-left. Null when nothing is hit.
        static CoreEngine::Node* Pick(CoreEngine::Node& root, const CoreEngine::CameraComponent& camera, const glm::vec2& mouse, const glm::vec2& viewportSize);

    private:
        // Distance along the (normalized world) ray to the box, or a negative value when it misses.
        static float IntersectBox(const glm::vec3& origin, const glm::vec3& direction, const glm::vec3& boxMin, const glm::vec3& boxMax);
    };
}
