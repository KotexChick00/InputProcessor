#pragma once
#include <Scene/Node.hpp>
#include <glm/glm.hpp>

namespace Editor
{
    // The world-space box of a node, for framing it with the camera.
    class NodeBounds
    {
    public:
        // The box around every enabled, non-empty MeshComponent of the node and its descendants (every vertex placed by
        // the model matrix of its node). False, with minimum and maximum untouched, when there is no mesh.
        static bool GetWorldBounds(const CoreEngine::Node& node, glm::vec3& minimum, glm::vec3& maximum);
    };
}
