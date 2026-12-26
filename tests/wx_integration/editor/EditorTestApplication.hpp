#pragma once
#include "../../ActiveAssert.hpp"
#include <Application/Application.hpp>
#include <Editor/EditorApplication.hpp>
#include <Editor/Window/WxEditorViewportCanvas.hpp>
#include <Editor/Window/WxEditorWindow.hpp>
#include <Scene/Node.hpp>
#include <wx/button.h>
#include <wx/frame.h>
#include <wx/menu.h>
#include <wx/propgrid/propgrid.h>
#include <wx/toplevel.h>
#include <functional>
#include <string>
#include <utility>
#include <vector>

// What the Editor applications that work through a list of steps share: the steps themselves and the way to the window's
// widgets. A panel is rebuilt between two frames, so every step waits a few of them for the one before.
class EditorTestApplication : public Editor::EditorApplication
{
public:
    EditorTestApplication(CoreEngine::ApplicationConfiguration& config, Editor::WxEditorWindow& window)
        : EditorApplication(config, window)
        , mEditorWindow(window)
    { }

    bool checked = false;

    void OnLoopClient() override
    {
        EditorApplication::OnLoopClient();
        constexpr int FramesPerStep = 5;
        if (checked || ++mFrame % FramesPerStep != 0)
        {
            return;
        }
        if (mSteps.empty())
        {
            mSteps = GetSteps();
        }
        const size_t step = static_cast<size_t>(mFrame / FramesPerStep) - 1;
        mSteps[step]();
        if (step + 1 == mSteps.size())
        {
            // wx frees the validators of its number fields when it ends, but goes on using them when the next window of
            // this process starts it again (static s_ptr in WX_PG_DOGETVALIDATOR_ENTRY). So these are never freed.
            wxPGGlobalVars->m_arrValidators.clear();
            checked = true;
            RequestClose();
        }
    }

protected:
    virtual std::vector<std::function<void()>> GetSteps() = 0;

    static wxFrame* GetFrame()
    {
        auto* frame = dynamic_cast<wxFrame*>(wxTopLevelWindows.GetFirst()->GetData());
        assert(frame && frame->GetMenuBar());
        return frame;
    }

    static void ChooseMenu(const wxString& menu, const wxString& item)
    {
        const int id = GetFrame()->GetMenuBar()->FindMenuItem(menu, item);
        assert(id != wxNOT_FOUND);
        wxCommandEvent event(wxEVT_MENU, id);
        GetFrame()->ProcessWindowEvent(event);
    }

    // The name of the step that Edit > Undo would take back, "" when there is none.
    static std::string GetUndoName()
    {
        wxString name = GetFrame()->GetMenuBar()->FindItem(wxID_UNDO)->GetItemLabelText();
        name.StartsWith("Undo", &name);
        return name.Trim(false).utf8_string();
    }

    // The first window of the type at or below parent.
    template <typename T>
    static T* FindChild(wxWindow* parent)
    {
        if (T* found = dynamic_cast<T*>(parent))
        {
            return found;
        }
        for (wxWindow* child : parent->GetChildren())
        {
            if (T* found = FindChild<T>(child))
            {
                return found;
            }
        }
        return nullptr;
    }

    template <typename T>
    static T& GetPanel()
    {
        T* panel = FindChild<T>(GetFrame());
        assert(panel);
        return *panel;
    }

    template <typename TPanel>
    static void PressButton(const wxString& label)
    {
        for (wxWindow* child : GetPanel<TPanel>().GetChildren())
        {
            if (auto* button = dynamic_cast<wxButton*>(child); button != nullptr && button->GetLabel() == label)
            {
                wxCommandEvent event(wxEVT_BUTTON, button->GetId());
                event.SetEventObject(button);
                button->ProcessWindowEvent(event);
                return;
            }
        }
        assert(false && "no such button");
    }

    Editor::WxEditorWindow& mEditorWindow;

private:
    std::vector<std::function<void()>> mSteps;
    int mFrame = 0;
};
