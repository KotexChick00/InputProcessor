#include <Systems/Transform/TransformComponent.hpp>
#include <Scene/Node.hpp>
#include <glm/gtc/matrix_transform.hpp>

namespace CoreEngine
{
    static uint64_t NextWorldVersion()
    {
        static uint64_t sNextWorldVersion = 0;
        return ++sNextWorldVersion;
    }

    // Transforms the normals of a matrix without an inverse: the transpose of its adjugate always exists (Real-Time
    // Rendering, 4th ed., section 4.1.7). Its longest column is scaled to length 1, because the lit shaders take a
    // very short normal for a mesh without normals.
    static glm::mat3 FlatNormalMatrix(const glm::mat3& linear)
    {
        const glm::mat3 cofactor(
            glm::cross(linear[1], linear[2]), glm::cross(linear[2], linear[0]), glm::cross(linear[0], linear[1])
        );
        const float longest = std::max({glm::length(cofactor[0]), glm::length(cofactor[1]), glm::length(cofactor[2])});
        return longest > 0.f ? cofactor / longest : cofactor;
    }

    TransformComponent::TransformComponent()
        : mWorldVersion(NextWorldVersion())
    {
    }

    TransformComponent::TransformComponent(const glm::vec3& position, const glm::quat& rotation, const glm::vec3& scale)
        : mPosition(position)
        , mRotation(glm::normalize(rotation))
        , mScale(scale)
        , mDirty(true)
        , mWorldVersion(NextWorldVersion())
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
        if (glm::dot(localAxis, localAxis) <= 0.f)
        {
            return;
        }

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
        SetWorldRotation(glm::quat_cast(glm::mat3(right, realUp, back)));
    }

    void TransformComponent::LookAt(const glm::vec3& target, const glm::vec3& up)
    {
        SetForward(target - GetWorldPosition(), up);
    }

    void TransformComponent::SetScale(const glm::vec3& scale)
    {
        mScale = scale;
        MarkDirty();
    }

    glm::vec3 TransformComponent::GetWorldPosition() const
    {
        return glm::vec3(GetModelMatrix()[3]);
    }

    void TransformComponent::SetWorldPosition(const glm::vec3& position)
    {
        const TransformComponent* parent = GetParentTransform();
        if (parent != nullptr && !HasInverse(glm::mat3(parent->GetModelMatrix())))
        {
            return;
        }
        SetPosition(parent != nullptr ? glm::vec3(glm::inverse(parent->GetModelMatrix()) * glm::vec4(position, 1.f)) : position);
    }

    glm::quat TransformComponent::GetWorldRotation() const
    {
        const TransformComponent* parent = GetParentTransform();
        return parent != nullptr ? glm::normalize(parent->GetWorldRotation() * mRotation) : mRotation;
    }

    void TransformComponent::SetWorldRotation(const glm::quat& rotation)
    {
        const TransformComponent* parent = GetParentTransform();
        SetRotation(parent != nullptr ? glm::inverse(parent->GetWorldRotation()) * rotation : rotation);
    }

    void TransformComponent::SetWorldMatrix(const glm::mat4& world)
    {
        const TransformComponent* parent = GetParentTransform();
        if (parent != nullptr && !HasInverse(glm::mat3(parent->GetModelMatrix())))
        {
            return;
        }
        const glm::mat4 local = parent != nullptr ? glm::inverse(parent->GetModelMatrix()) * world : world;

        glm::vec3 axisX = glm::vec3(local[0]);
        glm::vec3 axisY = glm::vec3(local[1]);
        glm::vec3 axisZ = glm::vec3(local[2]);
        glm::vec3 scale(glm::length(axisX), glm::length(axisY), glm::length(axisZ));

        // A mirrored matrix (negative determinant) is kept as a negative X scale.
        if (glm::dot(glm::cross(axisX, axisY), axisZ) < 0.f)
        {
            scale.x = -scale.x;
        }

        mPosition = glm::vec3(local[3]);
        mScale = scale;
        if (scale.x != 0.f && scale.y != 0.f && scale.z != 0.f)
        {
            mRotation = glm::normalize(glm::quat_cast(glm::mat3(axisX / scale.x, axisY / scale.y, axisZ / scale.z)));
        }
        MarkDirty();
    }

    glm::vec3 TransformComponent::GetForward() const
    {
        return glm::normalize(GetWorldRotation() * glm::vec3(0.f, 0.f, -1.f));
    }

    glm::vec3 TransformComponent::GetRight() const
    {
        return glm::normalize(GetWorldRotation() * glm::vec3(1.f, 0.f, 0.f));
    }

    glm::vec3 TransformComponent::GetUp() const
    {
        return glm::normalize(GetWorldRotation() * glm::vec3(0.f, 1.f, 0.f));
    }

    const glm::mat4& TransformComponent::GetLocalMatrix() const
    {
        UpdateMatrices();
        return mLocalMatrix;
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

    bool TransformComponent::HasInverse(const glm::mat3& matrix)
    {
        // Compared with the product of the axis lengths, so a tiny scale still has an inverse. Under a turned child
        // of a flattened parent rounding leaves a determinant near 0, not exactly 0.
        const float box = glm::length(matrix[0]) * glm::length(matrix[1]) * glm::length(matrix[2]);
        return std::abs(glm::determinant(matrix)) > 1e-6f * box;
    }

    const TransformComponent* TransformComponent::GetParentTransform() const
    {
        const Node* node = Node::FromEntity(GetOwner());
        for (const Node* ancestor = node != nullptr ? node->GetParent() : nullptr; ancestor != nullptr; ancestor = ancestor->GetParent())
        {
            const TransformComponent* transform = ancestor->GetComponent<TransformComponent>();
            if (transform != nullptr && transform->IsEnabled())
            {
                return transform;
            }
        }
        return nullptr;
    }

    void TransformComponent::UpdateMatrices() const
    {
        const TransformComponent* parent = GetParentTransform();
        uint64_t parentVersion = 0;
        if (parent != nullptr)
        {
            parent->UpdateMatrices();
            parentVersion = parent->mWorldVersion;
        }

        if (!mDirty && parent == mParentSeen && parentVersion == mParentVersionSeen)
        {
            return;
        }

        if (mDirty)
        {
            mLocalMatrix = glm::translate(glm::mat4(1.f), mPosition) * glm::mat4_cast(mRotation) * glm::scale(glm::mat4(1.f), mScale);
            mDirty = false;
        }

        mModelMatrix = parent != nullptr ? parent->mModelMatrix * mLocalMatrix : mLocalMatrix;
        const glm::mat3 linear(mModelMatrix);
        mNormalMatrix = HasInverse(linear) ? glm::transpose(glm::inverse(linear)) : FlatNormalMatrix(linear);
        mParentSeen = parent;
        mParentVersionSeen = parentVersion;
        mWorldVersion = NextWorldVersion();
    }
}
