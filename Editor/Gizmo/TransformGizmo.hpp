#pragma once
#include <ECS/ECS.hpp>
#include <Scene/Node.hpp>
#include <Systems/Renderer/RendererPrimitives.hpp>
#include <Systems/Renderer/Components/MeshData.hpp>
#include <glm/glm.hpp>
#include <glm/gtc/quaternion.hpp>
#include <array>

namespace CoreEngine
{
    class CameraComponent;
}

namespace Editor
{
    enum class GizmoMode
    {
        Translate,
        Rotate,
        Scale
    };

    // Move / rotate / scale handles of the selected node, drawn in the viewport on top of the scene:
    //   Translate  3 arrows (world X red, Y green, Z blue): drag along the axis.
    //   Scale      3 arrows with square tips along the node's own axes, and a center cube for a uniform scale.
    //   Rotate     3 rings around the world axes: drag along the ring.
    // Hold Ctrl while dragging to snap (0.25 units, 0.1 scale steps, 15 degrees).
    // The handles are editor actors (MeshComponent drawn with its vertex colors, MeshConfigComponent without depth
    // test so they stay visible), outside the scene tree. Their size stays the same on screen.
    class TransformGizmo
    {
    public:
        // Creates the handle actors (hidden). rendererConfiguration is the base of their render states.
        void Create(const CoreEngine::RendererConfiguration& rendererConfiguration);

        void SetMode(GizmoMode mode);
        CORE_FORCE_INLINE GizmoMode GetMode() const { return mMode; }
        CORE_FORCE_INLINE bool IsDragging() const { return mDragHandle != Handle::None; }

        // Every frame: places the handles on node (hidden when null or without a TransformComponent) and highlights
        // the handle under the mouse (or the one being dragged). mouse / viewportSize in logical pixels.
        void Update(CoreEngine::Node* node, const CoreEngine::CameraComponent& camera, const glm::vec2& mouse, const glm::vec2& viewportSize);
        // Starts dragging the handle under the mouse (as found by the last Update). False when there is none.
        bool BeginDrag(const glm::vec2& mouse);
        // Moves the node for the current mouse position.
        void Drag(const glm::vec2& mouse, bool snap);
        void EndDrag();

        // World size of the handles at point so they keep the same size on screen.
        static float GetScreenScale(const CoreEngine::CameraComponent& camera, const glm::vec3& point);

    private:
        enum class Handle
        {
            None,
            X,
            Y,
            Z,
            Uniform
        };

        struct HandleActor
        {
            CoreEngine::ECS::Actor Actor;
            CoreEngine::ColorRGBA Color;
            bool Highlighted = false;
        };

        CoreEngine::ECS::Actor CreateActor(CoreEngine::MeshData mesh) const;
        void ShowActor(HandleActor& handle, bool visible, const glm::vec3& position, const glm::quat& rotation, float scale);
        void Highlight(HandleActor& handle, bool highlighted);
        void HideAll();
        Handle HitTest(const glm::vec2& mouse) const;
        // Parameter along the drag axis of the point closest to the mouse ray.
        bool GetAxisParameter(const glm::vec2& mouse, float& parameter) const;
        // Direction from the gizmo center to where the mouse ray meets the rotation plane.
        bool GetPlaneVector(const glm::vec2& mouse, glm::vec3& vector) const;
        static int ToAxisIndex(Handle handle) { return static_cast<int>(handle) - static_cast<int>(Handle::X); }

    private:
        CoreEngine::RendererConfiguration mRendererConfiguration;
        GizmoMode mMode = GizmoMode::Translate;
        std::array<HandleActor, 3> mArrows;
        std::array<HandleActor, 3> mScaleArrows;
        std::array<HandleActor, 3> mRings;
        HandleActor mCenter;

        // Last Update
        CoreEngine::Node* mNode = nullptr;
        const CoreEngine::CameraComponent* mCamera = nullptr;
        glm::vec2 mViewportSize = glm::vec2(0.0f);
        glm::vec3 mOrigin = glm::vec3(0.0f);
        float mSize = 1.0f;
        std::array<glm::vec3, 3> mAxes{}; // World directions of the handles of the current mode
        Handle mHovered = Handle::None;

        // Drag
        Handle mDragHandle = Handle::None;
        CoreEngine::Node* mDragNode = nullptr;
        glm::vec2 mStartMouse = glm::vec2(0.0f);
        glm::vec3 mStartPosition = glm::vec3(0.0f); // World
        glm::quat mStartRotation = glm::quat(1.0f, 0.0f, 0.0f, 0.0f); // World
        glm::vec3 mStartScale = glm::vec3(1.0f); // Local
        float mStartParameter = 0.0f;
        glm::vec3 mStartVector = glm::vec3(0.0f);
    };
}
