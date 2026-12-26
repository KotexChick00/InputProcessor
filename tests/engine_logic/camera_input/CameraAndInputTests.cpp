#include "../../ActiveAssert.hpp"
#include "../EngineLogicTests.hpp"
#include "../TestHelpers.hpp"
#include <Camera/OrbitCamera/OrbitCamera.hpp>
#include <Camera/OrbitCamera/OrbitCameraController.hpp>
#include <Input/InputState.hpp>
#include <Input/Wx/WxKeyboardInput.hpp>
#include <Input/Wx/WxMouseInput.hpp>
#include <wx/defs.h>
#include <iostream>

using namespace CoreEngine;
using namespace Model;
using OrbitCamera = Domain::Camera::OrbitCamera::OrbitCamera;
using OrbitCameraController = Domain::Camera::OrbitCamera::OrbitCameraController;

namespace
{
void TestOrbitCamera() {
    std::cout << "[RUN] Testing OrbitCamera...\n";

    glm::vec3 target(0.0f, 1.0f, 0.0f);
    float distance = 10.0f;
    OrbitCamera camera(target, distance);

    // Initial position: Azimuth=0, Elevation=0 -> x=0, y=target.y, z=target.z + distance
    glm::vec3 initialPos = camera.GetPosition();
    assert(FloatEqual(initialPos.x, 0.0f));
    assert(FloatEqual(initialPos.y, 1.0f));
    assert(FloatEqual(initialPos.z, 10.0f));

    // Forward direction must point from eye to target: target - eye = (0, 1, 0) - (0, 1, 10) = (0, 0, -10) -> normalized (0, 0, -1)
    glm::vec3 forward = camera.GetForward();
    assert(Vec3Equal(forward, glm::vec3(0.0f, 0.0f, -1.0f)));

    // Up vector must be (0, 1, 0)
    glm::vec3 up = camera.GetUp();
    assert(Vec3Equal(up, glm::vec3(0.0f, 1.0f, 0.0f)));

    // Right vector must be (1, 0, 0)
    glm::vec3 right = camera.GetRight();
    assert(Vec3Equal(right, glm::vec3(1.0f, 0.0f, 0.0f)));

    // Test Zoom
    camera.Zoom(2.0f); // Zoom in by 2 -> distance should be 8.0f
    glm::vec3 zoomedPos = camera.GetPosition();
    assert(FloatEqual(zoomedPos.z, 8.0f));

    // Test Zoom Clamp to Min (kMinZoomDistance = 0.1f)
    camera.Zoom(100.0f);
    assert(camera.GetPosition().z >= 0.1f);

    // Test Rotation: Rotate Azimuth by 90 degrees (pi/2)
    OrbitCamera rotCam(glm::vec3(0.0f), 5.0f);
    rotCam.Rotate(glm::half_pi<float>(), 0.0f);
    glm::vec3 rotPos = rotCam.GetPosition();
    // At azimuth = pi/2, x = 5 * sin(pi/2) = 5, z = 5 * cos(pi/2) = 0
    assert(FloatEqual(rotPos.x, 5.0f));
    assert(FloatEqual(rotPos.z, 0.0f));

    // Test Elevation Clamping: cannot go beyond +/- 90 degrees
    rotCam.Rotate(0.0f, 10.0f); // Try to rotate elevation way past pi/2
    glm::vec3 clampedPos = rotCam.GetPosition();
    assert(clampedPos.y < 5.0f); // Y cannot equal or exceed distance because of kElevationEpsilon clamp

    // Matrices are valid and non-zero
    const glm::mat4& viewMat = rotCam.GetViewMatrix();
    assert(viewMat[3][3] == 1.0f);
    const glm::mat4& projMat = rotCam.GetProjectionMatrix();
    assert(FloatEqual(projMat[2][3], -1.0f)); // Standard perspective projection (row 3, col 2 in column-major)

    std::cout << "  -> OrbitCamera PASS!\n";
}

void TestOrbitCameraController() {
    std::cout << "[RUN] Testing OrbitCameraController...\n";

    OrbitCamera camera(glm::vec3(0.0f), 5.0f);

    WxMouseInput mouse;
    WxKeyboardInput keyboard;
    InputState state{ &keyboard, &mouse };
    OrbitCameraController controller(camera, state);

    // Case 1: Mouse moves with NO button pressed -> camera must NOT rotate
    mouse.SetDelta(50.0f, 20.0f);
    controller.Update(0.016f);
    glm::vec3 posUnpressed = camera.GetPosition();
    assert(Vec3Equal(posUnpressed, glm::vec3(0.0f, 0.0f, 5.0f)));

    // Case 2: Mouse Left button pressed + mouse delta -> camera MUST rotate
    mouse.NotifyButtonDown(MouseButton::ButtonLeft);
    mouse.SetDelta(10.0f, 0.0f); // Drag horizontally
    controller.Update(0.016f);
    controller.Update(0.016f); // The team controller enters the gesture at the end of Update.
    glm::vec3 posRotated = camera.GetPosition();
    assert(!Vec3Equal(posRotated, posUnpressed));

    // Case 3: Continuous dragging across frames (Held state test)
    mouse.Update(); // End of Frame 1
    // In Frame 2, button is still held, mouse moves further
    assert(mouse.CheckIsHeld(MouseButton::ButtonLeft) == true);
    mouse.SetDelta(10.0f, 0.0f);
    controller.Update(0.016f);
    glm::vec3 posRotated2 = camera.GetPosition();
    assert(!Vec3Equal(posRotated2, posRotated)); // Rotated even further!

    // Case 4: Zoom via mouse scroll
    mouse.SetScroll(0.0f, 2.0f); // Scroll up
    controller.Update(0.016f);
    // Camera zoomed in -> distance reduced
    assert(glm::length(camera.GetPosition()) < glm::length(posRotated2));

    // Case 5: Null mouse safety
    InputState nullState{ nullptr, nullptr };
    OrbitCameraController nullController(camera, nullState);
    nullController.Update(0.016f); // Must not crash!

    std::cout << "  -> OrbitCameraController PASS!\n";
}

void TestWxInputStateMachine() {
    std::cout << "[RUN] Testing WxInput State Machine...\n";

    // --- Mouse Tests ---
    WxMouseInput mouse;

    // Initially idle
    assert(mouse.CheckIsHeld(MouseButton::ButtonLeft) == false);
    assert(mouse.CheckIsSinglePressed(MouseButton::ButtonLeft) == false);
    assert(mouse.CheckIsReleased(MouseButton::ButtonLeft) == true);

    // Frame 1: Button Pressed down
    mouse.NotifyButtonDown(MouseButton::ButtonLeft);
    assert(mouse.CheckIsHeld(MouseButton::ButtonLeft) == true);
    assert(mouse.CheckIsSinglePressed(MouseButton::ButtonLeft) == true);
    assert(mouse.GetMouseButtonState(MouseButton::ButtonLeft) == MouseButtonState::Pressed);

    // Frame 1 ends: Update() called
    mouse.SetDelta(12.0f, -8.0f);
    mouse.SetScroll(0.0f, 1.0f);
    mouse.Update();

    // Frame 2: Still held!
    assert(mouse.CheckIsHeld(MouseButton::ButtonLeft) == true);      // Must STILL be true!
    assert(mouse.CheckIsSinglePressed(MouseButton::ButtonLeft) == false); // Not "just pressed" anymore!
    assert(mouse.GetDeltaX() == 0.0f); // Delta reset
    assert(mouse.GetScrollY() == 0.0f); // Scroll reset

    // Frame 2: Button Released
    mouse.NotifyButtonUp(MouseButton::ButtonLeft);
    assert(mouse.CheckIsHeld(MouseButton::ButtonLeft) == false);
    assert(mouse.CheckIsReleased(MouseButton::ButtonLeft) == true);
    assert(mouse.GetMouseButtonState(MouseButton::ButtonLeft) == MouseButtonState::Released);

    // Frame 2 ends: Update() called
    mouse.Update();
    assert(mouse.CheckIsHeld(MouseButton::ButtonLeft) == false);
    assert(mouse.GetMouseButtonState(MouseButton::ButtonLeft) == MouseButtonState::None);

    // --- Keyboard Tests ---
    WxKeyboardInput keyboard;
    assert(keyboard.CheckIsHeld(KeyboardKey::Space) == false);

    // Key Down
    keyboard.NotifyKeyDown(32); // ' ' ASCII = Space
    assert(keyboard.CheckIsHeld(KeyboardKey::Space) == true);
    assert(keyboard.CheckIsSinglePressed(KeyboardKey::Space) == true);

    keyboard.Update();
    // Still held next frame
    assert(keyboard.CheckIsHeld(KeyboardKey::Space) == true);
    assert(keyboard.CheckIsSinglePressed(KeyboardKey::Space) == false);

    // Key Up
    keyboard.NotifyKeyUp(32);
    assert(keyboard.CheckIsHeld(KeyboardKey::Space) == false);
    assert(keyboard.CheckIsReleased(KeyboardKey::Space) == true);

    keyboard.Update();
    assert(keyboard.GetKeyState(KeyboardKey::Space) == KeyState::None);

    std::cout << "  -> WxInput State Machine PASS!\n";
}

// Mock handler removed (chain-of-responsibility folder was deleted).
// TestRealGltfImports below now exercises AssimpModelImporter directly.

// Nhấn + nhả trong cùng một frame (bấm rất nhanh hoặc FPS thấp) vẫn phải được tính là "vừa nhấn".
void TestWxInputTapWithinOneFrame() {
    std::cout << "[RUN] Testing taps/clicks that start and end within one frame...\n";

    WxKeyboardInput keyboard;
    keyboard.NotifyKeyDown('2');
    keyboard.NotifyKeyUp('2');
    assert(keyboard.CheckIsSinglePressed(KeyboardKey::Two));
    assert(!keyboard.CheckIsHeld(KeyboardKey::Two));
    assert(keyboard.GetKeyState(KeyboardKey::Two) == KeyState::Released);
    keyboard.Update();
    assert(!keyboard.CheckIsSinglePressed(KeyboardKey::Two)); // chỉ một frame
    assert(keyboard.GetKeyState(KeyboardKey::Two) == KeyState::None);

    // Giữ phím: auto-repeat của hệ điều hành gửi thêm key-down nhưng không phải lần nhấn mới.
    keyboard.NotifyKeyDown('2');
    assert(keyboard.CheckIsSinglePressed(KeyboardKey::Two));
    keyboard.Update();
    keyboard.NotifyKeyDown('2');
    assert(!keyboard.CheckIsSinglePressed(KeyboardKey::Two) && keyboard.CheckIsHeld(KeyboardKey::Two));
    // Nhả rồi nhấn lại trong cùng một frame: là lần nhấn mới.
    keyboard.NotifyKeyUp('2');
    keyboard.NotifyKeyDown('2');
    assert(keyboard.CheckIsSinglePressed(KeyboardKey::Two) && keyboard.CheckIsHeld(KeyboardKey::Two));
    keyboard.Update();
    assert(!keyboard.CheckIsSinglePressed(KeyboardKey::Two));
    // Phím khác không bị ảnh hưởng.
    assert(!keyboard.CheckIsSinglePressed(KeyboardKey::Three));

    WxMouseInput mouse;
    mouse.NotifyButtonDown(MouseButton::ButtonLeft);
    mouse.NotifyButtonUp(MouseButton::ButtonLeft);
    assert(mouse.CheckIsSinglePressed(MouseButton::ButtonLeft));
    assert(!mouse.CheckIsHeld(MouseButton::ButtonLeft));
    assert(mouse.GetMouseButtonState(MouseButton::ButtonLeft) == MouseButtonState::Released);
    mouse.Update();
    assert(!mouse.CheckIsSinglePressed(MouseButton::ButtonLeft));
    mouse.NotifyButtonDown(MouseButton::ButtonLeft);
    mouse.Update();
    mouse.NotifyButtonDown(MouseButton::ButtonLeft); // sự kiện lặp khi đang giữ
    assert(!mouse.CheckIsSinglePressed(MouseButton::ButtonLeft));
    assert(!mouse.CheckIsSinglePressed(MouseButton::ButtonRight));

    // Ở mức controller camera:
    OrbitCamera camera(glm::vec3(0.0f), 5.0f);
    WxKeyboardInput keys;
    WxMouseInput buttons;
    InputState state{ &keys, &buttons };
    OrbitCameraController controller(camera, state);

    // Bấm nhanh R (nhấn + nhả cùng frame) vẫn reset camera — trước đây bị mất.
    camera.Rotate(0.5f, 0.2f);
    keys.NotifyKeyDown('R');
    keys.NotifyKeyUp('R');
    controller.Update(0.016f);
    assert(FloatEqual(camera.GetAzimuth(), 0.0f) && FloatEqual(camera.GetElevation(), 0.0f));
    keys.Update();
    buttons.Update();

    // Đang kéo chuột trái (orbit) mà click nhanh chuột phải: cú click đã nhả không được
    // giành quyền gesture đang giữ, orbit vẫn tiếp tục và không pan.
    buttons.NotifyButtonDown(MouseButton::ButtonLeft);
    buttons.SetDelta(10.0f, 0.0f);
    controller.Update(0.016f);
    controller.Update(0.016f);
    keys.Update();
    buttons.Update();
    const float azimuth = camera.GetAzimuth();
    const glm::vec3 target = camera.GetTarget();
    buttons.NotifyButtonDown(MouseButton::ButtonRight);
    buttons.NotifyButtonUp(MouseButton::ButtonRight);
    buttons.SetDelta(10.0f, 0.0f);
    controller.Update(0.016f);
    controller.Update(0.016f);
    assert(!FloatEqual(camera.GetAzimuth(), azimuth));
    assert(Vec3Equal(camera.GetTarget(), target));

    std::cout << "  -> Tap within one frame PASS!\n";
}

void TestCameraBoundariesAndKeyboard() {
    OrbitCamera camera(glm::vec3(0), 5);
    auto projection = camera.GetProjectionMatrix();
    camera.SetViewportSize(100, 0);
    assert(camera.GetProjectionMatrix() == projection);
    camera.SetZoomLimits(0.001f, 1e6f);
    camera.SetDistance(10000);
    camera.CaptureAsInitial();
    camera.Zoom(5000);
    camera.SetTarget({1, 2, 3});
    camera.Reset();
    assert(FloatEqual(camera.GetDistance(), 10000) && Vec3Equal(camera.GetTarget(), {0, 0, 0}));
    bool rejected = false;
    try { camera.SetZoomLimits(10, 1); } catch (const std::invalid_argument&) { rejected = true; }
    assert(rejected);
    OrbitCamera limited({0, 0, 0}, 5);
    limited.SetZoomLimits(10, 20);
    limited.Reset();
    assert(FloatEqual(limited.GetDistance(), 10));
    limited.CaptureAsInitial();
    limited.SetZoomLimits(20, 30);
    limited.Reset();
    assert(FloatEqual(limited.GetDistance(), 20));
    camera.SetPerspective(0, 0.1f, 10); // Team API ignores invalid projection parameters.
    assert(camera.GetProjectionMatrix() == projection);

    WxKeyboardInput keyboard;
    InputState input{&keyboard, nullptr};
    OrbitCamera one(glm::vec3(0), 5), split(glm::vec3(0), 5);
    OrbitCameraController oneController(one, input), splitController(split, input);
    keyboard.NotifyKeyDown(WXK_RIGHT);
    oneController.Update(0);
    splitController.Update(0);
    oneController.Update(1);
    splitController.Update(0.5f);
    splitController.Update(0.5f);
    assert(Vec3Equal(one.GetPosition(), split.GetPosition()));
    assert(!Vec3Equal(one.GetPosition(), {0, 0, 5}));
    keyboard.NotifyKeyUp(WXK_RIGHT);
    keyboard.NotifyKeyDown(WXK_PAGEUP);
    oneController.Update(0);
    auto distance = one.GetDistance();
    oneController.Update(0.5f);
    assert(one.GetDistance() < distance);
    keyboard.NotifyKeyUp(WXK_PAGEUP);
    keyboard.NotifyKeyDown('D');
    oneController.Update(0);
    auto before = one.GetTarget();
    oneController.Update(0.5f);
    assert(glm::dot(one.GetTarget() - before, one.GetRight()) > 0);
    keyboard.NotifyKeyUp('D');
    keyboard.Update();
    before = one.GetTarget();
    oneController.Update(0.5f);
    assert(Vec3Equal(one.GetTarget(), before));
    std::cout << "  -> Camera boundaries and keyboard PASS!\n";
}

void TestCameraBindingsAndGestures() {
    using Action = Domain::Camera::OrbitCamera::OrbitCameraAction;
    // All keyboard directions use the same state machine and preserve time scaling.
    const int keys[] = {WXK_LEFT, WXK_RIGHT, WXK_UP, WXK_DOWN, 'A', 'D', 'W', 'S', WXK_PAGEUP, WXK_PAGEDOWN};
    for (int key : keys) {
        WxKeyboardInput keyboard;
        keyboard.NotifyKeyDown(key);
        InputState input{&keyboard, nullptr};
        OrbitCamera one({0, 0, 0}, 5), split({0, 0, 0}, 5);
        OrbitCameraController first(one, input), second(split, input);
        first.Update(0); second.Update(0);
        first.Update(0.2f); second.Update(0.1f); second.Update(0.1f);
        assert(!Vec3Equal(one.GetPosition(), {0, 0, 5}));
        assert(Vec3Equal(one.GetPosition(), split.GetPosition()));
        keyboard.NotifyKeyUp(key);
        auto position = one.GetPosition();
        first.Update(0.2f);
        assert(Vec3Equal(position, one.GetPosition()));
    }

    WxKeyboardInput keyboard;
    WxMouseInput mouse;
    InputState input{&keyboard, &mouse};
    OrbitCamera camera({0, 0, 0}, 5);
    OrbitCameraController controller(camera, input);
    controller.GetInputMap().BindAction(Action::OrbitRight, KeyboardKey::L);
    keyboard.NotifyKeyDown('L');
    controller.Update(0);
    mouse.SetDelta(100, 100); // Hover must not become a drag during keyboard control.
    controller.Update(0.1f);
    assert(FloatEqual(camera.GetAzimuth(), 0.1f) && FloatEqual(camera.GetElevation(), 0));
    keyboard.Update(); mouse.Update();

    // A newly pressed pan gesture overrides orbit; a held orbit resumes after releasing pan.
    mouse.NotifyButtonDown(MouseButton::ButtonRight);
    controller.Update(0);
    auto azimuth = camera.GetAzimuth();
    mouse.SetDelta(10, 0);
    controller.Update(0.1f);
    assert(FloatEqual(camera.GetAzimuth(), azimuth));
    assert(!Vec3Equal(camera.GetTarget(), {0, 0, 0}));
    mouse.NotifyButtonUp(MouseButton::ButtonRight);
    mouse.Update();
    controller.Update(0); // Pan -> Idle
    controller.Update(0); // Idle -> held Orbit
    controller.Update(0.1f);
    assert(camera.GetAzimuth() > azimuth);
    keyboard.NotifyKeyUp('L');
    keyboard.NotifyKeyDown('R');
    controller.Update(0);
    assert(Vec3Equal(camera.GetPosition(), {0, 0, 5}));

    auto map = Domain::Camera::OrbitCamera::CreateDefaultOrbitCameraInputMap();
    InputState empty;
    assert(!map.IsJustPressed(Action::Reset, empty));
    assert(!map.IsContinuousPressed(Action::Orbit, empty));
    assert(!map.IsReleased(Action::Reset, empty));
    std::cout << "  -> Camera bindings and gesture arbitration PASS!\n";
}
}

std::vector<TestCase> GetCameraAndInputTests()
{
    return {
        {"OrbitCamera", TestOrbitCamera},
        {"OrbitCameraController", TestOrbitCameraController},
        {"WxInputStateMachine", TestWxInputStateMachine},
        {"WxInputTapWithinOneFrame", TestWxInputTapWithinOneFrame},
        {"CameraBoundariesAndKeyboard", TestCameraBoundariesAndKeyboard},
        {"CameraBindingsAndGestures", TestCameraBindingsAndGestures},
    };
}
