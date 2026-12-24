#include <Editor/Window/WxEditorViewportCanvas.hpp>
#include <Editor/Window/WxEditorWindow.hpp>
#include <pch.h>
#include <wx/dcclient.h>

namespace Editor
{
    using CoreEngine::KeyboardKey;
    using CoreEngine::MouseButton;
    using CoreEngine::WindowKeyboardKey;
    using CoreEngine::WindowMouseButton;

    namespace
    {
        // The window and input enums list the same keys / buttons in the same order.
        CORE_STATIC_ASSERT(static_cast<int>(KeyboardKey::Menu) == static_cast<int>(WindowKeyboardKey::Menu), "Key enums differ");
        CORE_STATIC_ASSERT(static_cast<int>(KeyboardKey::A) == static_cast<int>(WindowKeyboardKey::A), "Key enums differ");
        CORE_STATIC_ASSERT(static_cast<int>(KeyboardKey::F1) == static_cast<int>(WindowKeyboardKey::F1), "Key enums differ");
        CORE_STATIC_ASSERT(static_cast<int>(KeyboardKey::LeftShift) == static_cast<int>(WindowKeyboardKey::LeftShift), "Key enums differ");
        CORE_STATIC_ASSERT(static_cast<int>(MouseButton::Button8) == static_cast<int>(WindowMouseButton::Button8), "Button enums differ");

        KeyboardKey Offset(KeyboardKey first, int offset)
        {
            return static_cast<KeyboardKey>(static_cast<int>(first) + offset);
        }

        KeyboardKey ToKeyboardKey(int code)
        {
            if (code >= 'A' && code <= 'Z')
            {
                return Offset(KeyboardKey::A, code - 'A');
            }
            if (code >= 'a' && code <= 'z')
            {
                return Offset(KeyboardKey::A, code - 'a');
            }
            if (code >= '0' && code <= '9')
            {
                return Offset(KeyboardKey::Zero, code - '0');
            }
            if (code >= WXK_F1 && code <= WXK_F24)
            {
                return Offset(KeyboardKey::F1, code - WXK_F1);
            }
            if (code >= WXK_NUMPAD0 && code <= WXK_NUMPAD9)
            {
                return Offset(KeyboardKey::Numpad0, code - WXK_NUMPAD0);
            }

            switch (code)
            {
            case WXK_SPACE:           return KeyboardKey::Space;
            case WXK_ESCAPE:          return KeyboardKey::Escape;
            case WXK_RETURN:          return KeyboardKey::Enter;
            case WXK_TAB:             return KeyboardKey::Tab;
            case WXK_BACK:            return KeyboardKey::Backspace;
            case WXK_INSERT:          return KeyboardKey::Insert;
            case WXK_DELETE:          return KeyboardKey::Delete;
            case WXK_RIGHT:           return KeyboardKey::Right;
            case WXK_LEFT:            return KeyboardKey::Left;
            case WXK_DOWN:            return KeyboardKey::Down;
            case WXK_UP:              return KeyboardKey::Up;
            case WXK_PAGEUP:          return KeyboardKey::PageUp;
            case WXK_PAGEDOWN:        return KeyboardKey::PageDown;
            case WXK_HOME:            return KeyboardKey::Home;
            case WXK_END:             return KeyboardKey::End;
            case WXK_SHIFT:           return KeyboardKey::LeftShift;
            case WXK_CONTROL:         return KeyboardKey::LeftControl;
            case WXK_ALT:             return KeyboardKey::LeftAlt;
            case WXK_NUMPAD_DECIMAL:  return KeyboardKey::NumpadDecimal;
            case WXK_NUMPAD_DIVIDE:   return KeyboardKey::NumpadDivide;
            case WXK_NUMPAD_MULTIPLY: return KeyboardKey::NumpadMultiply;
            case WXK_NUMPAD_SUBTRACT: return KeyboardKey::NumpadSubtract;
            case WXK_NUMPAD_ADD:      return KeyboardKey::NumpadAdd;
            case WXK_NUMPAD_ENTER:    return KeyboardKey::NumpadEnter;
            case ',':                 return KeyboardKey::Comma;
            case '-':                 return KeyboardKey::Minus;
            case '.':                 return KeyboardKey::Period;
            case '/':                 return KeyboardKey::Slash;
            case ';':                 return KeyboardKey::Semicolon;
            case '=':                 return KeyboardKey::Equal;
            case '[':                 return KeyboardKey::LeftBracket;
            case ']':                 return KeyboardKey::RightBracket;
            case '\\':                return KeyboardKey::Backslash;
            case '\'':                return KeyboardKey::Apostrophe;
            case '`':                 return KeyboardKey::GraveAccent;
            default:                  return KeyboardKey::Unknow;
            }
        }

        bool ToMouseButton(int wxButton, MouseButton& button)
        {
            switch (wxButton)
            {
            case wxMOUSE_BTN_LEFT:   button = MouseButton::Button1; return true;
            case wxMOUSE_BTN_RIGHT:  button = MouseButton::Button2; return true;
            case wxMOUSE_BTN_MIDDLE: button = MouseButton::Button3; return true;
            case wxMOUSE_BTN_AUX1:   button = MouseButton::Button4; return true;
            case wxMOUSE_BTN_AUX2:   button = MouseButton::Button5; return true;
            default:                 return false;
            }
        }

        WindowKeyboardKey ToWindowKey(KeyboardKey key)
        {
            return static_cast<WindowKeyboardKey>(static_cast<int>(key));
        }

        WindowMouseButton ToWindowButton(MouseButton button)
        {
            return static_cast<WindowMouseButton>(static_cast<int>(button));
        }
    }

    WxEditorViewportCanvas::WxEditorViewportCanvas(WxEditorWindow& owner, wxWindow* parent, const wxGLAttributes& attributes)
        : wxGLCanvas(parent, attributes, wxID_ANY, wxDefaultPosition, wxDefaultSize, wxWANTS_CHARS)
        , mOwner(owner)
    {
        Bind(wxEVT_MOTION, &WxEditorViewportCanvas::OnMouseMove, this);
        // The second press of a fast double click comes as a double-click event.
        for (const wxEventTypeTag<wxMouseEvent>& type :
             {wxEVT_LEFT_DOWN,
              wxEVT_RIGHT_DOWN,
              wxEVT_MIDDLE_DOWN,
              wxEVT_AUX1_DOWN,
              wxEVT_AUX2_DOWN,
              wxEVT_LEFT_DCLICK,
              wxEVT_RIGHT_DCLICK,
              wxEVT_MIDDLE_DCLICK,
              wxEVT_AUX1_DCLICK,
              wxEVT_AUX2_DCLICK})
        {
            Bind(type, &WxEditorViewportCanvas::OnMouseDown, this);
        }
        for (const wxEventTypeTag<wxMouseEvent>& type : {wxEVT_LEFT_UP, wxEVT_RIGHT_UP, wxEVT_MIDDLE_UP, wxEVT_AUX1_UP, wxEVT_AUX2_UP})
        {
            Bind(type, &WxEditorViewportCanvas::OnMouseUp, this);
        }
        Bind(wxEVT_MOUSEWHEEL, &WxEditorViewportCanvas::OnMouseWheel, this);
        Bind(wxEVT_KEY_DOWN, &WxEditorViewportCanvas::OnKeyDown, this);
        Bind(wxEVT_KEY_UP, &WxEditorViewportCanvas::OnKeyUp, this);
        Bind(wxEVT_SIZE, &WxEditorViewportCanvas::OnSize, this);
        Bind(wxEVT_KILL_FOCUS, &WxEditorViewportCanvas::OnFocusLost, this);
        Bind(wxEVT_MOUSE_CAPTURE_LOST, &WxEditorViewportCanvas::OnCaptureLost, this);
        // The engine redraws every frame: only validate the paint request, and never erase the background.
        Bind(wxEVT_PAINT, [this](wxPaintEvent&) { wxPaintDC dc(this); });
        Bind(wxEVT_ERASE_BACKGROUND, [](wxEraseEvent&) { });
    }

    WxEditorViewportCanvas::~WxEditorViewportCanvas()
    {
        if (HasCapture())
        {
            ReleaseMouse();
        }
    }

    wxSize WxEditorViewportCanvas::GetFramebufferSize() const
    {
        const wxSize size = GetClientSize();
        const double scale = GetContentScaleFactor();
        return wxSize(static_cast<int>(std::max(0, size.x) * scale), static_cast<int>(std::max(0, size.y) * scale));
    }

    void WxEditorViewportCanvas::OnMouseMove(wxMouseEvent& event)
    {
        mOwner.GetMouse().MoveTo(static_cast<float>(event.GetX()), static_cast<float>(event.GetY()));
        mOwner.DispatchMouseMove({static_cast<double>(event.GetX()), static_cast<double>(event.GetY())});
        event.Skip();
    }

    void WxEditorViewportCanvas::OnMouseDown(wxMouseEvent& event)
    {
        SetFocus();
        MouseButton button;
        if (ToMouseButton(event.GetButton(), button))
        {
            if (!HasCapture())
            {
                CaptureMouse();
            }
            mOwner.GetMouse().MoveTo(static_cast<float>(event.GetX()), static_cast<float>(event.GetY()));
            mOwner.GetMouse().NotifyButtonDown(button);
            mOwner.DispatchMouseButton({ToWindowButton(button), CoreEngine::WindowMouseButtonState::Pressed});
        }
        event.Skip();
    }

    void WxEditorViewportCanvas::OnMouseUp(wxMouseEvent& event)
    {
        MouseButton button;
        if (ToMouseButton(event.GetButton(), button))
        {
            mOwner.GetMouse().NotifyButtonUp(button);
            mOwner.DispatchMouseButton({ToWindowButton(button), CoreEngine::WindowMouseButtonState::Released});
        }
        if (!mOwner.GetMouse().IsAnyButtonDown() && HasCapture())
        {
            ReleaseMouse();
        }
        event.Skip();
    }

    void WxEditorViewportCanvas::OnMouseWheel(wxMouseEvent& event)
    {
        const double steps = static_cast<double>(event.GetWheelRotation()) / std::max(1, event.GetWheelDelta());
        const bool vertical = event.GetWheelAxis() == wxMOUSE_WHEEL_VERTICAL;
        const double x = vertical ? 0.0 : steps;
        const double y = vertical ? steps : 0.0;
        mOwner.GetMouse().AddScroll(static_cast<float>(x), static_cast<float>(y));
        mOwner.DispatchMouseScroll({x, y});
    }

    void WxEditorViewportCanvas::OnKeyDown(wxKeyEvent& event)
    {
        const KeyboardKey key = ToKeyboardKey(event.GetKeyCode());
        const bool repeat = mOwner.GetKeyboard().CheckIsHeld(key);
        mOwner.GetKeyboard().NotifyKeyDown(key);
        mOwner.DispatchKeyboard({ToWindowKey(key), repeat ? CoreEngine::WindowKeyboardKeyState::Held : CoreEngine::WindowKeyboardKeyState::Pressed});
        // Tab and the arrows must not move the focus out of the viewport.
        if (key != KeyboardKey::Tab)
        {
            event.Skip();
        }
    }

    void WxEditorViewportCanvas::OnKeyUp(wxKeyEvent& event)
    {
        const KeyboardKey key = ToKeyboardKey(event.GetKeyCode());
        mOwner.GetKeyboard().NotifyKeyUp(key);
        mOwner.DispatchKeyboard({ToWindowKey(key), CoreEngine::WindowKeyboardKeyState::Released});
        event.Skip();
    }

    void WxEditorViewportCanvas::OnSize(wxSizeEvent& event)
    {
        const wxSize size = GetFramebufferSize();
        mOwner.DispatchResize({static_cast<unsigned int>(size.x), static_cast<unsigned int>(size.y)});
        event.Skip();
    }

    void WxEditorViewportCanvas::OnFocusLost(wxFocusEvent& event)
    {
        ResetInput();
        if (HasCapture())
        {
            ReleaseMouse();
        }
        event.Skip();
    }

    void WxEditorViewportCanvas::OnCaptureLost(wxMouseCaptureLostEvent&)
    {
        ResetInput();
    }

    void WxEditorViewportCanvas::ResetInput()
    {
        mOwner.GetKeyboard().Reset();
        mOwner.GetMouse().Reset();
    }
}
