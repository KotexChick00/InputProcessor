#pragma once
#include <Input/KeyboardInput.hpp>
#include <array>

namespace Editor
{
    // Keyboard state of the editor's viewport, fed by WxEditorViewportCanvas (only while it has the focus).
    // A key pressed and released inside one frame still counts as just pressed and just released that frame.
    // Update() (WxEditorWindow::EndFrame) starts a new frame.
    class WxEditorKeyboardInput : public CoreEngine::KeyboardInput
    {
    public:
        WxEditorKeyboardInput() = default;

        bool CheckIsPressed(CoreEngine::KeyboardKey key) override;
        // Not pressed (same meaning as the engine's backends).
        bool CheckIsReleased(CoreEngine::KeyboardKey key) override;
        bool CheckIsJustPressed(CoreEngine::KeyboardKey key) override;
        // Pressed while down, Released on the frame it went up, None otherwise.
        CoreEngine::KeyState GetKeyState(CoreEngine::KeyboardKey key) override;

        bool CheckIsJustReleased(CoreEngine::KeyboardKey key) const;

        void NotifyKeyDown(CoreEngine::KeyboardKey key);
        void NotifyKeyUp(CoreEngine::KeyboardKey key);
        // Every key up (focus lost).
        void Reset();
        void Update();

    private:
        static constexpr size_t KeyCount = static_cast<size_t>(CoreEngine::KeyboardKey::Menu) + 1;
        static size_t ToIndex(CoreEngine::KeyboardKey key) { return static_cast<size_t>(key); }

    private:
        std::array<bool, KeyCount> mDown{};          // Held now
        std::array<bool, KeyCount> mPreviousDown{};  // Held at the end of the last frame
        std::array<bool, KeyCount> mPressedFrame{};  // Went down during this frame
        std::array<bool, KeyCount> mReleasedFrame{}; // Went up during this frame
    };
}
