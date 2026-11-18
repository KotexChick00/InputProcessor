#pragma once
#include <pch.h>
#include <ECS/IComponent.hpp>
#include <glm/glm.hpp>
#include <glm/gtc/quaternion.hpp>

namespace CoreEngine
{
    // Position, rotation and scale of an entity in world space (no parenting yet).
    // The RendererSystem draws the entity's MeshComponent with GetModelMatrix() as uModel and GetNormalMatrix()
    // as uNormalMatrix; an entity without it is drawn with identity matrices (MeshData already in world space).
    // The matrices are computed lazily, when asked after a change.
    class CORE_API TransformComponent : public ECS::IComponent
    {
    public:
        TransformComponent() = default;
        explicit TransformComponent(const glm::vec3& position, const glm::quat& rotation = glm::quat(1.f, 0.f, 0.f, 0.f), const glm::vec3& scale = glm::vec3(1.f));

        // --- Position ---
        CORE_FORCE_INLINE const glm::vec3& GetPosition() const { return mPosition; }
        void SetPosition(const glm::vec3& position);
        void Translate(const glm::vec3& offset);

        // --- Rotation ---
        CORE_FORCE_INLINE const glm::quat& GetRotation() const { return mRotation; }
        void SetRotation(const glm::quat& rotation);
        // Euler angles in radians (pitch around X, yaw around Y, roll around Z).
        void SetRotationEuler(const glm::vec3& eulerRadians);
        glm::vec3 GetRotationEuler() const;
        // Rotates by angleRadians around an axis of the entity's local space.
        void Rotate(float angleRadians, const glm::vec3& localAxis);
        // Turns the entity so its forward (-Z) points along forward, keeping its up close to up.
        // Cameras look and lights shine along the forward. A zero forward is ignored.
        void SetForward(const glm::vec3& forward, const glm::vec3& up = glm::vec3(0.f, 1.f, 0.f));
        // Turns the entity to look at target from its current position (SetForward(target - position)).
        void LookAt(const glm::vec3& target, const glm::vec3& up = glm::vec3(0.f, 1.f, 0.f));

        // --- Scale ---
        CORE_FORCE_INLINE const glm::vec3& GetScale() const { return mScale; }
        void SetScale(const glm::vec3& scale);
        CORE_FORCE_INLINE void SetScale(float scale) { SetScale(glm::vec3(scale)); }

        // --- Directions (world space, normalized) ---
        glm::vec3 GetForward() const; // -Z of the local space
        glm::vec3 GetRight() const;   // +X
        glm::vec3 GetUp() const;      // +Y

        // --- Matrices --- (the references stay valid until the transform changes)
        // Translation * Rotation * Scale.
        const glm::mat4& GetModelMatrix() const;
        // transpose(inverse(mat3(Model))): transforms the normals, also with a non-uniform scale.
        const glm::mat3& GetNormalMatrix() const;

    private:
        CORE_FORCE_INLINE void MarkDirty() { mDirty = true; }
        void UpdateMatrices() const;

    private:
        glm::vec3 mPosition = glm::vec3(0.f);
        glm::quat mRotation = glm::quat(1.f, 0.f, 0.f, 0.f);
        glm::vec3 mScale = glm::vec3(1.f);

        mutable glm::mat4 mModelMatrix = glm::mat4(1.f);
        mutable glm::mat3 mNormalMatrix = glm::mat3(1.f);
        mutable bool mDirty = false; // Identity matrices match the default values
    };
}
