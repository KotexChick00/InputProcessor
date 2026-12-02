#include <Systems/Renderer/Components/CameraComponent.hpp>
#include <Systems/Transform/TransformComponent.hpp>
#include <ECS/ComponentManager.hpp>
#include <glm/gtc/matrix_transform.hpp>

namespace CoreEngine
{
    const TransformComponent* CameraComponent::GetTransform() const
    {
        const TransformComponent* transform = ECS::ComponentManager::GetInstance().GetComponentByEntityID<TransformComponent>(GetOwner());
        return transform != nullptr && transform->IsEnabled() ? transform : nullptr;
    }

    glm::vec3 CameraComponent::GetPosition() const
    {
        const TransformComponent* transform = GetTransform();
        return transform != nullptr ? transform->GetWorldPosition() : glm::vec3(0.f);
    }

    glm::vec3 CameraComponent::GetForward() const
    {
        const TransformComponent* transform = GetTransform();
        return transform != nullptr ? transform->GetForward() : glm::vec3(0.f, 0.f, -1.f);
    }

    glm::vec3 CameraComponent::GetUp() const
    {
        const TransformComponent* transform = GetTransform();
        return transform != nullptr ? transform->GetUp() : glm::vec3(0.f, 1.f, 0.f);
    }

    void CameraComponent::SetPerspective(float fovYRadians, float nearClip, float farClip)
    {
        mProjection = CameraProjection::Perspective;
        mFovY = fovYRadians;
        mNearClip = nearClip;
        mFarClip = farClip;
        mProjectionDirty = true;
    }

    void CameraComponent::SetOrthographic(float height, float nearClip, float farClip)
    {
        mProjection = CameraProjection::Orthographic;
        mOrthographicHeight = height;
        mNearClip = nearClip;
        mFarClip = farClip;
        mProjectionDirty = true;
    }

    void CameraComponent::SetViewportSize(uint32_t width, uint32_t height)
    {
        if (width == 0 || height == 0)
        {
            return;
        }

        SetAspectRatio(static_cast<float>(width) / static_cast<float>(height));
    }

    void CameraComponent::SetAspectRatio(float aspectRatio)
    {
        if (aspectRatio <= 0.f || aspectRatio == mAspectRatio)
        {
            return;
        }

        mAspectRatio = aspectRatio;
        mProjectionDirty = true;
    }

    glm::mat4 CameraComponent::GetViewMatrix() const
    {
        const TransformComponent* transform = GetTransform();
        if (transform == nullptr)
        {
            return glm::mat4(1.f); // At the origin looking down -Z
        }

        const glm::vec3 position = transform->GetWorldPosition();
        return glm::lookAt(position, position + transform->GetForward(), transform->GetUp());
    }

    const glm::mat4& CameraComponent::GetProjectionMatrix() const
    {
        if (mProjectionDirty)
        {
            if (mProjection == CameraProjection::Perspective)
            {
                mProjectionMatrix = glm::perspective(mFovY, mAspectRatio, mNearClip, mFarClip);
            }
            else
            {
                const float halfHeight = mOrthographicHeight * 0.5f;
                const float halfWidth = halfHeight * mAspectRatio;
                mProjectionMatrix = glm::ortho(-halfWidth, halfWidth, -halfHeight, halfHeight, mNearClip, mFarClip);
            }
            mProjectionDirty = false;
        }
        return mProjectionMatrix;
    }
}
