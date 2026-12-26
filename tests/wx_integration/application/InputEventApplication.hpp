#pragma once
#include "../../ActiveAssert.hpp"
#include <Application/Application.hpp>
#include <wx/glcanvas.h>
#include <wx/wx.h>
#include <iostream>
#include <string>
#include <vector>

// What a client that listens for events gets from the real canvas: each wx key, button and wheel event as the engine's
// key, button and offset.
class InputEventApplication : public CoreEngine::Application
{
public:
    explicit InputEventApplication(CoreEngine::ApplicationConfiguration& config)
        : Application(config)
    { }
    bool checked = false;

    void OnInitClient() override
    {
        auto* frame = static_cast<wxFrame*>(wxTopLevelWindows.GetFirst()->GetData());
        mCanvas = dynamic_cast<wxGLCanvas*>(frame->GetChildren().GetFirst()->GetData());
        assert(mCanvas != nullptr);

        GetEventDispatcher()->AddEventListener<CoreEngine::KeyBoardKeyEventContext>([this](const auto& event) {
            mKeys.push_back({event.GetKey(), event.GetState()});
            return false;
        });
        GetEventDispatcher()->AddEventListener<CoreEngine::MouseButtonEventContext>([this](const auto& event) {
            mButtons.push_back({event.GetButton(), event.GetButtonState()});
            return false;
        });
        GetEventDispatcher()->AddEventListener<CoreEngine::MouseScrollEventContext>([this](const auto& event) {
            mScrolls.push_back({event.GetDeltaX(), event.GetDeltaY()});
            return false;
        });
    }

    void OnLoopClient() override
    {
        // What the user's own mouse did over the window in the meantime
        mKeys.clear();
        mButtons.clear();
        mScrolls.clear();
        CheckKeys();
        CheckButtons();
        CheckWheel();
        checked = true;
        RequestClose();
    }

private:
    void Send(wxEvent& event) const { mCanvas->GetEventHandler()->ProcessEvent(event); }

    void CheckKeys()
    {
        using Key = CoreEngine::KeyboardKey;
        using State = CoreEngine::KeyboardKeyState;
        // The ends of every table of the mapping, and a code that names no key of the engine
        const std::vector<std::pair<int, Key>> keys = {
            {'A', Key::A},
            {'Z', Key::Z},
            {'0', Key::Zero},
            {'9', Key::Nine},
            {WXK_F1, Key::F1},
            {WXK_F12, Key::F12},
            {WXK_NUMPAD0, Key::Numpad0},
            {WXK_NUMPAD9, Key::Numpad9},
            {WXK_NUMPAD_ENTER, Key::NumpadEnter},
            {WXK_RETURN, Key::Enter},
            {WXK_ESCAPE, Key::Escape},
            {WXK_BACK, Key::Backspace},
            {WXK_DELETE, Key::Delete},
            {WXK_UP, Key::Up},
            {WXK_PAGEDOWN, Key::PageDown},
            {WXK_SHIFT, Key::LeftShift},
            {WXK_CONTROL, Key::LeftControl},
            {'`', Key::GraveAccent},
            {'\\', Key::Backslash},
            {0x100000, Key::Unknow},
        };
        for (const auto& [code, key] : keys)
        {
            wxKeyEvent down(wxEVT_KEY_DOWN);
            down.m_keyCode = code;
            Send(down);
            wxKeyEvent up(wxEVT_KEY_UP);
            up.m_keyCode = code;
            Send(up);
            const bool heard = mKeys.size() == 2 && mKeys[0] == std::pair(key, State::Pressed) &&
                mKeys[1] == std::pair(key, State::Released);
            if (!heard)
            {
                std::cout << "  key code " << code << ": " << mKeys.size() << " events, first key "
                          << (mKeys.empty() ? -1 : static_cast<int>(mKeys[0].first)) << "\n";
            }
            assert(heard);
            mKeys.clear();
        }
    }

    void CheckButtons()
    {
        using Button = CoreEngine::MouseButton;
        using State = CoreEngine::MouseButtonState;
        struct Case
        {
            wxEventType Down;
            wxEventType Up;
            Button Expected;
        };
        for (const Case& button :
             {Case{wxEVT_LEFT_DOWN, wxEVT_LEFT_UP, Button::Button1},
              Case{wxEVT_RIGHT_DOWN, wxEVT_RIGHT_UP, Button::Button2},
              Case{wxEVT_MIDDLE_DOWN, wxEVT_MIDDLE_UP, Button::Button3},
              Case{wxEVT_AUX1_DOWN, wxEVT_AUX1_UP, Button::Button4},
              Case{wxEVT_AUX2_DOWN, wxEVT_AUX2_UP, Button::Button5}})
        {
            wxMouseEvent down(button.Down);
            Send(down);
            wxMouseEvent up(button.Up);
            Send(up);
            assert(mButtons.size() == 2);
            assert(mButtons[0] == std::pair(button.Expected, State::Pressed));
            assert(mButtons[1] == std::pair(button.Expected, State::Released));
            assert(!GetInput().MouseInput->CheckIsHeld(button.Expected));
            mButtons.clear();
        }
    }

    // A notch is 1, towards the user -1; a wheel turned sideways scrolls in X.
    void CheckWheel()
    {
        wxMouseEvent wheel(wxEVT_MOUSEWHEEL);
        wheel.m_wheelDelta = 120;
        wheel.m_wheelRotation = -240;
        Send(wheel);
        wheel.m_wheelRotation = 60; // Half a notch, as a touchpad sends it
        Send(wheel);
        wheel.m_wheelAxis = wxMOUSE_WHEEL_HORIZONTAL;
        wheel.m_wheelRotation = 120;
        Send(wheel);
        const std::vector<std::pair<double, double>> expected = {{0.0, -2.0}, {0.0, 0.5}, {1.0, 0.0}};
        assert(mScrolls == expected);
        assert(GetInput().MouseInput->GetScrollX() == 1.f && GetInput().MouseInput->GetScrollY() == -1.5f);
    }

    wxGLCanvas* mCanvas = nullptr;
    std::vector<std::pair<CoreEngine::KeyboardKey, CoreEngine::KeyboardKeyState>> mKeys;
    std::vector<std::pair<CoreEngine::MouseButton, CoreEngine::MouseButtonState>> mButtons;
    std::vector<std::pair<double, double>> mScrolls;
};
