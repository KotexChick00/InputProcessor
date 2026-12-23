#include <Editor/Camera/EditorCameraScript.hpp>
#include <Editor/Window/WxEditorWindow.hpp>
#include <Input/KeyboardInput.hpp>
#include <Input/MouseInput.hpp>
#include <Systems/Renderer/Components/CameraComponent.hpp>
#include <Systems/Transform/TransformComponent.hpp>
#include <glm/gtc/quaternion.hpp>
#include <algorithm>
#include <cmath>

namespace Editor
{
    using CoreEngine::KeyboardKey;
    using CoreEngine::MouseButton;

    namespace
    {
        constexpr float LookSensitivity = 0.005f; // Radians per pixel
        constexpr float MaxPitch = glm::radians(89.0f);
        constexpr float ZoomPerStep = 0.88f;
        constexpr float MinDistance = 0.05f;
        constexpr float MaxDistance = 2000.0f;   // Farther for a bigger thing, see GetMaxDistance
        constexpr float MinFocusDistance = 0.1f; // Twice the near plane: a part of a few centimeters still fills the view
        // The clip planes for a distance to the pivot. The near plane decides how precise the depth buffer is, the far
        // one hardly matters: both move away together, so the depth is as precise for a big model as for a small one.
        constexpr float NearClipPerDistance = 0.0005f;
        constexpr float FarClipPerDistance = 10.0f;
        constexpr float MaxDistancePerRadius = 10.0f;
    }

    EditorCameraScript::EditorCameraScript(const CoreEngine::InputState& input, const WxEditorWindow& window)
        : mInput(input)
        , mWindow(window)
        , mPivot(0.0f, 0.5f, 0.0f)
        , mDistance(9.0f)
        , mYaw(glm::radians(35.0f))
        , mPitch(glm::radians(-25.0f))
    {
        // The transform is placed in OnCreate, once the script belongs to its actor.
    }

    void EditorCameraScript::Focus(const glm::vec3& target, float radius)
    {
        mPivot = target;
        mDistance = std::max(radius * 3.0f, MinFocusDistance);
        mLargestRadius = std::max(mLargestRadius, radius);
        ApplyToActor();
    }

    void EditorCameraScript::Reset()
    {
        mPivot = glm::vec3(0.0f, 0.5f, 0.0f);
        mDistance = 9.0f;
        mYaw = glm::radians(35.0f);
        mPitch = glm::radians(-25.0f);
        mFlySpeed = 5.0f;
        ApplyToActor();
    }

    void EditorCameraScript::OnCreate()
    {
        ApplyToActor();
    }

    void EditorCameraScript::OnUpdate(float deltaTime)
    {
        CoreEngine::MouseInput* mouse = mInput.MouseInput;
        CoreEngine::KeyboardInput* keyboard = mInput.KeyboardInput;
        if (mouse == nullptr || keyboard == nullptr)
        {
            return;
        }

        const float deltaX = mouse->GetDeltaX();
        const float deltaY = mouse->GetDeltaY();
        const float scroll = mouse->GetScrollY();
        const bool shift = keyboard->CheckIsHeld(KeyboardKey::LeftShift) || keyboard->CheckIsHeld(KeyboardKey::RightShift);

        if (mouse->CheckIsHeld(MouseButton::Button2))
        {
            // Fly: turn around the camera's own position, then move it.
            glm::vec3 position = GetPosition();
            Look(deltaX, deltaY);
            const glm::vec3 forward = GetForward();
            const glm::vec3 right = glm::normalize(glm::cross(forward, glm::vec3(0.0f, 1.0f, 0.0f)));

            auto axis = [&](KeyboardKey negative, KeyboardKey positive)
            {
                return static_cast<float>(keyboard->CheckIsHeld(positive)) - static_cast<float>(keyboard->CheckIsHeld(negative));
            };
            const glm::vec3 move = forward * axis(KeyboardKey::S, KeyboardKey::W) + right * axis(KeyboardKey::A, KeyboardKey::D) + glm::vec3(0.0f, 1.0f, 0.0f) * axis(KeyboardKey::Q, KeyboardKey::E);

            if (scroll != 0.0f)
            {
                mFlySpeed = std::clamp(mFlySpeed * std::pow(1.2f, scroll), 0.2f, 500.0f);
            }
            position += move * mFlySpeed * (shift ? 3.0f : 1.0f) * deltaTime;
            mPivot = position + forward * mDistance;
        }
        else
        {
            if (mouse->CheckIsHeld(MouseButton::Button3))
            {
                if (shift)
                {
                    // Pan: the point under the cursor follows the mouse at the pivot's depth.
                    const CoreEngine::CameraComponent* camera = GetComponent<CoreEngine::CameraComponent>();
                    const float fovY = camera != nullptr ? camera->GetFovY() : glm::radians(60.0f);
                    const float viewportHeight = std::max(1.0f, mWindow.GetViewportSize().y);
                    const float worldPerPixel = 2.0f * mDistance * std::tan(fovY * 0.5f) / viewportHeight;
                    const glm::vec3 forward = GetForward();
                    const glm::vec3 right = glm::normalize(glm::cross(forward, glm::vec3(0.0f, 1.0f, 0.0f)));
                    const glm::vec3 up = glm::cross(right, forward);
                    mPivot += (-deltaX * right + deltaY * up) * worldPerPixel;
                }
                else
                {
                    Look(deltaX, deltaY); // Orbit: same angles, the pivot stays
                }
            }
            if (scroll != 0.0f)
            {
                mDistance = std::clamp(mDistance * std::pow(ZoomPerStep, scroll), MinDistance, GetMaxDistance());
            }
        }

        ApplyToActor();
    }

    glm::vec3 EditorCameraScript::GetForward() const
    {
        const float cosPitch = std::cos(mPitch);
        return glm::vec3(-std::sin(mYaw) * cosPitch, std::sin(mPitch), -std::cos(mYaw) * cosPitch);
    }

    float EditorCameraScript::GetMaxDistance() const
    {
        return std::max(MaxDistance, mLargestRadius * MaxDistancePerRadius);
    }

    void EditorCameraScript::Look(float deltaX, float deltaY)
    {
        mYaw -= deltaX * LookSensitivity;
        mPitch = std::clamp(mPitch - deltaY * LookSensitivity, -MaxPitch, MaxPitch);
    }

    void EditorCameraScript::ApplyToActor()
    {
        CoreEngine::TransformComponent* transform = GetComponent<CoreEngine::TransformComponent>();
        if (transform == nullptr)
        {
            return;
        }
        // Yaw around world Y, then pitch around the local X: the local -Z becomes GetForward().
        const glm::quat rotation = glm::angleAxis(mYaw, glm::vec3(0.0f, 1.0f, 0.0f)) * glm::angleAxis(mPitch, glm::vec3(1.0f, 0.0f, 0.0f));
        transform->SetPosition(GetPosition());
        transform->SetRotation(rotation);

        if (CoreEngine::CameraComponent* camera = GetComponent<CoreEngine::CameraComponent>())
        {
            const float nearClip = std::max(MinNearClip, mDistance * NearClipPerDistance);
            const float farClip = std::max(MinFarClip, std::max(mDistance, mLargestRadius) * FarClipPerDistance);
            camera->SetPerspective(camera->GetFovY(), nearClip, farClip);
        }
    }
}
