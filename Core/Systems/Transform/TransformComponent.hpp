#pragma once
#include <pch.h>
#include <ECS/IComponent.hpp>
#include <glm/glm.hpp>
#include <glm/gtc/quaternion.hpp>

namespace CoreEngine
{
    // Position, rotation and scale of an entity, local to its parent: the TransformComponent of the nearest
    // ancestor Node (Scene/Node.hpp) that has an enabled one. Without such a parent, local == world.
    // The RendererSystem draws the entity's MeshComponent with GetModelMatrix() (world) as uModel and
    // GetNormalMatrix() as uNormalMatrix; an entity without it is drawn with identity matrices.
    // Cameras and lights read GetWorldPosition() and GetForward() (world).
    // The matrices are computed lazily, when asked after a change of this transform or of a parent. The getters
    // stay const: they only update the cache (the mutable fields), never the position, rotation or scale.
    class CORE_API TransformComponent : public ECS::IComponent
    {
    public:
        TransformComponent();
        explicit TransformComponent(const glm::vec3& position, const glm::quat& rotation = glm::quat(1.f, 0.f, 0.f, 0.f), const glm::vec3& scale = glm::vec3(1.f));

        // --- Local position (meters, along the parent's axes) ---
        CORE_FORCE_INLINE const glm::vec3& GetPosition() const { return mPosition; }
        void SetPosition(const glm::vec3& position);
        void Translate(const glm::vec3& offset);

        // --- Local rotation ---
        CORE_FORCE_INLINE const glm::quat& GetRotation() const { return mRotation; }
        void SetRotation(const glm::quat& rotation);
        // Euler angles in radians (pitch around X, yaw around Y, roll around Z). Many angles give one rotation: the getter
        // gives the ones set here as long as the rotation stays theirs (120 or 360 degrees of yaw stay). A rotation set
        // another way moves them to the angles of it nearest to the ones before, so many small turns add up.
        void SetRotationEuler(const glm::vec3& eulerRadians);
        glm::vec3 GetRotationEuler() const;
        // Rotates by angleRadians around an axis of the entity's local space.
        void Rotate(float angleRadians, const glm::vec3& localAxis);
        // Turns the entity so GetForward() is forward (world space), keeping its up close to up.
        // Cameras look and lights shine along the forward. A zero forward is ignored.
        void SetForward(const glm::vec3& forward, const glm::vec3& up = glm::vec3(0.f, 1.f, 0.f));
        // Turns the entity to look at target (world space) from its world position.
        void LookAt(const glm::vec3& target, const glm::vec3& up = glm::vec3(0.f, 1.f, 0.f));

        // --- Local scale ---
        CORE_FORCE_INLINE const glm::vec3& GetScale() const { return mScale; }
        void SetScale(const glm::vec3& scale);
        CORE_FORCE_INLINE void SetScale(float scale) { SetScale(glm::vec3(scale)); }

        // --- World space ---
        glm::vec3 GetWorldPosition() const;
        // This and SetWorldMatrix change nothing under a parent whose matrix has no inverse (a scale of 0).
        void SetWorldPosition(const glm::vec3& position);
        // The parents' rotations combined with this one (their scale is ignored).
        glm::quat GetWorldRotation() const;
        void SetWorldRotation(const glm::quat& rotation);
        // Sets the local position, rotation and scale so the world matrix becomes world (shear is dropped).
        void SetWorldMatrix(const glm::mat4& world);

        // --- Directions (world space, normalized) ---
        // The local axes as the model matrix places them, with the parents' and this scale: a light shines the way the
        // meshes beside it are turned, also under a mirroring or non-uniform scale (the three need not be at right
        // angles then). From the rotations alone when the matrix has no inverse (a scale of 0).
        glm::vec3 GetForward() const; // -Z of the local space
        glm::vec3 GetRight() const;   // +X
        glm::vec3 GetUp() const;      // +Y

        // --- Matrices --- (the references stay valid until this transform or a parent changes)
        // Translation * Rotation * Scale, relative to the parent.
        const glm::mat4& GetLocalMatrix() const;
        // World matrix: the parent's model matrix * GetLocalMatrix().
        const glm::mat4& GetModelMatrix() const;
        // transpose(inverse(mat3(Model))): transforms the normals, also with a non-uniform scale. Without an inverse
        // (a scale of 0) the transpose of the adjugate, so a flattened surface keeps its normal.
        const glm::mat3& GetNormalMatrix() const;
        // False for a matrix that flattens space (a scale of 0): don't invert it.
        static bool HasInverse(const glm::mat3& matrix);

        // The enabled TransformComponent of the nearest ancestor node, nullptr when none.
        const TransformComponent* GetParentTransform() const;

    private:
        CORE_FORCE_INLINE void MarkDirty() { mDirty = true; }
        glm::vec3 GetDirection(const glm::vec3& localAxis) const;
        // Recomputes the cached matrices when this transform, its parent or the parent's matrices changed.
        void UpdateMatrices() const;
        // Brings mRotationEuler along after mRotation was set another way.
        void FollowRotationEuler() { mRotationEuler = GetRotationEuler(); }

    private:
        glm::vec3 mPosition = glm::vec3(0.f);
        glm::quat mRotation = glm::quat(1.f, 0.f, 0.f, 0.f);
        glm::vec3 mScale = glm::vec3(1.f);
        glm::vec3 mRotationEuler = glm::vec3(0.f); // Angles of mRotation, the ones it was reached with

        // Cache, updated by UpdateMatrices() (mutable: written by the const getters)
        mutable glm::mat4 mLocalMatrix = glm::mat4(1.f);
        mutable glm::mat4 mModelMatrix = glm::mat4(1.f);
        mutable glm::mat3 mNormalMatrix = glm::mat3(1.f);
        mutable bool mDirty = false; // Local values changed; identity matrices match the default values

        // The world matrix is recomputed when the parent (or its world version) differs from the last time.
        // Versions come from one global counter, so a new transform reusing a freed parent's memory differs.
        mutable uint64_t mWorldVersion = 0;                      // Changes every time mModelMatrix is recomputed
        mutable const TransformComponent* mParentSeen = nullptr; // Parent used last time; borrowed, only compared
        mutable uint64_t mParentVersionSeen = 0;                 // Its mWorldVersion at that time
    };
}
