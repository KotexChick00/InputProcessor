#include <Systems/Transform/TransformComponent.hpp>
#include <glm/gtc/matrix_transform.hpp>

namespace CoreEngine
{
    TransformComponent::TransformComponent(const glm::vec3& position, const glm::quat& rotation, const glm::vec3& scale)
        : mPosition(position)
        , mRotation(glm::normalize(rotation))
        , mScale(scale)
        , mDirty(true)
    {
    }

    void TransformComponent::SetPosition(const glm::vec3& position)
    {
        mPosition = position;
        MarkDirty();
    }

    void TransformComponent::Translate(const glm::vec3& offset)
    {
        mPosition += offset;
        MarkDirty();
    }

    void TransformComponent::SetRotation(const glm::quat& rotation)
    {
        mRotation = glm::normalize(rotation);
        MarkDirty();
    }

    void TransformComponent::SetRotationEuler(const glm::vec3& eulerRadians)
    {
        SetRotation(glm::quat(eulerRadians));
    }

    glm::vec3 TransformComponent::GetRotationEuler() const
    {
        return glm::eulerAngles(mRotation);
    }

    void TransformComponent::Rotate(float angleRadians, const glm::vec3& localAxis)
    {
        // Normalized again so the error of many small rotations doesn't build up.
        SetRotation(mRotation * glm::angleAxis(angleRadians, glm::normalize(localAxis)));
    }

    void TransformComponent::SetForward(const glm::vec3& forward, const glm::vec3& up)
    {
        if (glm::dot(forward, forward) <= 0.f)
        {
            return;
        }

        const glm::vec3 back = -glm::normalize(forward);
        // An up parallel to the forward gives no right axis: use another one.
        glm::vec3 right = glm::cross(up, back);
        if (glm::dot(right, right) < 1e-8f)
        {
            right = glm::cross(glm::abs(back.y) < 0.99f ? glm::vec3(0.f, 1.f, 0.f) : glm::vec3(1.f, 0.f, 0.f), back);
        }
        right = glm::normalize(right);
        const glm::vec3 realUp = glm::cross(back, right);

        // The columns are where the local X, Y and Z axes end up.
        SetRotation(glm::quat_cast(glm::mat3(right, realUp, back)));
    }

    void TransformComponent::LookAt(const glm::vec3& target, const glm::vec3& up)
    {
        SetForward(target - mPosition, up);
    }

    void TransformComponent::SetScale(const glm::vec3& scale)
    {
        mScale = scale;
        MarkDirty();
    }

    glm::vec3 TransformComponent::GetForward() const
    {
        return glm::normalize(mRotation * glm::vec3(0.f, 0.f, -1.f));
    }

    glm::vec3 TransformComponent::GetRight() const
    {
        return glm::normalize(mRotation * glm::vec3(1.f, 0.f, 0.f));
    }

    glm::vec3 TransformComponent::GetUp() const
    {
        return glm::normalize(mRotation * glm::vec3(0.f, 1.f, 0.f));
    }

    const glm::mat4& TransformComponent::GetModelMatrix() const
    {
        UpdateMatrices();
        return mModelMatrix;
    }

    const glm::mat3& TransformComponent::GetNormalMatrix() const
    {
        UpdateMatrices();
        return mNormalMatrix;
    }

    void TransformComponent::UpdateMatrices() const
    {
        if (!mDirty)
        {
            return;
        }

        mModelMatrix = glm::translate(glm::mat4(1.f), mPosition) * glm::mat4_cast(mRotation) * glm::scale(glm::mat4(1.f), mScale);
        mNormalMatrix = glm::transpose(glm::inverse(glm::mat3(mModelMatrix)));
        mDirty = false;
    }
}
