#pragma once
#include <Input/InputState.hpp>
#include <Systems/Script/Script.hpp>
#include <glm/glm.hpp>

namespace Editor
{
    class WxEditorWindow;

    // Viewport camera of the editor (attached to the editor's camera actor, outside the scene tree). It moves the
    // actor's TransformComponent only; the CameraComponent reads it.
    //   Fly (Unity / Godot freelook): hold RMB, move the mouse to look, WASD to move, Q / E down / up,
    //     Shift x3 speed, wheel while RMB is held changes the speed.
    //   Orbit (Godot): MMB drag orbits around the pivot, Shift + MMB pans, the wheel zooms to the pivot.
    // The camera always looks at its pivot from mDistance away; flying carries the pivot along.
    class EditorCameraScript : public CoreEngine::Script
    {
    public:
        EditorCameraScript(const CoreEngine::InputState& input, const WxEditorWindow& window);

        // Orbits around target from a distance that frames a sphere of that radius.
        void Focus(const glm::vec3& target, float radius);
        void Reset();

        CORE_FORCE_INLINE const glm::vec3& GetPivot() const { return mPivot; }

    protected:
        void OnCreate() override;
        void OnUpdate(float deltaTime) override;

    private:
        glm::vec3 GetForward() const;
        glm::vec3 GetPosition() const { return mPivot - GetForward() * mDistance; }
        void Look(float deltaX, float deltaY);
        void ApplyToTransform();

    private:
        const CoreEngine::InputState& mInput; // Owned by the Application
        const WxEditorWindow& mWindow;        // For the viewport height (pan speed)

        glm::vec3 mPivot = glm::vec3(0.0f);
        float mDistance = 10.0f;
        float mYaw = 0.0f;   // Around +Y, radians; 0 looks down -Z
        float mPitch = 0.0f; // Radians, positive looks up
        float mFlySpeed = 5.0f; // Meters per second
    };
}
