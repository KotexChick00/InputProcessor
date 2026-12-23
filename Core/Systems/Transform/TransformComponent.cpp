#include <Systems/Transform/TransformComponent.hpp>
#include <Scene/Node.hpp>
#include <glm/gtc/constants.hpp>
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

    // Whether two unit quaternions are one rotation, up to their last digits. A quaternion and its negative are.
    static bool IsSameRotation(const glm::quat& a, const glm::quat& b)
    {
        constexpr float TOLERANCE = 1e-6f;
        const float sign = glm::dot(a, b) < 0.f ? -1.f : 1.f;
        return std::abs(a.x - sign * b.x) < TOLERANCE && std::abs(a.y - sign * b.y) < TOLERANCE &&
            std::abs(a.z - sign * b.z) < TOLERANCE && std::abs(a.w - sign * b.w) < TOLERANCE;
    }

    // angles with whole turns added to each, to come as near to reference as they can (radians).
    static glm::vec3 NearestTurns(const glm::vec3& angles, const glm::vec3& reference)
    {
        return angles + glm::two_pi<float>() * glm::round((reference - angles) / glm::two_pi<float>());
    }

    // The angles of a rotation with a yaw of 90 or -90 degrees that are nearest to reference. There x and z turn around
    // one axis: the rotation only says x - z (at 90) or x + z (at -90). z stays and x takes the whole change.
    static glm::vec3 LockedEuler(const glm::mat3& rotation, float cosYaw, const glm::vec3& reference)
    {
        const float yaw = std::atan2(-rotation[0][2], cosYaw);
        const float side = yaw > 0.f ? 1.f : -1.f;
        const float combined = std::atan2(side * rotation[1][0], rotation[1][1]); // x - side * z
        const float pitch = NearestTurns(glm::vec3(combined + side * reference.z), glm::vec3(reference.x)).x;

        const glm::vec2 yaws =
            NearestTurns(glm::vec3(yaw, glm::pi<float>() - yaw, 0.f), glm::vec3(reference.y, reference.y, 0.f));
        const bool isFirst = std::abs(yaws.x - reference.y) <= std::abs(yaws.y - reference.y);
        return {pitch, isFirst ? yaws.x : yaws.y, reference.z};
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
        FollowRotationEuler();
        MarkDirty();
    }

    void TransformComponent::SetRotationEuler(const glm::vec3& eulerRadians)
    {
        mRotationEuler = eulerRadians;
        mRotation = glm::normalize(glm::quat(eulerRadians));
        MarkDirty();
    }

    glm::vec3 TransformComponent::GetRotationEuler() const
    {
        if (IsSameRotation(glm::normalize(glm::quat(mRotationEuler)), mRotation))
        {
            return mRotationEuler;
        }

        const glm::mat3 matrix = glm::mat3_cast(mRotation);
        const float cosYaw = std::hypot(matrix[0][0], matrix[0][1]);
        if (cosYaw < 1e-3f) // Within 0.06 degrees of the lock, where eulerAngles gives x and z from rounding errors
        {
            return LockedEuler(matrix, cosYaw, mRotationEuler);
        }

        // Two sets of angles give a rotation, each with any whole turns: (x, y, z) and (x + pi, pi - y, z + pi).
        const glm::vec3 angles = glm::eulerAngles(mRotation);
        const glm::vec3 first = NearestTurns(angles, mRotationEuler);
        const glm::vec3 second = NearestTurns(
            {angles.x + glm::pi<float>(), glm::pi<float>() - angles.y, angles.z + glm::pi<float>()}, mRotationEuler
        );
        const glm::vec3 toFirst = first - mRotationEuler;
        const glm::vec3 toSecond = second - mRotationEuler;
        return glm::dot(toFirst, toFirst) <= glm::dot(toSecond, toSecond) ? first : second;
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

        // The forward is read from the model matrix (parent * rotation * scale), so the rotation to set is found before
        // the parent's linear part and this scale: take both directions back through them. The up stays in the plane of
        // forward and up, on the same side, whatever they stretch or mirror.
        const TransformComponent* parent = GetParentTransform();
        const glm::mat3 parentLinear = parent != nullptr ? glm::mat3(parent->GetModelMatrix()) : glm::mat3(1.f);
        const bool isFlattened = !HasInverse(parentLinear) || mScale.x == 0.f || mScale.y == 0.f || mScale.z == 0.f;
        glm::vec3 wantedForward = forward;
        glm::vec3 wantedUp = up;
        if (!isFlattened)
        {
            const glm::mat3 toParent = glm::inverse(parentLinear);
            wantedForward = toParent * forward * (mScale.z < 0.f ? -1.f : 1.f);
            wantedUp = toParent * up * (mScale.y < 0.f ? -1.f : 1.f);
        }
        if (glm::dot(wantedUp, wantedUp) > 0.f)
        {
            wantedUp = glm::normalize(wantedUp);
        }

        const glm::vec3 back = -glm::normalize(wantedForward);
        // An up parallel to the forward gives no right axis: use another one.
        glm::vec3 right = glm::cross(wantedUp, back);
        if (glm::dot(right, right) < 1e-8f)
        {
            right = glm::cross(glm::abs(back.y) < 0.99f ? glm::vec3(0.f, 1.f, 0.f) : glm::vec3(1.f, 0.f, 0.f), back);
        }
        right = glm::normalize(right);
        const glm::vec3 realUp = glm::cross(back, right);

        // The columns are where the local X, Y and Z axes end up.
        const glm::quat rotation = glm::quat_cast(glm::mat3(right, realUp, back));
        if (isFlattened)
        {
            // GetForward() then reads the rotations alone.
            SetWorldRotation(rotation);
        }
        else
        {
            SetRotation(rotation);
        }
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
            FollowRotationEuler();
        }
        MarkDirty();
    }

    glm::vec3 TransformComponent::GetForward() const
    {
        return GetDirection({0.f, 0.f, -1.f});
    }

    glm::vec3 TransformComponent::GetRight() const
    {
        return GetDirection({1.f, 0.f, 0.f});
    }

    glm::vec3 TransformComponent::GetUp() const
    {
        return GetDirection({0.f, 1.f, 0.f});
    }

    glm::vec3 TransformComponent::GetDirection(const glm::vec3& localAxis) const
    {
        // A flattened matrix can give no axis, or a forward parallel to the up (no view matrix): the rotations do then.
        const glm::mat3 linear(GetModelMatrix());
        return glm::normalize(HasInverse(linear) ? linear * localAxis : GetWorldRotation() * localAxis);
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
