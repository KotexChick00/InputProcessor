#pragma once
#include <pch.h>
#include <ECS/IComponent.hpp>
#include <glm/glm.hpp>

namespace CoreEngine
{
    class TransformComponent;

    enum class CameraProjection
    {
        Perspective,
        Orthographic
    };

    // Projection of the camera of an entity. Where it looks from is the entity's TransformComponent: its
    // world position, and its world forward (-Z) / up as the view direction (it follows its parent nodes) (move and turn the camera with
    // TransformComponent::SetPosition / LookAt). Without a TransformComponent the camera sits at the origin
    // looking down -Z.
    // The renderer draws with the CameraManager's main camera; when IsAspectRatioFromViewport() it sets the
    // aspect ratio from the renderer's viewport before every frame.
    class CORE_API CameraComponent : public ECS::IComponent
    {
    public:
        CameraComponent() = default;

        // --- View (from the TransformComponent) ---
        glm::vec3 GetPosition() const;
        glm::vec3 GetForward() const;
        glm::vec3 GetUp() const;
        // Null when the entity has none (or it is disabled).
        const TransformComponent* GetTransform() const;

        // --- Projection ---
        // nearClip and farClip are in meters, as height: the visible height, whose width is height * aspect ratio.
        void SetPerspective(float fovYRadians, float nearClip, float farClip);
        void SetOrthographic(float height, float nearClip, float farClip);
        // Ignored when width or height is 0 (minimized window).
        void SetViewportSize(uint32_t width, uint32_t height);
        void SetAspectRatio(float aspectRatio);

        // True (default): the renderer keeps the aspect ratio in sync with its viewport.
        CORE_FORCE_INLINE void SetAspectRatioFromViewport(bool fromViewport) { mAspectRatioFromViewport = fromViewport; }
        CORE_FORCE_INLINE bool IsAspectRatioFromViewport() const { return mAspectRatioFromViewport; }

        CORE_FORCE_INLINE CameraProjection GetProjection() const { return mProjection; }
        CORE_FORCE_INLINE float GetFovY() const { return mFovY; }
        CORE_FORCE_INLINE float GetOrthographicHeight() const { return mOrthographicHeight; }
        CORE_FORCE_INLINE float GetNearClip() const { return mNearClip; }
        CORE_FORCE_INLINE float GetFarClip() const { return mFarClip; }
        CORE_FORCE_INLINE float GetAspectRatio() const { return mAspectRatio; }

        // --- Exposure ---
        // In EV (stops): +1 doubles the light the camera takes in, -1 halves it, 0 (default) shows it as it is. Only the
        // lit meshes follow it, not the skybox nor the meshes drawn with their vertex colors.
        CORE_FORCE_INLINE void SetExposure(float exposure) { mExposure = exposure; }
        CORE_FORCE_INLINE float GetExposure() const { return mExposure; }

        // --- Matrices ---
        // From the TransformComponent's position and orientation (its scale is ignored), computed on each call.
        glm::mat4 GetViewMatrix() const;
        // Computed lazily; the reference stays valid until the projection changes.
        const glm::mat4& GetProjectionMatrix() const;

    private:
        CameraProjection mProjection = CameraProjection::Perspective;
        float mFovY = glm::radians(45.f);
        float mOrthographicHeight = 2.f;
        float mNearClip = 0.1f;
        float mFarClip = 100.f;
        float mAspectRatio = 1.f;
        bool mAspectRatioFromViewport = true;
        float mExposure = 0.f;

        mutable glm::mat4 mProjectionMatrix = glm::mat4(1.f);
        mutable bool mProjectionDirty = true;
    };
}
