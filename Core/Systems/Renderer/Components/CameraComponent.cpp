#include <Systems/Renderer/Components/CameraComponent.hpp>
#include <glm/gtc/matrix_transform.hpp>

namespace CoreEngine
{
    CameraComponent::CameraComponent(const glm::vec3& position, const glm::vec3& target, const glm::vec3& up)
    {
        LookAt(position, target, up);
    }

    void CameraComponent::LookAt(const glm::vec3& position, const glm::vec3& target, const glm::vec3& up)
    {
        mPosition = position;
        SetDirection(target - position, up);
    }

    void CameraComponent::SetPosition(const glm::vec3& position)
    {
        mPosition = position;
        mViewDirty = true;
    }

    void CameraComponent::SetDirection(const glm::vec3& forward, const glm::vec3& up)
    {
        CORE_ASSERT(glm::dot(forward, forward) > 0.f && "The camera direction can't be zero!");
        mForward = glm::normalize(forward);
        mUp = glm::normalize(up);
        mViewDirty = true;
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

    const glm::mat4& CameraComponent::GetViewMatrix() const
    {
        if (mViewDirty)
        {
            mViewMatrix = glm::lookAt(mPosition, mPosition + mForward, mUp);
            mViewDirty = false;
        }
        return mViewMatrix;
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
