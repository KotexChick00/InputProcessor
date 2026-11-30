#include <Editor/Window/WxEditorKeyboardInput.hpp>

namespace Editor
{
    using CoreEngine::KeyboardKey;
    using CoreEngine::KeyState;

    bool WxEditorKeyboardInput::CheckIsPressed(KeyboardKey key)
    {
        return mDown[ToIndex(key)];
    }

    bool WxEditorKeyboardInput::CheckIsReleased(KeyboardKey key)
    {
        return !CheckIsPressed(key);
    }

    bool WxEditorKeyboardInput::CheckIsJustPressed(KeyboardKey key)
    {
        const size_t index = ToIndex(key);
        return mPressedFrame[index] || (mDown[index] && !mPreviousDown[index]);
    }

    KeyState WxEditorKeyboardInput::GetKeyState(KeyboardKey key)
    {
        if (CheckIsPressed(key))
        {
            return KeyState::Pressed;
        }
        return CheckIsJustReleased(key) ? KeyState::Released : KeyState::None;
    }

    bool WxEditorKeyboardInput::CheckIsJustReleased(KeyboardKey key) const
    {
        const size_t index = ToIndex(key);
        return mReleasedFrame[index] || (!mDown[index] && mPreviousDown[index]);
    }

    void WxEditorKeyboardInput::NotifyKeyDown(KeyboardKey key)
    {
        const size_t index = ToIndex(key);
        if (key == KeyboardKey::Unknow || mDown[index])
        {
            return; // Unknown key or auto-repeat
        }
        mDown[index] = true;
        mPressedFrame[index] = true;
    }

    void WxEditorKeyboardInput::NotifyKeyUp(KeyboardKey key)
    {
        const size_t index = ToIndex(key);
        if (key == KeyboardKey::Unknow || !mDown[index])
        {
            return;
        }
        mDown[index] = false;
        mReleasedFrame[index] = true;
    }

    void WxEditorKeyboardInput::Reset()
    {
        for (size_t index = 0; index < KeyCount; ++index)
        {
            if (mDown[index])
            {
                mDown[index] = false;
                mReleasedFrame[index] = true;
            }
        }
    }

    void WxEditorKeyboardInput::Update()
    {
        mPreviousDown = mDown;
        mPressedFrame.fill(false);
        mReleasedFrame.fill(false);
    }
}
