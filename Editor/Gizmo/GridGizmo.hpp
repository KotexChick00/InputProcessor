#pragma once
#include <ECS/ECS.hpp>
#include <Systems/Renderer/RendererPrimitives.hpp>
#include <glm/glm.hpp>

namespace CoreEngine
{
    class CameraComponent;
    struct MeshData;
}

namespace Editor
{
    // Ground grid on the y = 0 plane, around the camera: minor lines every 1 unit (hidden when the camera is high
    // above the ground), major lines every 10 units, the X axis in red and the Z axis in blue. The lines are thin
    // ribbons facing the camera, rebuilt in world space when the camera moves so they keep about the same width on
    // screen, and they fade into the clear color with the distance (opaque: drawn with the scene, depth tested).
    // An editor actor outside the scene tree, so it is never picked, saved or listed in the hierarchy.
    class GridGizmo
    {
    public:
        void Create(const CoreEngine::RendererConfiguration& rendererConfiguration);
        // Every frame. viewportSize in logical pixels.
        void Update(const CoreEngine::CameraComponent& camera, const glm::vec2& viewportSize);

        void SetVisible(bool visible);
        CORE_FORCE_INLINE bool IsVisible() const { return mVisible; }

    private:
        struct Level
        {
            float Spacing;    // Between two lines
            float Extent;     // Half size of the square drawn around the camera
            int SkipEvery;    // Lines on a multiple of this index are drawn by the coarser level (0: none)
            glm::vec4 Color;  // Alpha: strength of the line over the clear color
            float Visibility; // 0..1, multiplies the alpha
        };

        void AddLevel(CoreEngine::MeshData& mesh, const Level& level, const CoreEngine::CameraComponent& camera, float viewportHeight) const;
        // One line segment from a to b, split in pieces so the distance fade and the width follow the camera.
        void AddLine(CoreEngine::MeshData& mesh, const glm::vec3& a, const glm::vec3& b, const Level& level, const glm::vec4& color, const CoreEngine::CameraComponent& camera, float viewportHeight) const;
        void AddRibbon(CoreEngine::MeshData& mesh, glm::vec3 a, glm::vec3 b, const Level& level, const glm::vec4& color, const CoreEngine::CameraComponent& camera, float viewportHeight) const;
        glm::vec4 GetFadedColor(const glm::vec3& point, const Level& level, const glm::vec4& color) const;

    private:
        CoreEngine::ECS::Actor mActor;
        glm::vec3 mClearColor = glm::vec3(0.0f);
        bool mVisible = true;

        // Camera seen by the last rebuild: the mesh is rebuilt only when it changes.
        glm::vec3 mLastPosition = glm::vec3(0.0f);
        glm::vec3 mLastForward = glm::vec3(0.0f);
        glm::vec2 mLastViewportSize = glm::vec2(0.0f);
        float mLastLens = 0.0f;
        bool mDirty = true;
        glm::vec2 mCenter = glm::vec2(0.0f); // Camera position on the ground during a rebuild
    };
}
