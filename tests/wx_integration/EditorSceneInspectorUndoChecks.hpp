#pragma once
#include "EditorSceneApplication.hpp"

// The sample scene with one step, and the cube in the Inspector.
inline void EditorSceneApplication::ShowCube()
{
    NewScene(true);
    CreateNode(Editor::NodePreset::Empty, nullptr);
    Select(GetSceneRoot()->FindChild("Cube"));
    mBefore = GetTransform(*GetSelected()).GetPosition().x;
}

inline void EditorSceneApplication::CheckUndoInspector()
{
    const CoreEngine::Node& cube = *GetSelected();
    wxPropertyGrid& grid = *GetInspectorField("Position").GetGrid();
    for (int i = 1; i <= 5; ++i) // Notch by notch
    {
        grid.ChangePropertyValue(GetInspectorField("Position").Item(0), 10.0 + i);
    }
    assert(IsAt(cube, 15) && GetUndoName() == "Change Transform Position");
    grid.ChangePropertyValue(GetInspectorField("Scale").Item(0), 2.0);
    assert(GetUndoName() == "Change Transform Scale");
    PressUndo();
    assert(IsAt(cube, 15) && GetTransform(cube).GetScale().x == 1 && GetUndoName() == "Change Transform Position");
    PressUndo();
    assert(GetTransform(cube).GetPosition().x == mBefore && GetUndoName() == "Create Empty");
    PressRedo();
    assert(IsAt(cube, 15));

    // Switched off and on again: two steps, or Undo would seem to do nothing
    grid.ChangePropertyValue(&GetInspectorField("Enabled"), false);
    grid.ChangePropertyValue(&GetInspectorField("Enabled"), true);
    assert(GetTransform(cube).IsEnabled() && GetUndoName() == "Change Transform Enabled");
    PressUndo();
    assert(!GetTransform(cube).IsEnabled());
    PressUndo();
    assert(GetTransform(cube).IsEnabled() && GetUndoName() == "Change Transform Position");
}

inline void EditorSceneApplication::CheckUndoAddComponent()
{
    auto* inspector = FindWindow<Editor::InspectorPanel>(GetFrame());
    const CoreEngine::Node& cube = *GetSelected();
    inspector->AddComponent("Skybox");
    assert(cube.HasComponent<CoreEngine::SkyboxComponent>() && GetUndoName() == "Add Skybox");
    PressUndo();
    assert(!cube.HasComponent<CoreEngine::SkyboxComponent>() && GetRedoName() == "Add Skybox");
    inspector->RemoveComponent("Transform");
    assert(!cube.HasComponent<CoreEngine::TransformComponent>() && GetUndoName() == "Remove Transform");
    PressUndo();
    assert(cube.HasComponent<CoreEngine::TransformComponent>() && IsAt(cube, 15));
}

inline wxTextCtrl& EditorSceneApplication::EditPositionX()
{
    const wxPGProperty* x = GetInspectorField("Position").Item(0);
    x->GetGrid()->SelectProperty(x, true);
    wxTextCtrl* text = x->GetGrid()->GetEditorTextCtrl();
    assert(text);
    return *text;
}

// The value the user hasn't confirmed yet is what Undo takes back, not the step before it.
inline void EditorSceneApplication::CheckUndoHalfTypedValue()
{
    const CoreEngine::Node& cube = *GetSelected();
    EditPositionX().SetValue("7");
    assert(GetTransform(cube).GetPosition().x == mBefore && GetUndoName() == "Create Empty");
    PressUndo();
    assert(GetTransform(cube).GetPosition().x == mBefore);
    assert(GetUndoName() == "Create Empty" && GetRedoName() == "Change Transform Position");
    PressRedo();
    assert(IsAt(cube, 7));
}

inline void EditorSceneApplication::ShowNewCube()
{
    NewScene();
    CreateNode(Editor::NodePreset::Cube, nullptr);
}

inline void EditorSceneApplication::ShowNewCamera()
{
    NewScene();
    CreateNode(Editor::NodePreset::Camera, nullptr);
}

// A choice changed and changed back right away: two steps, or Undo would seem to do nothing.
inline void EditorSceneApplication::CheckUndoChoiceChangedBack()
{
    const auto& camera = *GetSelected()->GetComponent<CoreEngine::CameraComponent>();
    const auto projection = camera.GetProjection();
    wxPropertyGrid& grid = *GetInspectorField("Projection").GetGrid();
    grid.ChangePropertyValue(&GetInspectorField("Projection"), 1);
    grid.ChangePropertyValue(&GetInspectorField("Projection"), 0);
    assert(camera.GetProjection() == projection && GetUndoName() == "Change Camera Projection");
    PressUndo();
    assert(camera.GetProjection() != projection && GetUndoName() == "Change Camera Projection");
}

// The fields still show the node that Undo has just destroyed: they are filled again between two frames. A node
// that gets the memory of that one meanwhile is another node.
inline void EditorSceneApplication::CheckRemovedNodeTakesNoValue()
{
    wxTextCtrl& text = EditPositionX();
    wxPropertyGrid* grid = GetInspectorField("Position").GetGrid();
    const void* removed = GetSelected();
    PressUndo();
    assert(GetSceneRoot()->GetChildCount() == 0 && GetRedoName() == "Create Cube");
    std::vector<Unique<CoreEngine::Node>> others;
    do
    {
        others.push_back(CoreEngine::Node::Create("Other"));
    } while (others.back().get() != removed && others.size() < 1000);
    others.back()->AddComponent<CoreEngine::TransformComponent>();
    text.SetValue("7");
    grid->CommitChangesFromEditor();
    assert(!IsAt(*others.back(), 7));
    assert(GetUndoName().empty() && GetRedoName() == "Create Cube" && !IsSceneChanged());
}

// As if the user typed it over the text there is.
inline void EditorSceneApplication::Type(wxTextCtrl& field, const wxString& text)
{
    field.SetFocus();
    assert(wxWindow::FindFocus() == &field);
    field.SelectAll();
    field.WriteText(text);
    field.MarkDirty();
    assert(field.CanUndo());
}

// The field being typed in takes its own text back.
inline void EditorSceneApplication::CheckUndoInTextField()
{
    auto* name = FindWindow<wxTextCtrl>(FindWindow<Editor::InspectorPanel>(GetFrame()));
    Type(*name, "Box");
    PressUndo();
    assert(name->GetValue() == "Cube" && GetUndoName() == "Create Empty");

    Type(*name, "Box");
    wxCommandEvent entered(wxEVT_TEXT_ENTER, name->GetId());
    name->ProcessWindowEvent(entered);
    assert(GetUndoName() == "Rename Cube");
}

// Once the scene has the name, there is nothing in the field to take back.
inline void EditorSceneApplication::CheckUndoAfterTextField()
{
    auto* name = FindWindow<wxTextCtrl>(FindWindow<Editor::InspectorPanel>(GetFrame()));
    name->SetFocus();
    assert(wxWindow::FindFocus() == name && name->GetValue() == "Box");
    PressUndo();
    assert(GetSelected()->GetName() == "Cube" && GetRedoName() == "Rename Cube");
}

// The same for a value: the editor stays open after Enter.
inline void EditorSceneApplication::CheckUndoAfterGridField()
{
    const CoreEngine::Node& cube = *GetSelected();
    wxTextCtrl& text = EditPositionX();
    Type(text, "7");
    PressUndo();
    assert(text.GetValue() != "7" && GetUndoName() == "Create Empty");
    Type(text, "7");
    assert(GetInspectorField("Position").GetGrid()->CommitChangesFromEditor());
    assert(IsAt(cube, 7) && wxWindow::FindFocus() == &text);
    PressUndo();
    assert(GetTransform(cube).GetPosition().x == mBefore && GetRedoName() == "Change Transform Position");
}

// Once its text is back, the field has no more to give: the next Undo is the scene's, not the typed text again.
inline void EditorSceneApplication::CheckUndoTwiceInTextField()
{
    auto* name = FindWindow<wxTextCtrl>(FindWindow<Editor::InspectorPanel>(GetFrame()));
    Type(*name, "Box");
    PressUndo();
    assert(name->GetValue() == "Cube");
    PressRedo();
    assert(name->GetValue() == "Box");
    PressUndo();
    assert(name->GetValue() == "Cube" && GetUndoName() == "Create Empty");
    PressUndo();
    assert(GetUndoName().empty() && GetRedoName() == "Create Empty" && GetSelected()->GetName() == "Cube");
}

inline void EditorSceneApplication::CheckUndoTwiceInGridField()
{
    const CoreEngine::Node& cube = *GetSelected();
    Type(EditPositionX(), "7");
    PressUndo();
    PressUndo();
    assert(GetUndoName().empty() && GetRedoName() == "Create Empty");
    assert(GetTransform(cube).GetPosition().x == mBefore);
}

// A cube that is in a file, shown in the Inspector.
inline void EditorSceneApplication::ShowSavedCube()
{
    ShowNewCube();
    assert(ExportScene(GetFile()) && !IsSceneChanged());
}

// What the user hasn't confirmed yet is an edit too: it isn't thrown away without the question...
inline void EditorSceneApplication::CheckHalfTypedValueIsAsked()
{
    EditPositionX().SetValue("7");
    assert(AsksBeforeNewScene() && IsAt(*GetSelected(), 7));
}

inline void EditorSceneApplication::CheckHalfTypedNameIsAsked()
{
    Type(*FindWindow<wxTextCtrl>(FindWindow<Editor::InspectorPanel>(GetFrame())), "Box");
    assert(AsksBeforeNewScene() && GetSelected()->GetName() == "Box");
}

// ...and is in the file.
inline void EditorSceneApplication::CheckHalfTypedValueIsExported()
{
    EditPositionX().SetValue("7");
    assert(ExportScene(GetFile()) && !IsSceneChanged());
    NewScene();
    assert(ImportModel(GetFile()));
    std::filesystem::remove(GetFile());
    assert(IsAt(*GetSelected(), 7)); // Alone in the file, the cube is the root of the model
}

// A model is one step, and the scene with only the model in it is the file.
inline void EditorSceneApplication::CheckUndoImport()
{
    NewScene();
    CreateNode(Editor::NodePreset::Cube, nullptr);
    assert(ExportScene(GetFile()));
    NewScene();
    GetSceneRoot()->AddComponent<CoreEngine::SkyboxComponent>();
    NotifyComponentsChanged();
    assert(ImportModel(GetFile()) && IsSceneChanged()); // The file doesn't hold the skybox
    NewScene();
    assert(ImportModel(GetFile()) && GetUndoName() == "Open input_processor_scene.glb" && !IsSceneChanged());
    assert(ImportModel(GetFile()) && IsSceneChanged());
    PressUndo();
    assert(GetSceneRoot()->GetChildCount() == 1 && !IsSceneChanged());
    std::filesystem::remove(GetFile());
    Select(nullptr); // No handles in the picture
}

inline void EditorSceneApplication::CheckModelIsDrawn()
{
    mPixel = mAnswers->CenterPixel;
    PressUndo();
    assert(GetSceneRoot()->GetChildCount() == 0 && !IsSceneChanged());
}

inline void EditorSceneApplication::CheckUndoneModelIsNotDrawn()
{
    assert(mAnswers->CenterPixel != mPixel);
    PressRedo();
    assert(GetSceneRoot()->GetChildCount() == 1 && !IsSceneChanged());
    assert(GetSelected() == GetSceneRoot()->GetChildren().front().get());
    Select(nullptr);
}

inline void EditorSceneApplication::CheckUndoToExport()
{
    NewScene();
    assert(RenameNode(CreateNode(Editor::NodePreset::Cube, nullptr), "Dice"));
    assert(ExportScene(GetFile()) && !IsSceneChanged());
    CreateNode(Editor::NodePreset::Sphere, nullptr);
    assert(IsSceneChanged());
    PressUndo();
    assert(!IsSceneChanged());
    PressUndo();
    assert(AsksBeforeNewScene()); // The file has the other name
    PressRedo();
    assert(!AsksBeforeNewScene() && GetSceneRoot()->GetChildCount() == 0);
    std::filesystem::remove(GetFile());
}

// Something else is in the file now: Undo comes back to a scene that is in no file.
inline void EditorSceneApplication::CheckExportOverSavedFile()
{
    // The scene, with something that a file can't hold
    NewScene();
    CreateNode(Editor::NodePreset::Cube, nullptr);
    CreateNode(Editor::NodePreset::Sphere, nullptr);
    assert(ExportScene(GetFile()) && !IsSceneChanged());
    DeleteNode(GetSelected());
    GetSceneRoot()->AddComponent<CoreEngine::SkyboxComponent>();
    NotifyComponentsChanged();
    assert(ExportScene(GetFile()) && IsSceneChanged());
    PressUndo();
    PressUndo();
    assert(GetSceneRoot()->GetChildCount() == 2 && AsksBeforeNewScene());

    // One node, to another file and then to that of the scene, which has more than one way to be written
    const std::filesystem::path folder = std::filesystem::temp_directory_path();
    const std::string other = (folder / "input_processor_node.glb").string();
    Select(GetSceneRoot()->FindChild("Cube"));
    assert(ExportScene(GetFile()) && ExportSelected(other) && !IsSceneChanged());
    assert(ExportSelected((folder / "." / "input_processor_scene.glb").string()) && AsksBeforeNewScene());

    // The same over the file of an opened model
    NewScene();
    assert(ImportModel(GetFile()) && !IsSceneChanged());
    Select(GetSceneRoot()->GetChildren().front().get());
    assert(ExportSelected(other) && !IsSceneChanged());
    assert(ExportSelected(GetFile()) && IsSceneChanged());

    // A new scene never was in that file
    NewScene();
    CreateNode(Editor::NodePreset::Cube, nullptr);
    assert(ExportSelected(GetFile()));
    PressUndo();
    assert(!IsSceneChanged());
    std::filesystem::remove(GetFile());
    std::filesystem::remove(other);
}

inline void EditorSceneApplication::CheckUndoWhilePreviewing()
{
    assert(!IsAt(*mAnimated, 100));
    assert(RenameNode(mOther, "Other"));
    assert(!IsAt(*mAnimated, 100)); // Still watching
    PressUndo();
    assert(IsAt(*mAnimated, 100) && !mAnimated->GetComponent<CoreEngine::AnimatorComponent>()->IsPosing());
    assert(mOther->GetName() == "Empty" && GetRedoName() == "Rename Empty");
}

inline void EditorSceneApplication::CheckPreviewStaysStopped()
{
    assert(IsAt(*mAnimated, 100));
    PressUndo(); // The animator goes, which both panels show
    assert(!mAnimated->HasComponent<CoreEngine::AnimatorComponent>());
}

inline void EditorSceneApplication::CheckHistoryClearedByNewScene()
{
    assert(!GetUndoName().empty() && !GetRedoName().empty());
    mAnswers->Answer = true;
    ChooseMenu("File", "New Scene");
    assert(GetUndoName().empty() && GetRedoName().empty());
    assert(!Undo() && GetStatusText() == "Nothing to undo" && GetSceneRoot()->GetChildCount() == 0);
}

inline void EditorSceneApplication::CheckLookingIsNoStep()
{
    assert(!IsAt(*mAnimated, 100)); // A preview is running
    const std::string before = GetUndoName();
    assert(!before.empty());
    Select(mOther);
    FocusSelected();
    ResetCamera();
    SetGizmoMode(Editor::GizmoMode::Rotate);
    SetGizmoMode(Editor::GizmoMode::Translate);
    Select(mAnimated);

    // The settings of the scene that are no part of it
    const CoreEngine::ColorRGBA ambient = GetAmbient();
    SetAmbient(CoreEngine::ColorRGBA(1, 0, 0));
    SetAmbient(ambient);
    SetViewportExposure(1);
    SetViewportExposure(0);

    // The box of the clip's state, which is at the place the graph gives it
    auto* graph = FindWindow<Editor::AnimatorGraphCtrl>(GetFrame());
    const auto controller = mAnimated->GetComponent<CoreEngine::AnimatorComponent>()->GetController();
    const glm::vec2 box = Editor::AnimatorGraphLayout().GetStatePosition(controller, 0) + glm::vec2(5, 5);
    for (const auto& [type, offset] : {std::pair(wxEVT_LEFT_DOWN, 0), {wxEVT_MOTION, 40}, {wxEVT_LEFT_UP, 40}})
    {
        wxMouseEvent mouse(type);
        mouse.SetPosition(wxPoint(static_cast<int>(box.x) + offset, static_cast<int>(box.y)));
        mouse.SetLeftDown(type != wxEVT_LEFT_UP);
        graph->ProcessWindowEvent(mouse);
    }
    assert(graph->GetSelection().Kind == Editor::AnimatorGraphSelectionKind::State);
    NotifyComponentsChanged("Look");
    assert(GetUndoName() == before);
}
