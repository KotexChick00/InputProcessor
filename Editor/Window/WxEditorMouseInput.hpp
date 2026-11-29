#pragma once
#include <Input/MouseInput.hpp>
#include <array>

namespace Editor
{
    // Mouse state of the editor's viewport, fed by WxEditorViewportCanvas. The position is in the canvas logical
    // pixels; delta and scroll add up during a frame and are cleared by Update() (WxEditorWindow::EndFrame).
    class WxEditorMouseInput : public CoreEngine::MouseInput
    {
    public:
        WxEditorMouseInput() = default;

        bool CheckIsPressed(CoreEngine::MouseButton button) override;
        // Not pressed (same meaning as the engine's backends).
        bool CheckIsReleased(CoreEngine::MouseButton button) override;
        bool CheckIsJustPressed(CoreEngine::MouseButton button) override;
        // Pressed while down, Released on the frame it went up, None otherwise.
        CoreEngine::MouseButtonState GetMouseButtonState(CoreEngine::MouseButton button) override;

        bool CheckIsJustReleased(CoreEngine::MouseButton button) const;
        bool IsAnyButtonDown() const;

        void NotifyButtonDown(CoreEngine::MouseButton button);
        void NotifyButtonUp(CoreEngine::MouseButton button);
        // New cursor position: adds the move to this frame's delta.
        void MoveTo(float x, float y);
        void AddScroll(float x, float y);
        // Every button up, no motion (focus or capture lost).
        void Reset();
        void Update();

    private:
        static constexpr size_t ButtonCount = static_cast<size_t>(CoreEngine::MouseButton::ButtonLast) + 1;
        static size_t ToIndex(CoreEngine::MouseButton button) { return static_cast<size_t>(button); }

    private:
        std::array<bool, ButtonCount> mDown{};
        std::array<bool, ButtonCount> mPreviousDown{};
        std::array<bool, ButtonCount> mPressedFrame{};
        std::array<bool, ButtonCount> mReleasedFrame{};
        bool mHasPosition = false; // The first move only sets the position
    };
}
