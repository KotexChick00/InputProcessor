#pragma once
// windows.h first (it defines APIENTRY, which glad would define too), then glad before any header that includes the
// system GL header (wx/glcanvas.h does).
#ifdef _WIN32
#include <wx/msw/wrapwin.h>
#endif
#include <glad/glad.h>
#include <wx/glcanvas.h>

namespace Editor
{
    class WxEditorWindow;

    // The OpenGL viewport of the editor: a wxGLCanvas docked in the WxEditorWindow's frame. It turns the wx mouse and
    // keyboard events into the window's input objects (WxEditorKeyboardInput / WxEditorMouseInput) and its raw
    // Window*EventContext callbacks. Keyboard events only arrive while it has the focus (it takes it on click).
    class WxEditorViewportCanvas : public wxGLCanvas
    {
    public:
        WxEditorViewportCanvas(WxEditorWindow& owner, wxWindow* parent, const wxGLAttributes& attributes);
        ~WxEditorViewportCanvas() override;

        // Client size in physical pixels (the GL viewport).
        wxSize GetFramebufferSize() const;

    private:
        void OnMouseMove(wxMouseEvent& event);
        void OnMouseDown(wxMouseEvent& event);
        void OnMouseUp(wxMouseEvent& event);
        void OnMouseWheel(wxMouseEvent& event);
        void OnKeyDown(wxKeyEvent& event);
        void OnKeyUp(wxKeyEvent& event);
        void OnSize(wxSizeEvent& event);
        void OnFocusLost(wxFocusEvent& event);
        void OnCaptureLost(wxMouseCaptureLostEvent& event);
        void ResetInput();

    private:
        WxEditorWindow& mOwner; // Owns the canvas' wx frame
    };
}
