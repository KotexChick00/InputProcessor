#include <Editor/Window/WxEditorMouseInput.hpp>

namespace Editor
{
    using CoreEngine::MouseButton;
    using CoreEngine::MouseButtonState;

    bool WxEditorMouseInput::CheckIsPressed(MouseButton button)
    {
        return mDown[ToIndex(button)];
    }

    bool WxEditorMouseInput::CheckIsReleased(MouseButton button)
    {
        return !CheckIsPressed(button);
    }

    bool WxEditorMouseInput::CheckIsJustPressed(MouseButton button)
    {
        const size_t index = ToIndex(button);
        return mPressedFrame[index] || (mDown[index] && !mPreviousDown[index]);
    }

    MouseButtonState WxEditorMouseInput::GetMouseButtonState(MouseButton button)
    {
        if (CheckIsPressed(button))
        {
            return MouseButtonState::Pressed;
        }
        return CheckIsJustReleased(button) ? MouseButtonState::Released : MouseButtonState::None;
    }

    bool WxEditorMouseInput::CheckIsJustReleased(MouseButton button) const
    {
        const size_t index = ToIndex(button);
        return mReleasedFrame[index] || (!mDown[index] && mPreviousDown[index]);
    }

    bool WxEditorMouseInput::IsAnyButtonDown() const
    {
        for (bool down : mDown)
        {
            if (down)
            {
                return true;
            }
        }
        return false;
    }

    void WxEditorMouseInput::NotifyButtonDown(MouseButton button)
    {
        const size_t index = ToIndex(button);
        if (!mDown[index])
        {
            mDown[index] = true;
            mPressedFrame[index] = true;
        }
    }

    void WxEditorMouseInput::NotifyButtonUp(MouseButton button)
    {
        const size_t index = ToIndex(button);
        if (mDown[index])
        {
            mDown[index] = false;
            mReleasedFrame[index] = true;
        }
    }

    void WxEditorMouseInput::MoveTo(float x, float y)
    {
        if (mHasPosition)
        {
            SetDelta(GetDeltaX() + x - GetPositionX(), GetDeltaY() + y - GetPositionY());
        }
        SetPosition(x, y);
        mHasPosition = true;
    }

    void WxEditorMouseInput::AddScroll(float x, float y)
    {
        SetScroll(GetScrollX() + x, GetScrollY() + y);
    }

    void WxEditorMouseInput::Reset()
    {
        for (size_t index = 0; index < ButtonCount; ++index)
        {
            if (mDown[index])
            {
                mDown[index] = false;
                mReleasedFrame[index] = true;
            }
        }
        SetDelta(0.0f, 0.0f);
        SetScroll(0.0f, 0.0f);
    }

    void WxEditorMouseInput::Update()
    {
        mPreviousDown = mDown;
        mPressedFrame.fill(false);
        mReleasedFrame.fill(false);
        SetDelta(0.0f, 0.0f);
        SetScroll(0.0f, 0.0f);
    }
}
