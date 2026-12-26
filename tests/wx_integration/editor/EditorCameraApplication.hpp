#pragma once
#include "EditorTestApplication.hpp"
#include <ECS/SystemManager.hpp>
#include <Systems/Renderer/CameraManager.hpp>
#include <Systems/Renderer/Components/CameraComponent.hpp>
#include <glm/glm.hpp>
#include <glm/gtc/constants.hpp>
#include <cmath>

// The editor camera under the mouse and the keys of the viewport: orbit, pan and zoom around its pivot, and flying with
// the right button held. The events go to the viewport itself, and the systems get a frame time of the test's choosing,
// so every distance is exact.
class EditorCameraApplication : public EditorTestApplication
{
public:
    using EditorTestApplication::EditorTestApplication;

protected:
    std::vector<std::function<void()>> GetSteps() override
    {
        return {
            [this]() { CheckStart(); },
            [this]() { CheckOrbit(); },
            [this]() { CheckPan(); },
            [this]() { CheckZoom(); },
            [this]() { CheckFlyKeys(); },
            [this]() { CheckFlySpeed(); },
            [this]() { CheckLookWhileFlying(); },
            [this]() { CheckNothingWithoutButton(); },
        };
    }

private:
    // As EditorCameraScript has them at the start.
    static constexpr float StartDistance = 9.0f;
    static constexpr float RadiansPerPixel = 0.005f;
    static constexpr float FlySpeed = 5.0f; // Meters per second

    struct View
    {
        glm::vec3 Position;
        glm::vec3 Right;
        glm::vec3 Up;
        glm::vec3 Forward;
    };

    static const CoreEngine::CameraComponent& GetCamera()
    {
        const CoreEngine::CameraComponent* camera = CoreEngine::CameraManager::GetInstance().GetMainCamera();
        assert(camera != nullptr);
        return *camera;
    }

    static View GetView()
    {
        const glm::mat4 world = glm::inverse(GetCamera().GetViewMatrix());
        return {
            glm::vec3(world[3]),
            glm::normalize(glm::vec3(world[0])),
            glm::normalize(glm::vec3(world[1])),
            -glm::normalize(glm::vec3(world[2])),
        };
    }

    static glm::vec3 GetPivot(float distance = StartDistance)
    {
        const View view = GetView();
        return view.Position + view.Forward * distance;
    }

    static bool IsNear(const glm::vec3& a, const glm::vec3& b, float tolerance = 1e-3f)
    {
        return glm::length(a - b) < tolerance;
    }

    void Step(float seconds = 0.016f)
    {
        CoreEngine::ECS::SystemManager::GetInstance().Update(seconds);
        mEditorWindow.EndFrame();
    }

    static void SendMouse(wxEventType type, const wxPoint& point)
    {
        wxMouseEvent event(type);
        event.SetPosition(point);
        GetPanel<Editor::WxEditorViewportCanvas>().ProcessWindowEvent(event);
    }

    void Wheel(int notches)
    {
        wxMouseEvent event(wxEVT_MOUSEWHEEL);
        event.m_wheelDelta = 120;
        event.m_wheelRotation = 120 * notches;
        GetPanel<Editor::WxEditorViewportCanvas>().ProcessWindowEvent(event);
        Step();
    }

    static void SendKey(wxEventType type, int code)
    {
        wxKeyEvent event(type);
        event.m_keyCode = code;
        GetPanel<Editor::WxEditorViewportCanvas>().ProcessWindowEvent(event);
    }

    // Presses the button at a point. The way the mouse came there is over before the button goes down: with it held,
    // the camera would take it for a drag.
    void Press(wxEventType down)
    {
        SendMouse(wxEVT_MOTION, wxPoint(200, 200));
        mEditorWindow.EndFrame();
        SendMouse(down, wxPoint(200, 200));
        Step(0);
    }

    // Presses the button, moves the mouse by that many pixels and lets go.
    void Drag(wxEventType down, wxEventType up, const wxPoint& by)
    {
        const wxPoint start(200, 200);
        Press(down);
        SendMouse(wxEVT_MOTION, start + by);
        Step();
        SendMouse(up, start + by);
        Step();
    }

    // Flies for that long with the keys held.
    void Fly(std::initializer_list<int> keys, float seconds)
    {
        Press(wxEVT_RIGHT_DOWN);
        for (const int key : keys)
        {
            SendKey(wxEVT_KEY_DOWN, key);
        }
        Step(seconds);
        for (const int key : keys)
        {
            SendKey(wxEVT_KEY_UP, key);
        }
        SendMouse(wxEVT_RIGHT_UP, wxPoint(200, 200));
        Step(0);
    }

    void Restart()
    {
        ChooseMenu("View", "Reset Camera");
        Step();
    }

    void CheckStart()
    {
        NewScene();
        Restart();
        assert(IsNear(GetPivot(), glm::vec3(0, 0.5f, 0)));
        const View view = GetView();
        assert(std::abs(view.Forward.y - std::sin(glm::radians(-25.0f))) < 1e-4f);
    }

    void CheckOrbit()
    {
        Restart();
        const glm::vec3 pivot = GetPivot();
        const float yaw = glm::radians(35.0f) - 40 * RadiansPerPixel;
        Drag(wxEVT_MIDDLE_DOWN, wxEVT_MIDDLE_UP, wxPoint(40, 0));
        assert(IsNear(GetPivot(), pivot)); // Around the pivot, at the same distance
        const View view = GetView();
        const float level = std::cos(glm::radians(-25.0f));
        assert(IsNear(view.Forward, glm::vec3(-std::sin(yaw) * level, view.Forward.y, -std::cos(yaw) * level)));

        // However far the mouse goes, the camera stops short of looking straight up or down
        const float limit = std::sin(glm::radians(89.0f));
        Drag(wxEVT_MIDDLE_DOWN, wxEVT_MIDDLE_UP, wxPoint(0, 5000));
        assert(std::abs(GetView().Forward.y + limit) < 1e-4f && IsNear(GetPivot(), pivot));
        Drag(wxEVT_MIDDLE_DOWN, wxEVT_MIDDLE_UP, wxPoint(0, -10000));
        assert(std::abs(GetView().Forward.y - limit) < 1e-4f && IsNear(GetPivot(), pivot));
    }

    // Shift and the middle button: what was under the cursor at the depth of the pivot follows the mouse.
    void CheckPan()
    {
        Restart();
        const View before = GetView();
        const float height = mEditorWindow.GetViewportSize().y;
        assert(height > 0);
        const float metersPerPixel = 2 * StartDistance * std::tan(GetCamera().GetFovY() * 0.5f) / height;

        SendKey(wxEVT_KEY_DOWN, WXK_SHIFT);
        Drag(wxEVT_MIDDLE_DOWN, wxEVT_MIDDLE_UP, wxPoint(30, 20));
        SendKey(wxEVT_KEY_UP, WXK_SHIFT);
        const View after = GetView();
        assert(IsNear(after.Forward, before.Forward));
        assert(IsNear(after.Position - before.Position, (-30.0f * before.Right + 20.0f * before.Up) * metersPerPixel));
    }

    void CheckZoom()
    {
        Restart();
        const glm::vec3 pivot = GetPivot();
        const View start = GetView();
        Wheel(1);
        assert(IsNear(GetView().Position, pivot - start.Forward * (StartDistance * 0.88f)));
        Wheel(-1);
        assert(IsNear(GetView().Position, start.Position));

        // Neither into the pivot nor away for good
        Wheel(100);
        assert(std::abs(glm::length(GetView().Position - pivot) - 0.05f) < 1e-4f);
        Wheel(-200);
        assert(std::abs(glm::length(GetView().Position - pivot) - 2000.0f) < 0.5f);
        assert(GetCamera().GetFarClip() > 2000.0f && GetCamera().GetNearClip() < 2000.0f);
        assert(IsNear(GetView().Forward, start.Forward));
    }

    void CheckFlyKeys()
    {
        struct Move
        {
            int Key;
            glm::vec3 Direction; // In the camera's right, world up and forward
        };
        for (const Move& move :
             {Move{'W', {0, 0, 1}},
              Move{'S', {0, 0, -1}},
              Move{'D', {1, 0, 0}},
              Move{'A', {-1, 0, 0}},
              Move{'E', {0, 1, 0}},
              Move{'Q', {0, -1, 0}}})
        {
            Restart();
            const View before = GetView();
            Fly({move.Key}, 0.5f);
            const glm::vec3 expected =
                (move.Direction.x * before.Right + move.Direction.y * glm::vec3(0, 1, 0) +
                 move.Direction.z * before.Forward) *
                (FlySpeed * 0.5f);
            assert(IsNear(GetView().Position - before.Position, expected));
            assert(IsNear(GetView().Forward, before.Forward));
        }

        // Opposite keys cancel out, Shift is three times as fast
        Restart();
        View before = GetView();
        Fly({'W', 'S', 'A', 'D'}, 0.5f);
        assert(IsNear(GetView().Position, before.Position));
        Fly({WXK_SHIFT, 'W'}, 0.2f);
        assert(IsNear(GetView().Position - before.Position, before.Forward * (FlySpeed * 3 * 0.2f)));

        // The pivot came along: the wheel now zooms to a point ahead of the camera
        before = GetView();
        Wheel(1);
        assert(IsNear(GetView().Position - before.Position, before.Forward * (StartDistance * 0.12f)));
    }

    // While flying the wheel changes the speed, not the distance.
    void CheckFlySpeed()
    {
        const auto flownInASecond = [this]() {
            const glm::vec3 before = GetView().Position;
            Fly({'W'}, 1.0f);
            return glm::length(GetView().Position - before);
        };
        const auto wheelWhileFlying = [this](int notches) {
            Press(wxEVT_RIGHT_DOWN);
            Wheel(notches);
            SendMouse(wxEVT_RIGHT_UP, wxPoint(200, 200));
            Step(0);
        };

        Restart();
        const glm::vec3 position = GetView().Position;
        wheelWhileFlying(2);
        assert(IsNear(GetView().Position, position));
        assert(std::abs(flownInASecond() - FlySpeed * 1.2f * 1.2f) < 1e-2f);
        wheelWhileFlying(-100);
        assert(std::abs(flownInASecond() - 0.2f) < 1e-3f);
        wheelWhileFlying(100);
        assert(std::abs(flownInASecond() - 500.0f) < 0.1f);
        Restart();
        assert(std::abs(flownInASecond() - FlySpeed) < 1e-2f);
    }

    // The right button turns the camera where it stands.
    void CheckLookWhileFlying()
    {
        Restart();
        const View before = GetView();
        Drag(wxEVT_RIGHT_DOWN, wxEVT_RIGHT_UP, wxPoint(40, -20));
        const View after = GetView();
        assert(IsNear(after.Position, before.Position));
        const float pitch = glm::radians(-25.0f) + 20 * RadiansPerPixel;
        const float yaw = glm::radians(35.0f) - 40 * RadiansPerPixel;
        const float level = std::cos(pitch);
        assert(IsNear(after.Forward, glm::vec3(-std::sin(yaw) * level, std::sin(pitch), -std::cos(yaw) * level)));
    }

    void CheckNothingWithoutButton()
    {
        Restart();
        const View before = GetView();
        SendMouse(wxEVT_MOTION, wxPoint(10, 10));
        SendMouse(wxEVT_MOTION, wxPoint(300, 250));
        SendKey(wxEVT_KEY_DOWN, 'W');
        Step(1.0f);
        SendKey(wxEVT_KEY_UP, 'W');
        // Nor does the left button move the camera: it is for picking
        Drag(wxEVT_LEFT_DOWN, wxEVT_LEFT_UP, wxPoint(50, 50));
        assert(IsNear(GetView().Position, before.Position) && IsNear(GetView().Forward, before.Forward));
    }
};
