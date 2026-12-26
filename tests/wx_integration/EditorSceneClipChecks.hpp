#pragma once
#include "EditorSceneApplication.hpp"

inline CoreEngine::AnimatorController& EditorSceneApplication::GetController() const
{
    return *mAnimated->GetComponent<CoreEngine::AnimatorComponent>()->GetController();
}

inline float EditorSceneApplication::GetKeyX(size_t key) const
{
    return dynamic_cast<const CoreEngine::AnimationTrack<glm::vec3>&>(GetTrack()).GetKeys()[key].Value.x;
}

// What happens between two frames: the panels are filled again.
inline void EditorSceneApplication::SettlePanels()
{
    for (int i = 0; i < 4; ++i)
    {
        mAnswers->PollEvents();
        LoopWithMouse();
    }
}

inline void EditorSceneApplication::ShowTab(int tab)
{
    FindWindow<wxNotebook>(GetFrame())->SetSelection(tab);
    SettlePanels();
}

// The clip of MakeAnimatedNode in the Animation panel, its first key between two notches of the timeline.
inline void EditorSceneApplication::ShowClipToEdit()
{
    MakeAnimatedNode();
    Editor::AnimationEditing::MoveKey(GetTrack(), 0, 0.004f);
    NotifyComponentsChanged("Make Clip");
    ShowTab(1);
}

inline wxButton& EditorSceneApplication::GetClipButton(const wxString& label)
{
    return GetControl<wxButton, Editor::AnimationPanel>([&](const wxButton& b) { return b.GetLabel() == label; });
}

inline void EditorSceneApplication::SendMouse(wxWindow& window, wxEventType type, const wxPoint& point)
{
    wxMouseEvent mouse(type);
    mouse.SetPosition(point);
    mouse.SetLeftDown(type == wxEVT_LEFT_DOWN || type == wxEVT_MOTION);
    window.ProcessWindowEvent(mouse);
}

inline void EditorSceneApplication::SendMouseToKeys(wxEventType type, int x)
{
    auto& timeline = GetControl<Editor::TimelineCtrl, Editor::AnimationPanel>();
    SendMouse(timeline, type, wxPoint(x, timeline.GetClientSize().y * 3 / 4));
}

// Clicks the first key of the track, which selects it. Returns where it is.
inline int EditorSceneApplication::ClickFirstKey()
{
    for (int x = 0;; ++x)
    {
        assert(x < 40);
        SendMouseToKeys(wxEVT_LEFT_DOWN, x);
        SendMouseToKeys(wxEVT_LEFT_UP, x);
        if (GetClipButton("Delete Key").IsEnabled())
        {
            return x;
        }
    }
}

inline int EditorSceneApplication::PressKeyAndDrag(int pixels)
{
    const int x = ClickFirstKey();
    SendMouseToKeys(wxEVT_LEFT_DOWN, x);
    for (int i = 1; i <= 5; ++i)
    {
        SendMouseToKeys(wxEVT_MOTION, x + pixels * i / 5);
    }
    return x + pixels;
}

inline void EditorSceneApplication::CheckUndoKeyDrag()
{
    ShowClipToEdit();
    const int x = PressKeyAndDrag(100);
    const float moved = GetTrack().GetKeyTime(0);
    assert(moved > 0.05f && GetUndoName() == "Make Clip");
    assert(!Undo() && GetStatusText() == "Can't undo while dragging" && GetTrack().GetKeyTime(0) == moved);
    SendMouseToKeys(wxEVT_LEFT_UP, x);
    assert(GetUndoName() == "Move Key");
    SettlePanels();
    PressUndo();
    assert(GetTrack().GetKeyTime(0) == 0.004f && GetUndoName() == "Make Clip" && GetRedoName() == "Move Key");
    SettlePanels();
    PressRedo();
    assert(GetTrack().GetKeyTime(0) == moved);
}

// The key that is second again after Undo isn't the one the user moved: Delete Key must not take it.
inline void EditorSceneApplication::CheckUndoKeyPastAnother()
{
    ShowClipToEdit();
    auto& timeline = GetControl<Editor::TimelineCtrl, Editor::AnimationPanel>();
    const int x = PressKeyAndDrag(timeline.GetClientSize().x - 30);
    SendMouseToKeys(wxEVT_LEFT_UP, x);
    assert(GetKeyX(0) == 5 && GetKeyX(1) == 3 && GetClipButton("Delete Key").IsEnabled());
    SettlePanels();
    assert(GetClipButton("Delete Key").IsEnabled());
    PressUndo();
    assert(GetKeyX(0) == 3 && GetKeyX(1) == 5);
    SettlePanels();
    assert(!GetClipButton("Delete Key").IsEnabled());
}

// Windows sends a move without one after a press, and the time of the pixel isn't quite the one of the key.
inline void EditorSceneApplication::CheckKeyDraggedNowhere()
{
    ShowClipToEdit();
    const int x = ClickFirstKey();
    for (const int turn : {0, 50})
    {
        SendMouseToKeys(wxEVT_LEFT_DOWN, x);
        SendMouseToKeys(wxEVT_MOTION, x + turn);
        SendMouseToKeys(wxEVT_MOTION, x);
        SendMouseToKeys(wxEVT_LEFT_UP, x);
        assert(GetTrack().GetKeyTime(0) == 0.004f && GetUndoName() == "Make Clip");
    }
}

// A key grabbed by the second press of a double click is dragged like after any press.
inline void EditorSceneApplication::CheckDoubleClickDragsKey()
{
    ShowClipToEdit();
    const int x = ClickFirstKey();
    auto& timeline = GetControl<Editor::TimelineCtrl, Editor::AnimationPanel>();
    SendMouse(timeline, wxEVT_LEFT_DCLICK, wxPoint(x, timeline.GetClientSize().y * 3 / 4));
    SendMouseToKeys(wxEVT_MOTION, x + 100);
    SendMouseToKeys(wxEVT_LEFT_UP, x + 100);
    assert(GetTrack().GetKeyTime(0) > 0.05f && GetUndoName() == "Move Key");
}

// What ends the drag of a key other than the button.
inline void EditorSceneApplication::CheckInterruptedKeyDrag()
{
    ShowClipToEdit();
    PressKeyAndDrag(50);
    auto& timeline = GetControl<Editor::TimelineCtrl, Editor::AnimationPanel>();
    wxMouseCaptureLostEvent lost(timeline.GetId());
    timeline.ProcessWindowEvent(lost);
    assert(GetUndoName() == "Move Key");
    SettlePanels();

    // Ctrl+N with the button still down, and the close button
    ShowClipToEdit();
    assert(ExportScene(GetFile()) && !IsSceneChanged());
    PressKeyAndDrag(50);
    assert(AsksBeforeNewScene() && GetUndoName() == "Move Key");
    ShowClipToEdit();
    assert(ExportScene(GetFile()) && !IsSceneChanged());
    std::filesystem::remove(GetFile());
    PressKeyAndDrag(50);
    mAnswers->Answer = false;
    GetFrame()->Close();
    assert(!mAnswers->CheckShouldClose() && GetUndoName() == "Move Key");
}

// The node holds the pose while the key is changed: Undo gives the key its value back, and the node its own.
inline void EditorSceneApplication::CheckUndoAddKey()
{
    ShowClipToEdit();
    ClickFirstKey();
    SettlePanels();
    assert(IsAt(*mAnimated, 3));
    GetTransform(*mAnimated).SetPosition({42, 0, 0});
    NotifyComponentsChanged("Move Pose");
    assert(GetUndoName() == "Make Clip");
    PressButton<Editor::AnimationPanel>("Add Key");
    assert(GetUndoName() == "Add Key" && GetKeyX(0) == 42 && GetTrack().GetKeyCount() == 2);
    PressUndo();
    assert(GetKeyX(0) == 3 && IsAt(*mAnimated, 100) && GetUndoName() == "Make Clip");
    SettlePanels();
    PressRedo();
    assert(GetKeyX(0) == 42 && IsAt(*mAnimated, 100));
}

inline wxSpinCtrlDouble& EditorSceneApplication::GetLengthField()
{
    return GetControl<wxSpinCtrlDouble, Editor::AnimationPanel>([](const wxSpinCtrlDouble& field) {
        return field.GetToolTipText().StartsWith("Length");
    });
}

inline void EditorSceneApplication::CheckUndoClipLength()
{
    ShowClipToEdit();
    const CoreEngine::AnimationClip& clip = *GetController().GetClips().front();
    wxSpinCtrlDouble& field = GetLengthField();
    auto* text = FindWindow<wxTextCtrl>(&field);
    text->SetFocus();
    for (int notch = 1; notch <= 5; ++notch)
    {
        wxKeyEvent up(wxEVT_CHAR);
        up.m_keyCode = WXK_UP;
        text->ProcessWindowEvent(up);
    }
    assert(clip.GetLength() == 0.5f && GetUndoName() == "Set Clip Length");
    PressUndo(); // With the focus still in the field
    assert(clip.GetLength() == 0 && GetUndoName() == "Make Clip");
    SettlePanels();
    assert(field.GetValue() == 0);
}

inline void EditorSceneApplication::CheckUndoShownClip()
{
    ShowClipToEdit();
    PanelAnswers answers;
    answers.Text = "Walk";
    PressButton<Editor::AnimationPanel>("New");
    SettlePanels();
    assert(GetShownClip() == "Walk" && GetUndoName() == "New Clip" && !GetClipButton("Add Key").IsEnabled());
    PressButton<Editor::AnimationPanel>("Preview");
    PressUndo();
    SettlePanels();
    assert(GetShownClip() == "Idle" && GetController().GetClips().size() == 1);
    PressButton<Editor::AnimationPanel>("Preview");
    SettlePanels();
    assert(!IsAt(*mAnimated, 100));
    PressButton<Editor::AnimationPanel>("Stop");
    assert(IsAt(*mAnimated, 100));
    PressButton<Editor::AnimationPanel>("Add Key");
    assert(GetUndoName() == "Add Key" && GetTrack().GetKeyCount() == 3);
}

// One edit made through the panels: a step with this name, which Undo and Redo take back and make again.
inline void EditorSceneApplication::CheckStep(const std::string& name, const std::function<void()>& edit)
{
    SettlePanels();
    const auto before = Editor::ControllerRecord::Capture(GetController(), nullptr);
    edit();
    const auto after = Editor::ControllerRecord::Capture(GetController(), nullptr);
    assert(GetUndoName() == name && !before->Matches(GetController()));
    SettlePanels();
    PressUndo();
    assert(GetRedoName() == name && before->Matches(GetController()));
    SettlePanels();
    PressRedo();
    assert(GetUndoName() == name && after->Matches(GetController()));
    SettlePanels();
}

inline void EditorSceneApplication::Choose(wxChoice& choice, int item)
{
    choice.SetSelection(item);
    wxCommandEvent chosen(wxEVT_CHOICE, choice.GetId());
    chosen.SetInt(item);
    chosen.SetEventObject(&choice);
    choice.ProcessWindowEvent(chosen);
}

inline wxChoice& EditorSceneApplication::GetChoiceWith(const wxString& item)
{
    return GetControl<wxChoice, Editor::AnimationPanel>([&](const wxChoice& choice) {
        return choice.FindString(item) != wxNOT_FOUND;
    });
}

inline void EditorSceneApplication::CheckUndoClipSteps()
{
    ShowClipToEdit();
    PanelAnswers answers;
    const auto press = [&answers](const wxString& label, const wxString& text = "", const wxString& item = "") {
        return [&answers, label, text, item]() {
            answers.Text = text;
            answers.Item = item;
            PressButton<Editor::AnimationPanel>(label);
        };
    };
    CheckStep("Set Clip Wrap Mode", []() { Choose(GetChoiceWith("Ping Pong"), 2); });
    CheckStep("Set Key Interpolation", []() {
        ClickFirstKey();
        Choose(GetChoiceWith("Step"), 0);
    });
    CheckStep("Delete Key", [&]() {
        ClickFirstKey();
        press("Delete Key")();
    });
    CheckStep("Add Key", press("Add Key"));
#ifdef __WXMSW__ // PanelAnswers can't answer a popup menu elsewhere
    CheckStep("Add Track", press("Add Track", "", "Transform.Scale"));
    CheckStep("Remove Track", press("Remove Track"));
#endif
    CheckStep("Rename Clip", press("Rename", "Run"));
    CheckStep("New Clip", press("New", "Walk"));
    CheckStep("Delete Clip", press("Delete"));
}
