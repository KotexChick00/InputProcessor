#include <Editor/Gizmo/GridGizmo.hpp>
#include <Systems/Renderer/Components/CameraComponent.hpp>
#include <Systems/Renderer/Components/MeshComponent.hpp>
#include <Systems/Renderer/Components/MeshConfigComponent.hpp>
#include <Systems/Transform/TransformComponent.hpp>
#include <algorithm>
#include <cmath>

namespace Editor
{
    using CoreEngine::CameraComponent;
    using CoreEngine::ColorRGBA;
    using CoreEngine::MeshComponent;
    using CoreEngine::MeshData;

    namespace
    {
        const glm::vec4 MinorColor(0.55f, 0.57f, 0.6f, 0.35f);
        const glm::vec4 MajorColor(0.6f, 0.62f, 0.66f, 0.7f);
        const glm::vec4 AxisXColor(0.85f, 0.25f, 0.25f, 0.9f);
        const glm::vec4 AxisZColor(0.25f, 0.45f, 0.9f, 0.9f);
        constexpr float MinorHalfWidthPixels = 0.5f;
        constexpr float MajorHalfWidthPixels = 0.7f;
        constexpr float AxisHalfWidthPixels = 0.9f;
        constexpr int PiecesPerLine = 16;     // Pieces of a line, for the distance fade and the width
        constexpr float FadeStart = 0.3f;     // Fraction of the extent where the fade begins
        constexpr float MinAlpha = 0.004f;    // A piece fainter than this at both ends is skipped

        bool IsOrthographic(const CameraComponent& camera)
        {
            return camera.GetProjection() == CoreEngine::CameraProjection::Orthographic;
        }

        // How far the camera is from the ground, for the level of detail.
        float GetViewHeight(const CameraComponent& camera)
        {
            return IsOrthographic(camera) ? camera.GetOrthographicHeight() : std::abs(camera.GetPosition().y);
        }
    }

    void GridGizmo::Create(const CoreEngine::RendererConfiguration& rendererConfiguration)
    {
        const ColorRGBA& clear = rendererConfiguration.ClearBufferColor;
        mClearColor = glm::vec3(clear.Red, clear.Green, clear.Blue);

        mActor = CoreEngine::ECS::CreateActor();
        mActor.AddComponent<CoreEngine::TransformComponent>(); // The mesh is built in world space
        mActor.AddComponent<MeshComponent>()->SetEnabled(false);

        // Opaque with depth test and write: the scene hides the grid and the grid hides what is below the ground.
        // The transform handles (blended, no depth test) stay on top.
        CoreEngine::MeshConfigComponent* config = mActor.AddComponent<CoreEngine::MeshConfigComponent>(rendererConfiguration);
        config->DepthOptions.Enabled = true;
        config->DepthOptions.PassFunc = CoreEngine::DepthPassFunc::LessEqual;
        config->DepthOptions.Operation = CoreEngine::DepthOperation::ReadAndWrite;
        config->CullFaceOptions.Enabled = false;
        config->BlendOptions.Enabled = false;
    }

    void GridGizmo::SetVisible(bool visible)
    {
        mVisible = visible;
        mDirty = true;
    }

    void GridGizmo::Update(const CameraComponent& camera, const glm::vec2& viewportSize)
    {
        MeshComponent* mesh = mActor.GetComponent<MeshComponent>();
        if (mesh == nullptr)
        {
            return;
        }
        if (!mVisible || viewportSize.y <= 0.0f)
        {
            mesh->SetEnabled(false);
            return;
        }

        const glm::vec3 position = camera.GetPosition();
        const glm::vec3 forward = camera.GetForward();
        const float lens = IsOrthographic(camera) ? -camera.GetOrthographicHeight() : camera.GetFovY();
        if (!mDirty && position == mLastPosition && forward == mLastForward && viewportSize == mLastViewportSize && lens == mLastLens)
        {
            return;
        }
        mDirty = false;
        mLastPosition = position;
        mLastForward = forward;
        mLastViewportSize = viewportSize;
        mLastLens = lens;
        mCenter = glm::vec2(position.x, position.z);

        // Minor lines fade out as the camera rises; the major ones then reach farther.
        const float height = GetViewHeight(camera);
        const Level minor = {1.0f, 50.0f, 10, MinorColor, 1.0f - glm::smoothstep(15.0f, 50.0f, height)};
        const Level major = {10.0f, std::clamp(height * 4.0f, 200.0f, 1000.0f), 0, MajorColor, 1.0f};

        MeshData data;
        if (minor.Visibility > 0.0f)
        {
            AddLevel(data, minor, camera, viewportSize.y);
        }
        AddLevel(data, major, camera, viewportSize.y);

        const bool empty = data.Indices.empty();
        mesh->SetEnabled(!empty);
        if (!empty)
        {
            mesh->SetMeshData(std::move(data));
        }
    }

    void GridGizmo::AddLevel(MeshData& mesh, const Level& level, const CameraComponent& camera, float viewportHeight) const
    {
        const int firstX = static_cast<int>(std::floor((mCenter.x - level.Extent) / level.Spacing));
        const int lastX = static_cast<int>(std::ceil((mCenter.x + level.Extent) / level.Spacing));
        const int firstZ = static_cast<int>(std::floor((mCenter.y - level.Extent) / level.Spacing));
        const int lastZ = static_cast<int>(std::ceil((mCenter.y + level.Extent) / level.Spacing));
        const float minX = firstX * level.Spacing;
        const float maxX = lastX * level.Spacing;
        const float minZ = firstZ * level.Spacing;
        const float maxZ = lastZ * level.Spacing;
        const bool drawsAxes = level.SkipEvery == 0;

        // Lines along Z (constant x); x = 0 is the Z axis.
        for (int index = firstX; index <= lastX; ++index)
        {
            if (level.SkipEvery != 0 && index % level.SkipEvery == 0)
            {
                continue;
            }
            const float x = index * level.Spacing;
            const glm::vec4& color = drawsAxes && index == 0 ? AxisZColor : level.Color;
            AddLine(mesh, glm::vec3(x, 0.0f, minZ), glm::vec3(x, 0.0f, maxZ), level, color, camera, viewportHeight);
        }

        // Lines along X (constant z); z = 0 is the X axis.
        for (int index = firstZ; index <= lastZ; ++index)
        {
            if (level.SkipEvery != 0 && index % level.SkipEvery == 0)
            {
                continue;
            }
            const float z = index * level.Spacing;
            const glm::vec4& color = drawsAxes && index == 0 ? AxisXColor : level.Color;
            AddLine(mesh, glm::vec3(minX, 0.0f, z), glm::vec3(maxX, 0.0f, z), level, color, camera, viewportHeight);
        }
    }

    void GridGizmo::AddLine(MeshData& mesh, const glm::vec3& a, const glm::vec3& b, const Level& level, const glm::vec4& color, const CameraComponent& camera, float viewportHeight) const
    {
        for (int piece = 0; piece < PiecesPerLine; ++piece)
        {
            const glm::vec3 start = glm::mix(a, b, static_cast<float>(piece) / PiecesPerLine);
            const glm::vec3 end = glm::mix(a, b, static_cast<float>(piece + 1) / PiecesPerLine);
            AddRibbon(mesh, start, end, level, color, camera, viewportHeight);
        }
    }

    // A flat quad from a to b facing the camera, as wide on screen as the line's level asks.
    void GridGizmo::AddRibbon(MeshData& mesh, glm::vec3 a, glm::vec3 b, const Level& level, const glm::vec4& color, const CameraComponent& camera, float viewportHeight) const
    {
        const glm::vec3 eye = camera.GetPosition();
        const glm::vec3 forward = camera.GetForward();
        const bool orthographic = IsOrthographic(camera);

        // Perspective: keep the part in front of the camera (the width grows with the depth).
        float depthA = glm::dot(a - eye, forward);
        float depthB = glm::dot(b - eye, forward);
        if (!orthographic)
        {
            const float minDepth = std::max(camera.GetNearClip(), 0.001f) * 2.0f;
            if (depthA < minDepth && depthB < minDepth)
            {
                return;
            }
            if (depthA < minDepth)
            {
                a = glm::mix(a, b, (minDepth - depthA) / (depthB - depthA));
                depthA = minDepth;
            }
            else if (depthB < minDepth)
            {
                b = glm::mix(a, b, (depthA - minDepth) / (depthA - depthB));
                depthB = minDepth;
            }
        }

        const glm::vec4 colorA = GetFadedColor(a, level, color);
        const glm::vec4 colorB = GetFadedColor(b, level, color);
        if (colorA.a < MinAlpha && colorB.a < MinAlpha)
        {
            return;
        }

        // Across the line, perpendicular to the plane holding the line and the eye (the view direction in orthographic).
        const glm::vec3 side = glm::cross(b - a, orthographic ? forward : a - eye);
        if (glm::dot(side, side) <= 1e-12f)
        {
            return;
        }
        const glm::vec3 across = glm::normalize(side);

        const float halfWidthPixels = color == AxisXColor || color == AxisZColor ? AxisHalfWidthPixels : (level.SkipEvery == 0 ? MajorHalfWidthPixels : MinorHalfWidthPixels);
        const float perPixel = orthographic ? camera.GetOrthographicHeight() / viewportHeight : 2.0f * std::tan(camera.GetFovY() * 0.5f) / viewportHeight;
        const float halfWidthA = halfWidthPixels * perPixel * (orthographic ? 1.0f : depthA);
        const float halfWidthB = halfWidthPixels * perPixel * (orthographic ? 1.0f : depthB);

        const unsigned int first = static_cast<unsigned int>(mesh.Positions.size());
        mesh.Positions.insert(mesh.Positions.end(), {a - across * halfWidthA, a + across * halfWidthA, b - across * halfWidthB, b + across * halfWidthB});
        const ColorRGBA vertexA(colorA.r, colorA.g, colorA.b);
        const ColorRGBA vertexB(colorB.r, colorB.g, colorB.b);
        mesh.Colors.insert(mesh.Colors.end(), {vertexA, vertexA, vertexB, vertexB});
        mesh.Indices.insert(mesh.Indices.end(), {first, first + 1, first + 3, first, first + 3, first + 2});
    }

    // The line's color mixed into the clear color: fully the line near the camera, the background at the extent.
    // Alpha: how much of the line is left.
    glm::vec4 GridGizmo::GetFadedColor(const glm::vec3& point, const Level& level, const glm::vec4& color) const
    {
        const float distance = glm::length(glm::vec2(point.x, point.z) - mCenter);
        const float fade = 1.0f - glm::smoothstep(level.Extent * FadeStart, level.Extent, distance);
        const float alpha = color.a * level.Visibility * fade;
        return glm::vec4(glm::mix(mClearColor, glm::vec3(color), alpha), alpha);
    }
}
