#pragma once
#include "EditorSceneApplication.hpp"

// Alt + left drag on empty space pans the state machine graph. A plain drag there does not, and a drag that starts
// on a box moves the box, with Alt too.
inline void EditorSceneApplication::CheckGraphPan()
{
    Select(mAnimated);
    ShowTab(0);
    auto* graph = FindWindow<Editor::AnimatorGraphCtrl>(GetFrame());
    const auto controller = mAnimated->GetComponent<CoreEngine::AnimatorComponent>()->GetController();
    const glm::vec2 corner = Editor::AnimatorGraphLayout().GetStatePosition(controller, 0) + glm::vec2(5, 5);
    const wxPoint box(static_cast<int>(corner.x), static_cast<int>(corner.y));
    // Below the boxes, also after a pan to the side: the graph is only some 130 pixels high on GTK
    const wxPoint empty(graph->GetClientSize().x - 20, box.y + 50);

    const auto send = [graph](wxEventType type, const wxPoint& point, bool alt) {
        wxMouseEvent mouse(type);
        mouse.SetPosition(point);
        mouse.SetLeftDown(type != wxEVT_LEFT_UP);
        mouse.SetAltDown(alt);
        graph->ProcessWindowEvent(mouse);
    };
    const auto drag =
        [&send](const wxPoint& from, const wxPoint& by, bool alt, wxEventType press = wxEVT_LEFT_DOWN) {
            send(press, from, alt);
            send(wxEVT_MOTION, from + by, alt);
            send(wxEVT_LEFT_UP, from + by, alt);
        };
    const auto isStateAt = [graph, &send](const wxPoint& point) {
        send(wxEVT_LEFT_DOWN, point, false);
        send(wxEVT_LEFT_UP, point, false);
        return graph->GetSelection().Kind == Editor::AnimatorGraphSelectionKind::State;
    };

    const wxPoint pan(300, 0);
    assert(isStateAt(box));
    drag(empty, -pan, false);
    assert(isStateAt(box));

    drag(empty, pan, true);
    assert(graph->GetSelection().Kind == Editor::AnimatorGraphSelectionKind::State); // Panning selects nothing
    assert(isStateAt(box + pan) && !isStateAt(box));
    // The second press of a double click starts a drag too
    drag(empty, -pan, true, wxEVT_LEFT_DCLICK);
    assert(isStateAt(box));

    const wxPoint down(0, 80);
    drag(box, down, true);
    assert(isStateAt(box + down) && !isStateAt(box));
    drag(box + down, -down, false);
    assert(isStateAt(box));

    // A release ends only the pan that its own button began
    send(wxEVT_MIDDLE_DOWN, empty, false);
    send(wxEVT_LEFT_DOWN, empty, false);
    send(wxEVT_LEFT_UP, empty, false);
    send(wxEVT_MOTION, empty + pan, false);
    send(wxEVT_MIDDLE_UP, empty + pan, false);
    assert(isStateAt(box + pan));
    send(wxEVT_LEFT_DOWN, empty, true);
    send(wxEVT_MIDDLE_DOWN, empty, true);
    send(wxEVT_MIDDLE_UP, empty, true);
    send(wxEVT_MOTION, empty - pan, true);
    send(wxEVT_LEFT_UP, empty - pan, true);
    assert(isStateAt(box));

    // One capture serves both buttons: a press on a box while the middle button pans takes no second one
    send(wxEVT_MIDDLE_DOWN, empty, false);
    send(wxEVT_LEFT_DOWN, box, false);
    send(wxEVT_LEFT_UP, box, false);
    assert(graph->HasCapture()); // The middle button still pans
    send(wxEVT_MIDDLE_UP, empty, false);
    assert(!graph->HasCapture());
}

// A joint is data that nothing turns off, so the Inspector gives it no Enabled box
inline void EditorSceneApplication::CheckNoEnabledBoxForJoint()
{
    NewScene();
    CoreEngine::Node* node = CreateNode(Editor::NodePreset::Cube, nullptr);
    node->AddComponent<CoreEngine::JointComponent>()->AddBinding({std::make_shared<CoreEngine::Skin>(), 0});
    NotifyComponentsChanged();
    Select(node);
    SettlePanels();

    const wxPropertyGrid& grid = *GetInspectorField("Skin 1").GetGrid();
    const wxPGProperty* joint = grid.GetPropertyByName("Category.Joint");
    assert(joint && joint->GetChildCount() == 1);
    const wxPGProperty* transform = grid.GetPropertyByName("Category.Transform");
    assert(transform && transform->Item(0)->GetLabel() == "Enabled");
}

inline Editor::AnimatorGraphCtrl& EditorSceneApplication::GetGraph()
{
    return GetControl<Editor::AnimatorGraphCtrl, Editor::AnimatorPanel>();
}

inline void EditorSceneApplication::ClickGraph(const wxPoint& point)
{
    SendMouse(GetGraph(), wxEVT_LEFT_DOWN, point);
    SendMouse(GetGraph(), wxEVT_LEFT_UP, point);
}

inline void EditorSceneApplication::ChooseOnGraph(const wxPoint& point, const wxString& item)
{
    PanelAnswers answers;
    answers.Item = item;
    SendMouse(GetGraph(), wxEVT_RIGHT_DOWN, point);
    assert(answers.Item.empty());
}

inline void EditorSceneApplication::PressDeleteOnGraph()
{
    wxKeyEvent key(wxEVT_KEY_DOWN);
    key.m_keyCode = WXK_DELETE;
    GetGraph().ProcessWindowEvent(key);
}

// The name of the state selected on the graph, empty when none is.
inline std::string EditorSceneApplication::GetSelectedState() const
{
    const Editor::AnimatorGraphSelection& selection = GetGraph().GetSelection();
    const CoreEngine::AnimatorState* state = GetController().GetState(selection.State);
    return selection.Kind == Editor::AnimatorGraphSelectionKind::State && state != nullptr ? state->Name : "";
}

// The state machine of MakeAnimatedNode in the Animator panel.
inline void EditorSceneApplication::ShowStatesToEdit()
{
    MakeAnimatedNode();
    ShowTab(0);
}

inline void EditorSceneApplication::CheckUndoSelectedState()
{
#ifdef __WXMSW__
    ShowStatesToEdit();
    ChooseOnGraph(GetPlace(1), "Create State");
    assert(GetUndoName() == "Create State" && GetSelectedState() == "State");
    PressUndo();
    SettlePanels();
    assert(GetGraph().GetSelection().Kind == Editor::AnimatorGraphSelectionKind::None);
    assert(GetController().GetStates().size() == 1 && GetController().GetClips().size() == 1);
    ClickGraph(GetPlace(1));
    assert(GetGraph().GetSelection().Kind == Editor::AnimatorGraphSelectionKind::None);
    PressRedo();
    SettlePanels();
    ClickGraph(GetPlace(1));
    assert(GetSelectedState() == "State");
#endif
}

// A state that comes back before the selected one doesn't take the selection.
inline void EditorSceneApplication::CheckSelectionFollowsState()
{
#ifdef __WXMSW__
    ShowStatesToEdit();
    ChooseOnGraph(GetPlace(0), "Create State");
    ChooseOnGraph(GetPlace(2), "Create State");
    SettlePanels();
    const std::string last = GetSelectedState();
    ClickGraph(GetPlace(0));
    assert(GetSelectedState() == "State");
    PressDeleteOnGraph();
    assert(GetUndoName() == "Delete State");
    ClickGraph(GetPlace(2));
    SettlePanels();
    assert(GetSelectedState() == last);
    PressUndo();
    SettlePanels();
    assert(GetController().GetStates().size() == 3 && GetSelectedState() == last);
    PressRedo();
    SettlePanels();
    assert(GetController().GetStates().size() == 2 && GetSelectedState() == last);
#endif
}

// The box that follows the mouse stays the one that was pressed.
inline void EditorSceneApplication::CheckUndoWhileDraggingState()
{
#ifdef __WXMSW__
    ShowStatesToEdit();
    ChooseOnGraph(GetPlace(0), "Create State");
    ChooseOnGraph(GetPlace(2), "Create State");
    ClickGraph(GetPlace(0));
    PressDeleteOnGraph();
    SettlePanels();
    SendMouse(GetGraph(), wxEVT_LEFT_DOWN, GetPlace(2));
    const std::string dragged = GetSelectedState();
    PressUndo();
    SettlePanels();
    SendMouse(GetGraph(), wxEVT_MOTION, GetPlace(1));
    SendMouse(GetGraph(), wxEVT_LEFT_UP, GetPlace(1));
    ClickGraph(GetPlace(0));
    assert(GetSelectedState() == "State" && dragged != "State");
    ClickGraph(GetPlace(1) + wxPoint(0, 12));
    assert(GetSelectedState() == dragged);
#endif
}

// "Make Transition" waits for the target while Undo changes the states.
inline void EditorSceneApplication::CheckUndoWhileLinking()
{
#ifdef __WXMSW__
    ShowStatesToEdit();
    ChooseOnGraph(GetPlace(0), "Create State");
    ChooseOnGraph(GetPlace(2), "Create State");
    ClickGraph(GetPlace(0));
    PressDeleteOnGraph();
    SettlePanels();
    ChooseOnGraph(GetPlace(2), "Make Transition");
    PressUndo(); // The state comes back before the one the arrow starts at
    SettlePanels();
    ClickGraph(GetIdlePlace());
    assert(GetUndoName() == "Create Transition" && GetController().GetStates()[2].Transitions.size() == 1);
    assert(GetGraph().GetSelection().Kind == Editor::AnimatorGraphSelectionKind::Transition);
    SettlePanels();
    PressUndo();
    SettlePanels();
    assert(GetGraph().GetSelection().Kind == Editor::AnimatorGraphSelectionKind::None);
    PressRedo();
    SettlePanels();

    ChooseOnGraph(GetPlace(2), "Make Transition");
    PressUndo(); // Of the transition,
    PressUndo(); // and of the state it starts at
    SettlePanels();
    assert(GetController().GetStates().size() == 2);
    ClickGraph(GetIdlePlace()); // Only selects
    assert(GetSelectedState() == "Idle" && GetRedoName() == "Create State");
#endif
}

// The index of the state the selected transition leads to, NoIndex when no transition is selected
inline size_t EditorSceneApplication::GetSelectedTarget() const
{
    const Editor::AnimatorGraphSelection& selection = GetGraph().GetSelection();
    if (selection.Kind != Editor::AnimatorGraphSelectionKind::Transition)
    {
        return CoreEngine::AnimatorController::NoIndex;
    }
    return Editor::AnimationEditing::FindTransition(GetController(), selection.State, selection.Transition)
        ->TargetState;
}

// Clicks the arrow from the first state to the state made at GetPlace(place).
inline void EditorSceneApplication::ClickArrow(int place, size_t target) const
{
    const wxPoint middle = (GetIdlePlace() + GetPlace(place)) / 2;
    for (int offset = -24; offset <= 24; offset += 3)
    {
        ClickGraph(middle + wxPoint(0, offset));
        if (GetSelectedTarget() == target)
        {
            return;
        }
    }
    assert(false && "No arrow there");
}

// A transition that comes back before the selected one doesn't take the selection.
inline void EditorSceneApplication::CheckSelectionFollowsTransition()
{
#ifdef __WXMSW__
    ShowStatesToEdit();
    ChooseOnGraph(GetPlace(1), "Create State");
    ChooseOnGraph(GetPlace(4), "Create State");
    SettlePanels();
    for (const int place : {1, 4})
    {
        ChooseOnGraph(GetIdlePlace(), "Make Transition");
        ClickGraph(GetPlace(place));
        SettlePanels();
    }
    ClickArrow(1, 1);
    PressDeleteOnGraph();
    SettlePanels();
    ClickArrow(4, 2);
    SettlePanels();
    PressUndo();
    SettlePanels();
    assert(GetController().GetStates()[0].Transitions.size() == 2 && GetSelectedTarget() == 2);
    PressRedo();
    SettlePanels();
    assert(GetController().GetStates()[0].Transitions.size() == 1 && GetSelectedTarget() == 2);
#endif
}

// The same for a track of the Animation panel. A track whose path changes keeps the selection too.
inline void EditorSceneApplication::CheckSelectionFollowsTrack()
{
    MakeAnimatedNode();
    ShowTab(1);
    GetController().GetClips().front()->AddTrack<glm::vec3>("", "Transform.Scale");
    NotifyComponentsChanged("Add Scale Track");
    RefreshInspector();
    SettlePanels();
    auto* tracks = FindWindow<wxListBox>(FindWindow<Editor::AnimationPanel>(GetFrame()));
    assert(tracks->GetCount() == 2 && tracks->GetSelection() == 0);
    PressButton<Editor::AnimationPanel>("Remove Track");
    SettlePanels();
    assert(tracks->GetCount() == 1 && tracks->GetStringSelection().Contains("Scale"));
    PressUndo();
    SettlePanels();
    assert(tracks->GetCount() == 2 && tracks->GetStringSelection().Contains("Scale"));

    CoreEngine::AnimationClip& clip = *GetController().GetClips().front();
    assert(clip.SetTrackPath(clip.GetTracks()[1].get(), "Gone"));
    NotifyComponentsChanged("Move Track");
    RefreshInspector();
    SettlePanels();
    assert(tracks->GetSelection() == 1);
    PressUndo();
    SettlePanels();
    assert(tracks->GetSelection() == 1);
#ifdef __WXMSW__ // PanelAnswers can't answer a popup menu elsewhere
    PanelAnswers answers;
    answers.Item = "Transform.Rotation";
    PressButton<Editor::AnimationPanel>("Add Track");
    SettlePanels();
    assert(tracks->GetCount() == 3 && tracks->GetStringSelection().Contains("Rotation"));
#endif
}

// Types value into a spin field of the Animation panel and presses Enter, without leaving the field.
inline void EditorSceneApplication::EnterInSpin(bool hasTooltip, const wxString& value)
{
    auto* spin = FindWindow<wxSpinCtrlDouble>(
        FindWindow<Editor::AnimationPanel>(GetFrame()),
        [hasTooltip](const wxSpinCtrlDouble& s) { return s.GetToolTipText().empty() != hasTooltip; }
    );
    auto* text = FindWindow<wxTextCtrl>(spin);
    assert(text != nullptr);
    text->ChangeValue(value);
    text->MarkDirty(); // Typed: a value only set isn't read back
#ifdef __WXMSW__
    text->MSWWindowProc(WM_CHAR, VK_RETURN, 0); // As the key does: an event would skip the style that decides
#endif
}

// Enter writes what was typed into Length and Time, as leaving the field does.
inline void EditorSceneApplication::CheckEnterInSpinFields()
{
#ifdef __WXMSW__ // Only there can the test press a key in a native text field
    MakeAnimatedNode();
    ShowTab(1);
    EnterInSpin(true, "3.50"); // Length: the one with a tooltip
    SettlePanels();
    assert(GetController().GetClips().front()->GetLength() == 3.5f && GetUndoName() == "Set Clip Length");
    EnterInSpin(false, "0.50");
    SettlePanels();
    assert(IsAt(*mAnimated, 4)); // Halfway from 3 to 5
    PressButton<Editor::AnimationPanel>("Stop");
#endif
}

inline void EditorSceneApplication::ChangeSelectionField(const wxString& label, const wxVariant& value)
{
    const wxPropertyGrid* grid = nullptr;
    for (wxWindow* child : FindWindow<Editor::AnimatorGraphCtrl>(GetFrame())->GetParent()->GetChildren())
    {
        grid = dynamic_cast<wxPropertyGrid*>(child) != nullptr ? dynamic_cast<wxPropertyGrid*>(child) : grid;
    }
    assert(grid); // The last one, which shows the selection
    wxPropertyGridConstIterator field = grid->GetIterator();
    while (!field.AtEnd() && (*field)->GetLabel() != label)
    {
        ++field;
    }
    assert(!field.AtEnd());
    const_cast<wxPropertyGrid*>(grid)->ChangePropertyValue(*field, value);
}

inline void EditorSceneApplication::CheckUndoStateSteps()
{
#ifdef __WXMSW__
    ShowStatesToEdit();
    PanelAnswers answers;
    const auto press = [&answers](const wxString& label, const wxString& text = "", const wxString& item = "") {
        return [&answers, label, text, item]() {
            answers.Text = text;
            answers.Item = item;
            PressButton<Editor::AnimatorPanel>(label);
        };
    };
    CheckStep("Add Parameter", press("Add", "Pace", "Float"));
    CheckStep("Rename Parameter", press("Rename", "Speed", "Pace"));
    CheckStep("Create State", []() { ChooseOnGraph(GetPlace(1), "Create State"); });
    CheckStep("Set Default State", []() { ChooseOnGraph(GetPlace(1), "Set as Default State"); });
    CheckStep("Change Speed", [this]() {
        ClickGraph(GetPlace(1));
        SettlePanels();
        ChangeSelectionField("Speed", wxVariant(2.0));
        SettlePanels();
        ChangeSelectionField("Speed", wxVariant(3.0)); // The next notch
    });
    // The same field of two states: two steps
    for (const wxPoint& state : {GetPlace(1), GetIdlePlace()})
    {
        ClickGraph(state);
        SettlePanels();
        ChangeSelectionField("Speed", wxVariant(4.0));
        SettlePanels();
    }
    PressUndo();
    assert(GetController().GetStates()[0].Speed == 1 && GetController().GetStates()[1].Speed == 4);
    SettlePanels();
    const auto link = []() {
        ChooseOnGraph(GetPlace(1), "Make Transition");
        ClickGraph(GetIdlePlace());
    };
    CheckStep("Create Transition", link);
    const auto selectArrow = [this]() {
        ClickGraph((GetPlace(1) + GetIdlePlace()) / 2 - wxPoint(0, 6)); // Arrows run beside the line of the centers
        SettlePanels();
        assert(GetGraph().GetSelection().Kind == Editor::AnimatorGraphSelectionKind::Transition);
    };
    CheckStep("Change Has Exit Time", [&]() {
        selectArrow();
        ChangeSelectionField("Has Exit Time", wxVariant(false));
    });
    CheckStep("Add Condition", [&]() {
        selectArrow();
        press("Add Condition")();
    });
    CheckStep("Remove Condition", [&]() {
        selectArrow();
        press("Remove Condition")();
    });
    CheckStep("Delete Transition", [&]() {
        selectArrow();
        PressDeleteOnGraph();
    });
    CheckStep("Delete State", []() {
        ClickGraph(GetPlace(1));
        PressDeleteOnGraph();
    });
    CheckStep("Remove Parameter", press("Remove", "", "Speed"));
#endif
}

// Changed one right after the other: a step each.
inline void EditorSceneApplication::CheckUndoSameFieldOfTwoAnimators()
{
    ShowStatesToEdit();
    Editor::AnimationEditing::AddDefaultAnimator(*mOther);
    NotifyComponentsChanged("Add Animator");
    for (CoreEngine::Node* node : {mAnimated, mOther})
    {
        Select(node);
        SettlePanels();
        ClickGraph(GetIdlePlace());
        SettlePanels();
        ChangeSelectionField("Speed", wxVariant(4.0));
        SettlePanels();
    }
    const auto& edited = mOther->GetComponent<CoreEngine::AnimatorComponent>()->GetController();
    assert(GetController().GetStates()[0].Speed == 4 && edited->GetStates()[0].Speed == 4);
    PressUndo();
    assert(GetController().GetStates()[0].Speed == 4 && edited->GetStates()[0].Speed == 1);
    SettlePanels();
}

inline std::string EditorSceneApplication::GetFile()
{
    return (std::filesystem::temp_directory_path() / "input_processor_scene.glb").string();
}

inline const CoreEngine::Node* EditorSceneApplication::FindDescendant(const CoreEngine::Node& node, const std::string& name)
{
    for (const Unique<CoreEngine::Node>& child : node.GetChildren())
    {
        const CoreEngine::Node* found = child->GetName() == name ? child.get() : FindDescendant(*child, name);
        if (found != nullptr)
        {
            return found;
        }
    }
    return nullptr;
}
