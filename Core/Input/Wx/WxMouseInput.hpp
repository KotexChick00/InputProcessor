#pragma once
#include <Input/MouseInput.hpp>

namespace CoreEngine
{
    /// wxWidgets-backed MouseInput.
    ///
    /// Mouse state is maintained by WxWindow calling Notify* methods from
    /// wx event handlers. Update() is called in EndFrame() to advance the
    /// state machine and reset per-frame deltas.
    class WxMouseInput : public MouseInput
    {
    public:
        WxMouseInput();
        ~WxMouseInput() = default;

        bool CheckIsHeld(MouseButton mouseButton) override;
        bool CheckIsReleased(MouseButton mouseButton) override;
        bool CheckIsSinglePressed(MouseButton mouseButton) override;

        MouseButtonState GetMouseButtonState(MouseButton mouseButton) override;

        // Called by WxWindow event handlers
        void NotifyButtonDown(MouseButton button);
        void NotifyButtonUp(MouseButton button);
        // The pointer is at (x, y) pixels: adds how far it went to the delta. The first position has nothing to be
        // measured from and adds nothing.
        void MoveTo(float x, float y);

        // Called in EndFrame()
        void Update();

    private:
        std::unordered_map<MouseButton, bool> mHeld;
        std::unordered_map<MouseButton, bool> mWasPressed;
        std::unordered_map<MouseButton, bool> mJustReleased;
        // Set on a released -> pressed transition, cleared by Update(). Keeps a click whose button-down and
        // button-up both arrive within one frame (otherwise "held now && not held last frame" misses it).
        std::unordered_map<MouseButton, bool> mPressedThisFrame;
        bool mHasPosition = false;
    };
} // namespace CoreEngine
