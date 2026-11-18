#pragma once
#include <pch.h>
#include <ECS/IComponent.hpp>
#include <glm/glm.hpp>

namespace CoreEngine
{
    enum class CameraProjection
    {
        Perspective,
        Orthographic
    };

    // Camera of an entity: where it looks from (position, forward, up) and how it projects.
    // The View and Projection matrices are computed lazily from these values.
    // The renderer draws with the CameraManager's main camera; when IsAspectRatioFromViewport() it sets the
    // aspect ratio from the renderer's viewport before every frame.
    class CORE_API CameraComponent : public ECS::IComponent
    {
    public:
        CameraComponent() = default;
        CameraComponent(const glm::vec3& position, const glm::vec3& target, const glm::vec3& up = glm::vec3(0.f, 1.f, 0.f));

        // --- View ---
        // Looks from position at target. up doesn't have to be orthogonal to the view direction,
        // but must not be parallel to it.
        void LookAt(const glm::vec3& position, const glm::vec3& target, const glm::vec3& up = glm::vec3(0.f, 1.f, 0.f));
        void SetPosition(const glm::vec3& position);
        // forward must not be zero (it is normalized).
        void SetDirection(const glm::vec3& forward, const glm::vec3& up = glm::vec3(0.f, 1.f, 0.f));

        CORE_FORCE_INLINE const glm::vec3& GetPosition() const { return mPosition; }
        CORE_FORCE_INLINE const glm::vec3& GetForward() const { return mForward; }
        CORE_FORCE_INLINE const glm::vec3& GetUp() const { return mUp; }

        // --- Projection ---
        void SetPerspective(float fovYRadians, float nearClip, float farClip);
        // height is the visible height in world units; the width is height * aspect ratio.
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

        // --- Matrices --- (the references stay valid until the camera changes)
        const glm::mat4& GetViewMatrix() const;
        const glm::mat4& GetProjectionMatrix() const;

    private:
        glm::vec3 mPosition = glm::vec3(0.f, 0.f, 3.f);
        glm::vec3 mForward = glm::vec3(0.f, 0.f, -1.f);
        glm::vec3 mUp = glm::vec3(0.f, 1.f, 0.f);

        CameraProjection mProjection = CameraProjection::Perspective;
        float mFovY = glm::radians(45.f);
        float mOrthographicHeight = 2.f;
        float mNearClip = 0.1f;
        float mFarClip = 100.f;
        float mAspectRatio = 1.f;
        bool mAspectRatioFromViewport = true;

        mutable glm::mat4 mViewMatrix = glm::mat4(1.f);
        mutable glm::mat4 mProjectionMatrix = glm::mat4(1.f);
        mutable bool mViewDirty = true;
        mutable bool mProjectionDirty = true;
    };
}
