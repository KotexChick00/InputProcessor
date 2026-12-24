#pragma once
#include <pch.h>
#include <glm/glm.hpp>

namespace CoreEngine
{
    // An axis-aligned box in world space: its center and half its size.
    struct WorldBox
    {
        glm::vec3 Center = glm::vec3(0.f);
        glm::vec3 HalfSize = glm::vec3(0.f);

        // The box around a mesh-space box (center, halfSize) moved by model, also when it rotates, scales or shears.
        static WorldBox FromMesh(const glm::mat4& model, const glm::vec3& center, const glm::vec3& halfSize)
        {
            WorldBox box;
            box.Center = glm::vec3(model * glm::vec4(center, 1.f));
            box.HalfSize = glm::abs(glm::vec3(model[0])) * halfSize.x + glm::abs(glm::vec3(model[1])) * halfSize.y +
                glm::abs(glm::vec3(model[2])) * halfSize.z;
            return box;
        }
    };

    // What a camera or one shadow map sees: the 6 planes of its clip volume, to skip the meshes that can't reach the
    // picture (Real-Time Rendering 4th ed., 19.4; the planes as in 22.14.1, the box test as in 22.10.1).
    class ViewFrustum
    {
    public:
        // worldToClip: world to clip space (-w..w), orthographic or perspective.
        explicit ViewFrustum(const glm::mat4& worldToClip)
        {
            const glm::mat4 rows = glm::transpose(worldToClip);
            for (int axis = 0; axis < 3; ++axis)
            {
                mPlanes[axis * 2] = rows[3] + rows[axis];     // -w <= axis
                mPlanes[axis * 2 + 1] = rows[3] - rows[axis]; // axis <= w
            }
        }

        // False only when the whole box is outside one of the planes, so nothing in it can be drawn. A box near an edge of
        // the volume may be kept although it is outside.
        bool Intersects(const WorldBox& box) const
        {
            for (const glm::vec4& plane : mPlanes)
            {
                const glm::vec3 normal(plane);
                if (glm::dot(normal, box.Center) + plane.w + glm::dot(glm::abs(normal), box.HalfSize) < 0.f)
                {
                    return false;
                }
            }
            return true;
        }

    private:
        glm::vec4 mPlanes[6] = {}; // xyz: normal towards the inside (not normalized), w: offset
    };
}
