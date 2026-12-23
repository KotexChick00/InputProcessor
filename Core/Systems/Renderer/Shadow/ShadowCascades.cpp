#include <Systems/Renderer/Shadow/ShadowCascades.hpp>
#include <glm/gtc/matrix_transform.hpp>

namespace CoreEngine
{
    // Ratio between the steps the ends of the depth range are rounded to.
    static constexpr float DEPTH_STEP = 1.25f;

    static float RoundToDepthStep(float depth, bool up)
    {
        if (depth <= 0.f)
        {
            return depth; // At or behind an orthographic camera: no logarithm
        }
        const float steps = std::log(depth) / std::log(DEPTH_STEP);
        return std::pow(DEPTH_STEP, up ? std::ceil(steps) : std::floor(steps));
    }

    DepthRange FitShadowDepthRange(
        const glm::mat4& view, const std::vector<WorldBox>& receivers, float nearClip, float farClip
    )
    {
        float nearest = std::numeric_limits<float>::max();
        float farthest = std::numeric_limits<float>::lowest();
        // The depth of a world position: minus its z in the camera's view
        const glm::vec4 row = -glm::vec4(view[0][2], view[1][2], view[2][2], view[3][2]);
        for (const WorldBox& box : receivers)
        {
            const float depth = glm::dot(glm::vec3(row), box.Center) + row.w;
            const float reach = glm::dot(glm::abs(glm::vec3(row)), box.HalfSize);
            nearest = std::min(nearest, depth - reach);
            farthest = std::max(farthest, depth + reach);
        }
        if (farthest <= nearClip || nearest >= farClip)
        {
            return {nearClip, farClip};
        }
        return {
            std::max(nearClip, RoundToDepthStep(nearest, false)), std::min(farClip, RoundToDepthStep(farthest, true))};
    }

    std::array<float, MAX_SHADOW_CASCADES> ComputeCascadeSplits(const DepthRange& range, int count, float lambda)
    {
        std::array<float, MAX_SHADOW_CASCADES> splits{};
        splits.fill(range.Far);

        count = std::clamp(count, 1, MAX_SHADOW_CASCADES);
        for (int index = 0; index + 1 < count; ++index)
        {
            const float part = static_cast<float>(index + 1) / static_cast<float>(count);
            float split = range.Near + (range.Far - range.Near) * part;
            if (range.Near > 0.f)
            {
                split = glm::mix(split, range.Near * std::pow(range.Far / range.Near, part), lambda);
            }
            splits[index] = split;
        }
        return splits;
    }

    BoundingSphere GetSliceSphere(const glm::mat4& view, const glm::mat4& projection, const DepthRange& slice)
    {
        // Half the diagonal of the view's cross section at a depth: it grows with the depth for a perspective
        // projection and stays the same for an orthographic one
        const bool isPerspective = projection[3][3] == 0.f;
        const float halfDiagonal = glm::length(glm::vec2(1.f / projection[0][0], 1.f / projection[1][1]));
        const float nearRadius = isPerspective ? halfDiagonal * slice.Near : halfDiagonal;
        const float farRadius = isPerspective ? halfDiagonal * slice.Far : halfDiagonal;

        // The smallest sphere around both ends has its center on the view axis, as far from a near corner as from a far one
        const float length = slice.Far - slice.Near;
        float depth = slice.Far;
        if (length > 0.f)
        {
            depth = (slice.Near + slice.Far) * .5f + (farRadius * farRadius - nearRadius * nearRadius) / (2.f * length);
            depth = std::clamp(depth, slice.Near, slice.Far);
        }

        BoundingSphere sphere;
        sphere.Center = glm::vec3(glm::inverse(view) * glm::vec4(0.f, 0.f, -depth, 1.f));
        sphere.Radius = std::max(std::hypot(depth - slice.Near, nearRadius), std::hypot(slice.Far - depth, farRadius));
        return sphere;
    }

    glm::mat4 FitDirectionalCascade(
        const BoundingSphere& sphere,
        const glm::vec3& direction,
        unsigned int tileSize,
        const std::vector<WorldBox>& casters
    )
    {
        const glm::mat4 rotation = glm::lookAt(glm::vec3(0.f), direction, GetLightUp(direction));
        const float texels = static_cast<float>(std::max(tileSize, 4u));
        // A texel of margin on each side, for the snapping
        const float halfSize = sphere.Radius * texels / (texels - 2.f);
        const float texelSize = 2.f * halfSize / texels;

        glm::vec3 center = glm::vec3(rotation * glm::vec4(sphere.Center, 1.f));
        center.x = std::floor(center.x / texelSize) * texelSize;
        center.y = std::floor(center.y / texelSize) * texelSize;

        // In the light's view +z points back to the light: the near plane goes to the farthest caster over the map
        float nearest = center.z + sphere.Radius;
        for (const WorldBox& caster : casters)
        {
            const WorldBox box = WorldBox::FromMesh(rotation, caster.Center, caster.HalfSize);
            if (std::abs(box.Center.x - center.x) <= halfSize + box.HalfSize.x &&
                std::abs(box.Center.y - center.y) <= halfSize + box.HalfSize.y)
            {
                nearest = std::max(nearest, box.Center.z + box.HalfSize.z);
            }
        }

        const float farthest = center.z - sphere.Radius;
        return glm::ortho(
                   center.x - halfSize,
                   center.x + halfSize,
                   center.y - halfSize,
                   center.y + halfSize,
                   -nearest,
                   -farthest
               ) *
            rotation;
    }
}
