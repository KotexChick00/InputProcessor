#pragma once
#include "EditorSceneApplication.hpp"

// Create makes objects of the scene, side by side; only Add Child makes a child.
inline void EditorSceneApplication::CheckCreateMenu()
{
    assert(!AsksBeforeNewScene()); // Nothing to lose yet
    for (const char* preset : {"Plane", "Cube", "Sphere"})
    {
        ChooseMenu("Create", preset);
        const CoreEngine::Node* node = GetSelected();
        assert(node && node->GetName() == preset && node->GetParent() == GetSceneRoot());
    }
    assert(GetSceneRoot()->GetChildCount() == 3);
    const CoreEngine::Node* child = CreateNode(Editor::NodePreset::Cube, GetSceneRoot()->FindChild("Plane"));
    assert(child->GetParent() == GetSceneRoot()->FindChild("Plane"));
}

inline void EditorSceneApplication::CheckQuestionBeforeLosingTheScene()
{
    const size_t nodes = GetSceneRoot()->GetChildCount();
    mAnswers->Questions = 0;
    mAnswers->Answer = false;
    GetFrame()->Close();
    assert(mAnswers->Questions == 1 && !mAnswers->CheckShouldClose());
    ChooseMenu("File", "Exit");
    assert(mAnswers->Questions == 2 && !mAnswers->CheckShouldClose());
    assert(AsksBeforeNewScene() && GetSceneRoot()->GetChildCount() == nodes);

    // A scene that is whole in a file is safe
    assert(ExportScene(GetFile()));
    assert(!AsksBeforeNewScene() && GetSceneRoot()->GetChildCount() == 0);

    // So is a model just opened, until something is added to it
    assert(ImportModel(GetFile()));
    assert(!AsksBeforeNewScene());
    assert(ImportModel(GetFile()) && ImportModel(GetFile()));
    assert(AsksBeforeNewScene());
    std::filesystem::remove(GetFile());

    mAnswers->Answer = true;
    ChooseMenu("File", "New Scene");
    assert(GetSceneRoot()->GetChildCount() == 0);
}

// Whether New Scene asks after the edit of a fresh sample scene.
inline bool EditorSceneApplication::AsksAfter(const std::function<void(CoreEngine::Node&)>& edit)
{
    NewScene(true);
    edit(*GetSceneRoot()->FindChild("Cube"));
    return AsksBeforeNewScene();
}

// Presses the mouse on the X arrow of the node. Returns where.
inline glm::vec2 EditorSceneApplication::PressArrow(CoreEngine::Node& node)
{
    Select(&node);
    const CoreEngine::CameraComponent& camera = *CoreEngine::CameraManager::GetInstance().GetMainCamera();
    const glm::vec3 center = GetTransform(node).GetPosition();
    const float size = Editor::TransformGizmo::GetScreenScale(camera, center);
    glm::vec2 arrow;
    assert(
        Editor::ViewportPicker::WorldToScreen(
            camera, center + glm::vec3(0.7f * size, 0, 0), mAnswers->GetViewportSize(), arrow
        )
    );

    mAnswers->GetMouse().MoveTo(arrow.x, arrow.y);
    mAnswers->GetMouse().NotifyButtonDown(CoreEngine::MouseButton::Button1);
    LoopWithMouse();
    return arrow;
}

inline void EditorSceneApplication::MoveMouse(const glm::vec2& position)
{
    mAnswers->GetMouse().MoveTo(position.x, position.y);
    LoopWithMouse();
}

inline void EditorSceneApplication::ReleaseMouse()
{
    mAnswers->GetMouse().NotifyButtonUp(CoreEngine::MouseButton::Button1);
    LoopWithMouse();
}

// The Editor's part of a frame, and the end of that frame for the mouse.
inline void EditorSceneApplication::LoopWithMouse()
{
    EditorApplication::OnLoopClient();
    mAnswers->GetMouse().Update();
}

// Presses the mouse on the X arrow of the node, moves it and lets go: a frame each.
inline void EditorSceneApplication::DragArrow(CoreEngine::Node& node, float pixels)
{
    const glm::vec2 arrow = PressArrow(node);
    MoveMouse(arrow + glm::vec2(pixels, 0));
    ReleaseMouse();
    assert(GetSelected() == &node); // It was the arrow, not a click beside it
}

inline void EditorSceneApplication::CheckWhatChangesTheScene()
{
    assert(AsksAfter([this](CoreEngine::Node&) { CreateNode(Editor::NodePreset::Empty, nullptr); }));
    assert(AsksAfter([this](CoreEngine::Node& cube) { DeleteNode(&cube); }));
    assert(AsksAfter([this](CoreEngine::Node& cube) { RenameNode(&cube, "Box"); }));
    assert(AsksAfter([this](CoreEngine::Node& cube) { ReparentNode(&cube, GetSceneRoot()->FindChild("Sphere")); }));
    assert(AsksAfter([this](CoreEngine::Node& cube) {
        GetTransform(cube).SetPosition({7, 0, 0});
        NotifyComponentsChanged();
    }));
    assert(AsksAfter([this](CoreEngine::Node& cube) {
        const float before = GetTransform(cube).GetPosition().x;
        DragArrow(cube, 40);
        assert(GetTransform(cube).GetPosition().x > before + 0.1f);
    }));

    // Looking around changes nothing, nor does an edit that wasn't one
    assert(!AsksAfter([this](CoreEngine::Node& cube) {
        Select(&cube);
        FocusSelected();
        ResetCamera();
        DragArrow(cube, 0); // Only a click on it
        RenameNode(&cube, "Cube");
        DeleteNode(GetSceneRoot());
        NotifyComponentsChanged();
    }));
    NewScene(true);
    Select(GetSceneRoot()->FindChild("Cube")); // For the Inspector in the next step
}

inline void EditorSceneApplication::ChangeFieldInInspector()
{
    auto* grid = FindWindow<wxPropertyGrid>(FindWindow<Editor::InspectorPanel>(GetFrame()));
    assert(grid);
    wxPGProperty* enabled = nullptr;
    for (wxPropertyGridIterator it = grid->GetIterator(wxPG_ITERATE_ALL); !it.AtEnd(); it++)
    {
        enabled = enabled == nullptr && (*it)->GetLabel() == "Enabled" ? *it : enabled;
    }
    assert(enabled);
    grid->ChangePropertyValue(enabled, false); // As if the user had clicked it
    assert(AsksBeforeNewScene());
}

// The field of the Inspector with this label.
inline wxPGProperty& EditorSceneApplication::GetInspectorField(const wxString& label)
{
    auto* grid = FindWindow<wxPropertyGrid>(FindWindow<Editor::InspectorPanel>(GetFrame()));
    assert(grid);
    wxPropertyGridIterator it = grid->GetIterator(wxPG_ITERATE_ALL);
    while (!it.AtEnd() && (*it)->GetLabel() != label)
    {
        it++;
    }
    assert(!it.AtEnd());
    return **it;
}

inline void EditorSceneApplication::MakeNodeWithSkybox()
{
    NewScene();
    CreateNode(Editor::NodePreset::Empty, nullptr);
    GetSelected()->AddComponent<CoreEngine::SkyboxComponent>();
    RefreshInspector();
}

// The five other faces are missing: the Inspector keeps this one until they are chosen.
inline void EditorSceneApplication::ChooseOneSkyboxFace()
{
    const wxPGProperty& face = GetInspectorField("Right");
    assert(face.GetValueAsString().empty());
    face.GetGrid()->ChangePropertyValue(&face, "right.png");
}

inline void EditorSceneApplication::ReuseIdOfNodeWithSkybox()
{
    assert(GetInspectorField("Right").GetValueAsString().Contains("right.png"));
    const CoreEngine::ECS::EntityID id = GetSelected()->GetEntityID();
    DeleteNode(GetSelected());
    while (CreateNode(Editor::NodePreset::Empty, nullptr)->GetEntityID() != id) // The oldest free id comes first
    { }
    GetSelected()->AddComponent<CoreEngine::SkyboxComponent>();
    RefreshInspector();
}

// A cube at x = 100 whose clip moves it from 3 to 5, and another node.
inline void EditorSceneApplication::MakeAnimatedNode()
{
    NewScene();
    mOther = CreateNode(Editor::NodePreset::Empty, GetSceneRoot());
    mAnimated = CreateNode(Editor::NodePreset::Cube, GetSceneRoot());
    GetTransform(*mAnimated).SetPosition({100, 0, 0});
    CoreEngine::AnimatorComponent* animator = Editor::AnimationEditing::AddDefaultAnimator(*mAnimated);
    auto* track = animator->GetController()->GetClips().front()->AddTrack<glm::vec3>("", "Transform.Position");
    track->AddKey(0, {3, 0, 0});
    track->AddKey(1, {5, 0, 0});
    animator->SetPlayOnStart(false); // An export has no place for it and would warn
    NotifyComponentsChanged();
}

inline void EditorSceneApplication::StartPreview()
{
    assert(IsAt(*mAnimated, 100));
    PressButton<Editor::AnimationPanel>("Preview");
}

inline void EditorSceneApplication::StopPreview()
{
    assert(!IsAt(*mAnimated, 100));
    PressButton<Editor::AnimationPanel>("Stop");
    assert(IsAt(*mAnimated, 100));
    PressButton<Editor::AnimationPanel>("Preview");
}

// The preview ends when its panel turns to something else...
inline void EditorSceneApplication::LeavePreview()
{
    assert(!IsAt(*mAnimated, 100));
    Select(mOther);
}

inline void EditorSceneApplication::ComeBack()
{
    assert(IsAt(*mAnimated, 100));
    Select(mAnimated);
}

// ...or is hidden.
inline void EditorSceneApplication::HidePreview()
{
    assert(!IsAt(*mAnimated, 100));
    ChooseMenu("View", "Animation", false);
    assert(IsAt(*mAnimated, 100));
    ChooseMenu("View", "Animation", true);
}

inline void EditorSceneApplication::StopStateMachine()
{
    assert(!IsAt(*mAnimated, 100));
    PressButton<Editor::AnimatorPanel>("Stop");
    assert(IsAt(*mAnimated, 100));
    PressButton<Editor::AnimatorPanel>("Play");
}

// The file gets the scene, not the pose the animation is in just now.
inline void EditorSceneApplication::ExportWhilePlaying()
{
    assert(!IsAt(*mAnimated, 100));
    assert(ExportScene(GetFile()));
    assert(IsAt(*mAnimated, 100));
}

// Watching an animation is no edit: the scene is still the one in the file.
inline void EditorSceneApplication::CheckExportedPose()
{
    assert(IsAt(*mAnimated, 100)); // Nothing goes on playing after the export
    assert(!AsksBeforeNewScene());
    assert(ImportModel(GetFile()));
    std::filesystem::remove(GetFile());
    const CoreEngine::Node* cube = FindDescendant(*GetSceneRoot(), "Cube");
    assert(cube && IsAt(*cube, 100));
}

// Remove Component gives the values back too: nothing could do it later.
inline void EditorSceneApplication::RemoveAnimator()
{
    assert(!IsAt(*mAnimated, 100));
    Editor::AnimatorInspector().Remove(*mAnimated);
    assert(IsAt(*mAnimated, 100));
}

// Hero with the animator, Body and Head below it, and the track of the arm in the body.
inline void EditorSceneApplication::MakeAnimatedArm()
{
    NewScene();
    CoreEngine::Node* hero = CreateNode(Editor::NodePreset::Empty, nullptr);
    mOther = CreateNode(Editor::NodePreset::Empty, hero);
    CoreEngine::Node* body = CreateNode(Editor::NodePreset::Empty, hero);
    mAnimated = CreateNode(Editor::NodePreset::Cube, body);
    assert(RenameNode(hero, "Hero") && RenameNode(mOther, "Head") && RenameNode(body, "Body"));
    assert(RenameNode(mAnimated, "Arm"));
    GetTransform(*mAnimated).SetPosition({100, 0, 0});
    const CoreEngine::AnimatorComponent* animator = Editor::AnimationEditing::AddDefaultAnimator(*hero);
    auto* track =
        animator->GetController()->GetClips().front()->AddTrack<glm::vec3>("Body/Arm", "Transform.Position");
    track->AddKey(0, {3, 0, 0});
    NotifyComponentsChanged();
}

// Whether the clip of the hero still moves the arm.
inline bool EditorSceneApplication::IsArmAnimated()
{
    const CoreEngine::Node* hero = GetSceneRoot()->FindChild("Hero");
    CoreEngine::AnimatorComponent* animator = hero->GetComponent<CoreEngine::AnimatorComponent>();
    const float before = GetTransform(*mAnimated).GetPosition().x;
    animator->PreviewClip(*animator->GetController()->GetClips().front(), 0);
    const bool moved = IsAt(*mAnimated, 3);
    animator->Stop();
    assert(IsAt(*mAnimated, before));
    return moved;
}

inline void EditorSceneApplication::RenameAnimatedNodes()
{
    assert(IsArmAnimated());
    assert(RenameNode(mAnimated->GetParent(), "Torso") && IsArmAnimated());
    assert(RenameNode(mAnimated, "Left Arm") && IsArmAnimated());
    Select(mAnimated);
}

// A '/' separates the names of a path: refused in the Inspector and in the tree.
inline void EditorSceneApplication::TypeNameNoTrackFinds()
{
    auto* tree = FindWindow<wxTreeCtrl>(FindWindow<Editor::HierarchyPanel>(GetFrame()));
    wxTreeEvent edited(wxEVT_TREE_END_LABEL_EDIT, tree, tree->GetSelection());
    edited.SetLabel("L/R");
    tree->ProcessWindowEvent(edited);
    assert(!edited.IsAllowed() && mAnimated->GetName() == "Left Arm");
    assert(GetStatusText().starts_with("Can't rename to 'L/R'"));

    auto* name = FindWindow<wxTextCtrl>(FindWindow<Editor::InspectorPanel>(GetFrame()));
    assert(name->GetValue() == "Left Arm");
    name->ChangeValue("L/R");
    wxCommandEvent entered(wxEVT_TEXT_ENTER, name->GetId());
    name->ProcessWindowEvent(entered);
    assert(name->GetValue() == "Left Arm");
}

inline void EditorSceneApplication::CheckRefusedName()
{
    assert(mAnimated->GetName() == "Left Arm" && IsArmAnimated());
    assert(!RenameNode(mAnimated, "Left Arm") && !RenameNode(mAnimated, "")); // Not renames
    CoreEngine::Node* free = CreateNode(Editor::NodePreset::Empty, nullptr);
    assert(RenameNode(free, "L/R"));                       // No track looks for this one
    assert(GetStatusText() == "Renamed 'Empty' to 'L/R'"); // Not the refusal from before
}

inline void EditorSceneApplication::ReparentAnimatedNodes()
{
    assert(ReparentNode(mAnimated, mOther) && IsArmAnimated());

    // Two children with one name: only the first would be found
    CoreEngine::Node* twin = CreateNode(Editor::NodePreset::Empty, nullptr);
    assert(RenameNode(twin, "Left Arm") && ReparentNode(twin, mOther));
    assert(twin->GetName() == "Left Arm (1)" && twin->GetParent() == mOther && IsArmAnimated());

    assert(ReparentNode(mAnimated, GetSceneRoot()) && !IsArmAnimated());
    assert(GetStatusText() == "Moved 'Left Arm': 1 track lost its node");
    assert(ReparentNode(mAnimated, twin->GetParent()->GetParent()) && GetStatusText() == "Moved 'Left Arm'");
}
