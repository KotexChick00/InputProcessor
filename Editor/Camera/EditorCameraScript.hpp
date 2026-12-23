#pragma once
#include <Input/InputState.hpp>
#include <Systems/Script/Script.hpp>
#include <glm/glm.hpp>

namespace Editor
{
    class WxEditorWindow;

    // Viewport camera of the editor (attached to the editor's camera actor, outside the scene tree). It moves the
    // actor's TransformComponent, which the CameraComponent reads, and fits the camera's clip planes to the distance.
    //   Fly (Unity / Godot freelook): hold RMB, move the mouse to look, WASD to move, Q / E down / up,
    //     Shift x3 speed, wheel while RMB is held changes the speed.
    //   Orbit (Godot): MMB drag orbits around the pivot, Shift + MMB pans, the wheel zooms to the pivot.
    // The camera always looks at its pivot from mDistance away; flying carries the pivot along.
    class EditorCameraScript : public CoreEngine::Script
    {
    public:
        // Meters. The clip planes of the camera up close; both move away for a big model seen from afar.
        static constexpr float MinNearClip = 0.05f;
        static constexpr float MinFarClip = 1000.0f;

        EditorCameraScript(const CoreEngine::InputState& input, const WxEditorWindow& window);

        // Orbits around target from a distance that frames a sphere of that radius, however big it is: a file without a
        // unit counts one unit as a meter, so a part drawn in millimeters is a kilometer long.
        void Focus(const glm::vec3& target, float radius);
        void Reset();

        CORE_FORCE_INLINE const glm::vec3& GetPivot() const { return mPivot; }

    protected:
        void OnCreate() override;
        void OnUpdate(float deltaTime) override;

    private:
        glm::vec3 GetForward() const;
        glm::vec3 GetPosition() const { return mPivot - GetForward() * mDistance; }
        float GetMaxDistance() const;
        void Look(float deltaX, float deltaY);
        // Places the camera and fits its clip planes.
        void ApplyToActor();

    private:
        const CoreEngine::InputState& mInput; // Owned by the Application
        const WxEditorWindow& mWindow;        // For the viewport height (pan speed)

        glm::vec3 mPivot = glm::vec3(0.0f);
        float mDistance = 10.0f;
        // The biggest thing framed so far, which stays in sight when the camera goes on to a small one beside it.
        float mLargestRadius = 0.0f;
        float mYaw = 0.0f;   // Around +Y, radians; 0 looks down -Z
        float mPitch = 0.0f; // Radians, positive looks up
        float mFlySpeed = 5.0f; // Meters per second
    };
}
