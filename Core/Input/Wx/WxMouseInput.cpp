#include <Input/Wx/WxMouseInput.hpp>

namespace CoreEngine
{

    WxMouseInput::WxMouseInput()
    {
        SetPosition(0.0f, 0.0f);
        SetDelta(0.0f, 0.0f);
        SetScroll(0.0f, 0.0f);
        for (auto button : MouseInput::sMouseButtons)
        {
            mHeld[button] = false;
            mWasPressed[button] = false;
            mJustReleased[button] = false;
            mPressedThisFrame[button] = false;
        }
    }

    bool WxMouseInput::CheckIsHeld(MouseButton button)
    {
        auto it = mHeld.find(button);
        return it != mHeld.end() && it->second;
    }

    bool WxMouseInput::CheckIsReleased(MouseButton button)
    {
        return !CheckIsHeld(button);
    }

    bool WxMouseInput::CheckIsSinglePressed(MouseButton button)
    {
        auto it = mPressedThisFrame.find(button);
        return it != mPressedThisFrame.end() && it->second;
    }

    MouseButtonState WxMouseInput::GetMouseButtonState(MouseButton button)
    {
        if (CheckIsHeld(button)) return MouseButtonState::Pressed;
        auto itRel = mJustReleased.find(button);
        if (itRel != mJustReleased.end() && itRel->second) return MouseButtonState::Released;
        return MouseButtonState::None;
    }

    void WxMouseInput::NotifyButtonDown(MouseButton button)
    {
        if (!CheckIsHeld(button)) mPressedThisFrame[button] = true;
        mHeld[button] = true;
        mJustReleased[button] = false;
    }

    void WxMouseInput::NotifyButtonUp(MouseButton button)
    {
        mHeld[button] = false;
        mJustReleased[button] = true;
    }

    void WxMouseInput::MoveTo(float x, float y)
    {
        if (mHasPosition)
        {
            SetDelta(GetDeltaX() + x - GetPositionX(), GetDeltaY() + y - GetPositionY());
        }
        SetPosition(x, y);
        mHasPosition = true;
    }

    void WxMouseInput::Update()
    {
        for (auto button : MouseInput::sMouseButtons)
        {
            mWasPressed[button] = CheckIsHeld(button);
            mJustReleased[button] = false;
            mPressedThisFrame[button] = false;
        }
        // Reset per-frame positional deltas and scroll
        SetDelta(0.0f, 0.0f);
        SetScroll(0.0f, 0.0f);
    }

} // namespace CoreEngine
