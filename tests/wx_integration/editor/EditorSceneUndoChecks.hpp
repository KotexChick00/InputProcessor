#pragma once
#include "EditorSceneApplication.hpp"

inline const wxMenuItem& EditorSceneApplication::GetHistoryItem(int id)
{
    const wxMenuItem* item = GetFrame()->GetMenuBar()->FindItem(id);
    assert(item && item->IsEnabled()); // A disabled item would keep its keys from the text fields
    return *item;
}

inline std::string EditorSceneApplication::GetStepName(int id, const std::string& command)
{
    const std::string label = GetHistoryItem(id).GetItemLabelText().utf8_string();
    assert(label.starts_with(command));
    return label == command ? "" : label.substr(command.size() + 1);
}

inline void EditorSceneApplication::SendCommand(int id)
{
    wxCommandEvent event(wxEVT_MENU, id);
    GetFrame()->ProcessWindowEvent(event);
}

// The history holds 100 steps: after 100 more, undone again, there is nothing to undo and the animator stays.
inline void EditorSceneApplication::ForgetAnimatorSteps()
{
    for (size_t i = 0; i < Editor::HistoryStack::MaxSteps; ++i)
    {
        assert(RenameNode(mOther, i % 2 == 0 ? "Odd" : "Even"));
    }
    for (size_t i = 0; i < Editor::HistoryStack::MaxSteps; ++i)
    {
        PressUndo();
    }
    assert(GetUndoName().empty() && mAnimated->GetComponent<CoreEngine::AnimatorComponent>() != nullptr);
}

// Undo and Redo with nothing to do change nothing, so what is being watched goes on.
inline void EditorSceneApplication::CheckUndoWithNothingKeepsPreview()
{
    assert(!IsAt(*mAnimated, 100));
    PressUndo();
    assert(GetStatusText() == "Nothing to undo" && !IsAt(*mAnimated, 100));
    assert(RenameNode(mOther, "Other")); // Clears what there was to redo
    PressRedo();
    assert(GetStatusText() == "Nothing to redo" && !IsAt(*mAnimated, 100));
    PressButton<Editor::AnimationPanel>("Stop");
}

inline void EditorSceneApplication::CheckUndoNodes()
{
    NewScene();
    const CoreEngine::Node& root = *GetSceneRoot();
    CoreEngine::Node* box = CreateNode(Editor::NodePreset::Empty, nullptr);
    CoreEngine::Node* cube = CreateNode(Editor::NodePreset::Cube, nullptr);
    GetTransform(*cube).SetPosition({3, 0, 0});
    NotifyComponentsChanged("Place Cube");
    assert(RenameNode(cube, "Dice") && ReparentNode(cube, box));
    DeleteNode(box);
    assert(root.GetChildCount() == 0 && GetUndoName() == "Delete Empty" && GetRedoName().empty());

    PressUndo();
    box = root.FindChild("Empty");
    assert(box && GetSelected() == box && GetStatusText() == "Undid 'Delete Empty'");
    assert(box->FindChild("Dice") && IsAt(*box->FindChild("Dice"), 3));
    assert(GetUndoName() == "Move Dice" && GetRedoName() == "Delete Empty");
    PressUndo();
    assert(root.FindChild("Dice") && box->GetChildCount() == 0);
    assert(GetSelected() == box); // No node came back: still the one the user looks at
    PressUndo();
    assert(root.FindChild("Cube") && IsAt(*root.FindChild("Cube"), 3));
    PressUndo();
    assert(!IsAt(*root.FindChild("Cube"), 3));
    PressUndo();
    assert(root.GetChildCount() == 1 && GetSelected() == box);
    PressUndo();
    assert(root.GetChildCount() == 0 && GetSelected() == nullptr && !IsSceneChanged());
    assert(GetUndoName().empty() && !Undo() && GetStatusText() == "Nothing to undo");

    for (const std::string step :
         {"Create Empty", "Create Cube", "Place Cube", "Rename Cube", "Move Dice", "Delete Empty"})
    {
        assert(GetRedoName() == step);
        PressRedo();
        assert(GetStatusText() == "Redid '" + step + "'" && GetUndoName() == step && IsSceneChanged());
        assert(step != "Create Cube" || GetSelected() == root.FindChild("Cube"));
    }
    assert(root.GetChildCount() == 0);
    assert(GetRedoName().empty() && !Redo() && GetStatusText() == "Nothing to redo");
}

// A name may hold what a menu gives a meaning to.
inline void EditorSceneApplication::CheckUndoMenuLabels()
{
    NewScene();
    CoreEngine::Node* node = CreateNode(Editor::NodePreset::Empty, nullptr);
    assert(RenameNode(node, "Salt & Pepper\tCtrl+N"));
    const CoreEngine::Node* gone = node;
    DeleteNode(node);
    assert(!ContainsNode(gone)); // A panel may ask about a node that is no more
    assert(GetUndoName() == "Delete Salt & Pepper Ctrl+N");
    const std::unique_ptr<wxAcceleratorEntry> undo(GetHistoryItem(wxID_UNDO).GetAccel());
    assert(undo && undo->GetFlags() == wxACCEL_CTRL && undo->GetKeyCode() == 'Z');
    PressUndo();
    const std::unique_ptr<wxAcceleratorEntry> redo(GetHistoryItem(wxID_REDO).GetAccel());
    assert(redo && redo->GetFlags() == wxACCEL_CTRL && redo->GetKeyCode() == 'Y');
}

// A drag of many frames is one step, made when the button is let go.
inline void EditorSceneApplication::CheckUndoGizmoDrag()
{
    for (const Editor::GizmoMode mode : {Editor::GizmoMode::Translate, Editor::GizmoMode::Scale})
    {
        const bool moves = mode == Editor::GizmoMode::Translate;
        SetGizmoMode(mode);
        NewScene(true);
        CoreEngine::Node& cube = *GetSceneRoot()->FindChild("Cube");
        const auto read = [&cube, moves]() {
            return moves ? GetTransform(cube).GetPosition().x : GetTransform(cube).GetScale().x;
        };
        const float before = read();
        const glm::vec2 arrow = PressArrow(cube);
        for (int i = 1; i <= 5; ++i)
        {
            MoveMouse(arrow + glm::vec2(8 * i, 0));
            assert(GetUndoName().empty());
        }
        ReleaseMouse();
        const float after = read();
        assert(after > before + 0.1f && GetUndoName() == (moves ? "Translate Cube" : "Scale Cube"));
        PressUndo();
        assert(read() == before && GetUndoName().empty() && !IsSceneChanged());
        PressRedo();
        assert(read() == after);
    }
    SetGizmoMode(Editor::GizmoMode::Translate);
}

// Also for a node whose place in the world is rounded: below a turned and stretched parent.
inline void EditorSceneApplication::CheckClickOnGizmoIsNoStep()
{
    NewScene();
    CoreEngine::Node* parent = CreateNode(Editor::NodePreset::Empty, nullptr);
    GetTransform(*parent).SetPosition({0.1f, 0.7f, -0.3f});
    GetTransform(*parent).SetRotationEuler({0.3f, 1.1f, -0.7f});
    GetTransform(*parent).SetScale({1.7f, 0.6f, 1.3f});
    const CoreEngine::Node* cube = CreateNode(Editor::NodePreset::Cube, parent);
    GetTransform(*cube).SetPosition({0.123f, 0.456f, 0.789f});
    NotifyComponentsChanged("Place Cube");
    for (const Editor::GizmoMode mode : {Editor::GizmoMode::Translate, Editor::GizmoMode::Scale})
    {
        SetGizmoMode(mode);
        mAnswers->GetMouse().MoveTo(0, 0);
        const glm::vec3 center = GetTransform(*cube).GetWorldPosition();
        const CoreEngine::CameraComponent& camera = *CoreEngine::CameraManager::GetInstance().GetMainCamera();
        const float size = Editor::TransformGizmo::GetScreenScale(camera, center);
        const glm::vec3 axis = mode == Editor::GizmoMode::Translate
            ? glm::vec3(1, 0, 0)
            : glm::normalize(glm::vec3(GetTransform(*cube).GetWorldRotation() * glm::vec3(1, 0, 0)));
        glm::vec2 handle;
        assert(
            Editor::ViewportPicker::WorldToScreen(
                camera, center + axis * (0.7f * size), mAnswers->GetViewportSize(), handle
            )
        );
        mAnswers->GetMouse().MoveTo(handle.x, handle.y);
        mAnswers->GetMouse().NotifyButtonDown(CoreEngine::MouseButton::Button1);
        LoopWithMouse();
        assert(!Undo()); // It holds the handle
        LoopWithMouse();
        LoopWithMouse();
        ReleaseMouse();
        assert(GetSelected() == cube && GetUndoName() == "Place Cube");
    }
    SetGizmoMode(Editor::GizmoMode::Translate);
}

// What ends a drag other than the button: the step is made all the same.
inline void EditorSceneApplication::CheckInterruptedGizmoDrag()
{
    NewScene(true);
    CoreEngine::Node* cube = GetSceneRoot()->FindChild("Cube");
    MoveMouse(PressArrow(*cube) + glm::vec2(30, 0));
    auto* canvas = FindWindow<Editor::WxEditorViewportCanvas>(GetFrame());
    wxFocusEvent lost(wxEVT_KILL_FOCUS, canvas->GetId());
    canvas->ProcessWindowEvent(lost);
    LoopWithMouse();
    assert(GetUndoName() == "Translate Cube");

    // Ctrl+N with the button still down
    NewScene(true);
    cube = GetSceneRoot()->FindChild("Cube");
    MoveMouse(PressArrow(*cube) + glm::vec2(30, 0));
    assert(AsksBeforeNewScene() && GetUndoName() == "Translate Cube");
    ReleaseMouse();

    // The step has the name of the node that was moved
    NewScene(true);
    cube = GetSceneRoot()->FindChild("Cube");
    MoveMouse(PressArrow(*cube) + glm::vec2(30, 0));
    Select(GetSceneRoot()->FindChild("Sphere"));
    assert(GetUndoName() == "Translate Cube");
    ReleaseMouse();

    // A command of the menu is a step after it, not a part of it
    NewScene(true);
    cube = GetSceneRoot()->FindChild("Cube");
    MoveMouse(PressArrow(*cube) + glm::vec2(30, 0));
    const float held = GetTransform(*cube).GetPosition().x;
    ChooseMenu("Edit", "Delete (Del)");
    ReleaseMouse();
    PressUndo();
    cube = GetSceneRoot()->FindChild("Cube");
    assert(cube && GetTransform(*cube).GetPosition().x == held && GetUndoName() == "Translate Cube");

    // The close button
    NewScene(true);
    cube = GetSceneRoot()->FindChild("Cube");
    MoveMouse(PressArrow(*cube) + glm::vec2(30, 0));
    const int questions = mAnswers->Questions;
    mAnswers->Answer = false;
    GetFrame()->Close();
    assert(mAnswers->Questions == questions + 1 && !mAnswers->CheckShouldClose());
    assert(GetUndoName() == "Translate Cube");
    ReleaseMouse();
}

inline void EditorSceneApplication::CheckUndoRefusedWhileDragging()
{
    NewScene(true);
    CreateNode(Editor::NodePreset::Empty, nullptr);
    CoreEngine::Node& cube = *GetSceneRoot()->FindChild("Cube");
    const float before = GetTransform(cube).GetPosition().x;
    const glm::vec2 arrow = PressArrow(cube);
    MoveMouse(arrow + glm::vec2(20, 0));
    const float held = GetTransform(cube).GetPosition().x;
    PressUndo();
    assert(GetStatusText() == "Can't undo while dragging" && !Undo() && !Redo());
    assert(GetTransform(cube).GetPosition().x == held && GetUndoName() == "Create Empty");
    MoveMouse(arrow + glm::vec2(40, 0));
    assert(GetTransform(cube).GetPosition().x > held + 0.05f);
    ReleaseMouse();
    PressUndo();
    assert(GetTransform(cube).GetPosition().x == before && GetUndoName() == "Create Empty");
}
