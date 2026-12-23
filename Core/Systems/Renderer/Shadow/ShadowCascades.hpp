#pragma once
#include <pch.h>
#include <Systems/Renderer/LightData.hpp>
#include <Systems/Renderer/Shadow/LightFrustum.hpp>
#include <glm/glm.hpp>
#include <array>

// Cascaded shadow maps of a directional light (Real-Time Rendering 4th ed., 7.4): the camera's view is cut along its
// depth into slices, each with a shadow map of its own that covers only that slice, so a shadow near the camera gets as
// many texels as one far away. The stable fit (a sphere around the slice, moved by whole texels) follows the approach of
// TheRealMJP/Shadows (MIT). View depths are meters in front of the camera.
namespace CoreEngine
{
    struct DepthRange
    {
        float Near = 0.f;
        float Far = 0.f;
    };

    struct BoundingSphere
    {
        glm::vec3 Center = glm::vec3(0.f); // World space
        float Radius = 0.f;
    };

    // The up vector of a light's view: one that isn't parallel to direction.
    inline glm::vec3 GetLightUp(const glm::vec3& direction)
    {
        return glm::abs(direction.y) > .99f ? glm::vec3(0.f, 0.f, 1.f) : glm::vec3(0.f, 1.f, 0.f);
    }

    // The view depths the cascades have to cover: from the nearest to the farthest of the receivers (the boxes of the
    // lit meshes), within [nearClip, farClip]. Both ends are rounded outwards to steps, so the slices and their spheres
    // keep their size while the camera moves a little. The whole [nearClip, farClip] without receivers, or when all of
    // them are outside it.
    DepthRange FitShadowDepthRange(
        const glm::mat4& view, const std::vector<WorldBox>& receivers, float nearClip, float farClip
    );

    // The far depth of each of the count slices of range: lambda blends the logarithmic partition (1: every slice is as
    // many times deeper than the one before) with the uniform one (0). The entries from count on are range.Far.
    std::array<float, MAX_SHADOW_CASCADES> ComputeCascadeSplits(const DepthRange& range, int count, float lambda);

    // The sphere around the part of the camera's view between the two depths, for a perspective or an orthographic
    // projection (symmetric). Its radius depends on the depths and the projection only, not on where the camera looks.
    BoundingSphere GetSliceSphere(const glm::mat4& view, const glm::mat4& projection, const DepthRange& slice);

    // World to the clip space of a directional light's shadow map (tileSize texels square) that covers the sphere. The
    // map moves by whole texels, so the shadow edges stay still. It reaches back to the casters between the sphere and
    // the light (direction: where the light travels, normalized).
    glm::mat4 FitDirectionalCascade(
        const BoundingSphere& sphere,
        const glm::vec3& direction,
        unsigned int tileSize,
        const std::vector<WorldBox>& casters
    );
}
