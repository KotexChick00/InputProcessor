#pragma once
#include "../ActiveAssert.hpp"
#include <Application/Application.hpp>
#include <Editor/Animation/AnimationEditing.hpp>
#include <Editor/EditorApplication.hpp>
#include <Editor/Inspectors/AnimatorInspector.hpp>
#include <Editor/Panels/AnimationPanel.hpp>
#include <Editor/Panels/AnimatorGraphCtrl.hpp>
#include <Editor/Panels/AnimatorPanel.hpp>
#include <Editor/Panels/HierarchyPanel.hpp>
#include <Editor/Panels/InspectorPanel.hpp>
#include <Editor/Viewport/ViewportPicker.hpp>
#include <Editor/Window/WxEditorViewportCanvas.hpp>
#include <Editor/Window/WxEditorWindow.hpp>
#include <Scene/Node.hpp>
#include <Systems/Animation/AnimationTrack.hpp>
#include <Systems/Animation/AnimatorComponent.hpp>
#include <Systems/Renderer/CameraManager.hpp>
#include <Systems/Renderer/Components/CameraComponent.hpp>
#include <Systems/Renderer/Components/SkyboxComponent.hpp>
#include <Systems/Transform/TransformComponent.hpp>
#include <glad/glad.h>
#include <glm/glm.hpp>
#include <wx/accel.h>
#include <wx/button.h>
#include <wx/frame.h>
#include <wx/menu.h>
#include <wx/propgrid/propgrid.h>
#include <wx/textctrl.h>
#include <wx/toplevel.h>
#include <wx/treectrl.h>
#include <array>
#include <cmath>
#include <filesystem>
#include <functional>
#include <memory>
#include <string>
#include <vector>

// The Editor's window with the answer to its question given by the test: a dialog would wait for a click.
class AnsweringEditorWindow : public Editor::WxEditorWindow
{
public:
    bool Answer = false; // true: throw the scene away
    int Questions = 0;
    std::array<unsigned char, 4> CenterPixel{}; // Of the viewport, in the last frame drawn

    void SwapBuffers() override
    {
        std::array<GLint, 4> viewport{};
        glGetIntegerv(GL_VIEWPORT, viewport.data());
        glReadPixels(viewport[2] / 2, viewport[3] / 2, 1, 1, GL_RGBA, GL_UNSIGNED_BYTE, CenterPixel.data());
        WxEditorWindow::SwapBuffers();
    }

protected:
    bool AskDiscardScene() override
    {
        ++Questions;
        return Answer;
    }
};

// What the user made stays the way it was made: a new node doesn't land inside the selected one, watching an animation
// doesn't move anything, and a changed scene isn't thrown away without a question. Works through the menus and buttons.
// The panels are rebuilt between two frames, so every step waits a few of them for the one before.
class EditorSceneApplication : public Editor::EditorApplication
{
public:
    EditorSceneApplication(CoreEngine::ApplicationConfiguration& config, AnsweringEditorWindow& window)
        : EditorApplication(config, window)
        , mAnswers(&window)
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
        static const std::vector<void (EditorSceneApplication::*)()> Steps = {
            &EditorSceneApplication::CheckCreateMenu,
            &EditorSceneApplication::CheckQuestionBeforeLosingTheScene,
            &EditorSceneApplication::CheckWhatChangesTheScene,
            &EditorSceneApplication::ChangeFieldInInspector,
            &EditorSceneApplication::MakeNodeWithSkybox,
            &EditorSceneApplication::ChooseOneSkyboxFace,
            &EditorSceneApplication::ReuseIdOfNodeWithSkybox,
            &EditorSceneApplication::CheckSkyboxFacesOfDeletedNode,
            &EditorSceneApplication::MakeAnimatedNode,
            &EditorSceneApplication::StartPreview,
            &EditorSceneApplication::StopPreview,
            &EditorSceneApplication::LeavePreview,
            &EditorSceneApplication::ComeBack,
            &EditorSceneApplication::StartPreview,
            &EditorSceneApplication::HidePreview,
            &EditorSceneApplication::StartStateMachine,
            &EditorSceneApplication::StopStateMachine,
            &EditorSceneApplication::ExportWhilePlaying,
            &EditorSceneApplication::CheckExportedPose,
            &EditorSceneApplication::MakeAnimatedNode,
            &EditorSceneApplication::StartPreview,
            &EditorSceneApplication::RemoveAnimator,
            &EditorSceneApplication::MakeAnimatedArm,
            &EditorSceneApplication::RenameAnimatedNodes,
            &EditorSceneApplication::TypeNameNoTrackFinds,
            &EditorSceneApplication::CheckRefusedName,
            &EditorSceneApplication::ReparentAnimatedNodes,
            &EditorSceneApplication::CheckUndoNodes,
            &EditorSceneApplication::CheckUndoMenuLabels,
            &EditorSceneApplication::CheckUndoGizmoDrag,
            &EditorSceneApplication::CheckClickOnGizmoIsNoStep,
            &EditorSceneApplication::CheckInterruptedGizmoDrag,
            &EditorSceneApplication::CheckUndoRefusedWhileDragging,
            &EditorSceneApplication::ShowCube,
            &EditorSceneApplication::CheckUndoInspector,
            &EditorSceneApplication::CheckUndoAddComponent,
            &EditorSceneApplication::ShowCube,
            &EditorSceneApplication::CheckUndoHalfTypedValue,
            &EditorSceneApplication::ShowNewCube,
            &EditorSceneApplication::CheckRemovedNodeTakesNoValue,
            &EditorSceneApplication::ShowCube,
            &EditorSceneApplication::CheckUndoInTextField,
            &EditorSceneApplication::CheckUndoAfterTextField,
            &EditorSceneApplication::ShowCube,
            &EditorSceneApplication::CheckUndoAfterGridField,
            &EditorSceneApplication::CheckUndoImport,
            &EditorSceneApplication::CheckModelIsDrawn,
            &EditorSceneApplication::CheckUndoneModelIsNotDrawn,
            &EditorSceneApplication::CheckRedoneModelIsDrawn,
            &EditorSceneApplication::CheckUndoToExport,
            &EditorSceneApplication::MakeAnimatedNode,
            &EditorSceneApplication::StartPreview,
            &EditorSceneApplication::CheckUndoWhilePreviewing,
            &EditorSceneApplication::CheckPreviewStaysStopped,
            &EditorSceneApplication::CheckHistoryClearedByNewScene,
            &EditorSceneApplication::MakeAnimatedNode,
            &EditorSceneApplication::StartPreview,
            &EditorSceneApplication::CheckLookingIsNoStep,
        };
        const size_t step = static_cast<size_t>(mFrame / FramesPerStep) - 1;
        (this->*Steps[step])();
        if (step + 1 == Steps.size())
        {
            checked = true;
            RequestClose(); // The program's own request asks nothing, although the scene has changed
        }
    }

private:
    static wxFrame* GetFrame()
    {
        auto* frame = dynamic_cast<wxFrame*>(wxTopLevelWindows.GetFirst()->GetData());
        assert(frame && frame->GetMenuBar());
        return frame;
    }

    static void ChooseMenu(const wxString& menu, const wxString& item, bool isChecked = false)
    {
        const int id = GetFrame()->GetMenuBar()->FindMenuItem(menu, item);
        assert(id != wxNOT_FOUND);
        wxCommandEvent event(wxEVT_MENU, id);
        event.SetInt(isChecked ? 1 : 0);
        GetFrame()->ProcessWindowEvent(event);
    }

    // The first window of the type below parent that fits.
    template <typename T>
    static T* FindWindow(wxWindow* parent, const std::function<bool(const T&)>& fits = [](const T&) { return true; })
    {
        if (T* found = dynamic_cast<T*>(parent); found != nullptr && fits(*found))
        {
            return found;
        }
        for (wxWindow* child : parent->GetChildren())
        {
            if (T* found = FindWindow<T>(child, fits))
            {
                return found;
            }
        }
        return nullptr;
    }

    template <typename TPanel>
    static void PressButton(const wxString& label)
    {
        wxWindow* panel = FindWindow<TPanel>(GetFrame());
        assert(panel);
        auto* button = FindWindow<wxButton>(panel, [&label](const wxButton& b) { return b.GetLabel() == label; });
        assert(button);
        wxCommandEvent event(wxEVT_BUTTON, button->GetId());
        event.SetEventObject(button);
        button->ProcessWindowEvent(event);
    }

    static CoreEngine::TransformComponent& GetTransform(const CoreEngine::Node& node)
    {
        return *const_cast<CoreEngine::Node&>(node).GetComponent<CoreEngine::TransformComponent>();
    }

    static bool IsAt(const CoreEngine::Node& node, float x)
    {
        return std::abs(GetTransform(node).GetPosition().x - x) < 1e-3f;
    }

    // Whether File > New Scene asks first. The scene stays when it does.
    bool AsksBeforeNewScene()
    {
        const int before = mAnswers->Questions;
        mAnswers->Answer = false;
        ChooseMenu("File", "New Scene");
        return mAnswers->Questions == before + 1;
    }

    // ----- New nodes -----

    // Create makes objects of the scene, side by side; only Add Child makes a child.
    void CheckCreateMenu()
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

    // ----- Questions -----

    void CheckQuestionBeforeLosingTheScene()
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
    bool AsksAfter(const std::function<void(CoreEngine::Node&)>& edit)
    {
        NewScene(true);
        edit(*GetSceneRoot()->FindChild("Cube"));
        return AsksBeforeNewScene();
    }

    // Presses the mouse on the X arrow of the node. Returns where.
    glm::vec2 PressArrow(CoreEngine::Node& node)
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

    void MoveMouse(const glm::vec2& position)
    {
        mAnswers->GetMouse().MoveTo(position.x, position.y);
        LoopWithMouse();
    }

    void ReleaseMouse()
    {
        mAnswers->GetMouse().NotifyButtonUp(CoreEngine::MouseButton::Button1);
        LoopWithMouse();
    }

    // The Editor's part of a frame, and the end of that frame for the mouse.
    void LoopWithMouse()
    {
        EditorApplication::OnLoopClient();
        mAnswers->GetMouse().Update();
    }

    // Presses the mouse on the X arrow of the node, moves it and lets go: a frame each.
    void DragArrow(CoreEngine::Node& node, float pixels)
    {
        const glm::vec2 arrow = PressArrow(node);
        MoveMouse(arrow + glm::vec2(pixels, 0));
        ReleaseMouse();
        assert(GetSelected() == &node); // It was the arrow, not a click beside it
    }

    void CheckWhatChangesTheScene()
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

    void ChangeFieldInInspector()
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

    // ----- Reused ids -----

    // The field of the Inspector with this label.
    static wxPGProperty& GetInspectorField(const wxString& label)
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

    void MakeNodeWithSkybox()
    {
        NewScene();
        CreateNode(Editor::NodePreset::Empty, nullptr);
        GetSelected()->AddComponent<CoreEngine::SkyboxComponent>();
        RefreshInspector();
    }

    // The five other faces are missing: the Inspector keeps this one until they are chosen.
    void ChooseOneSkyboxFace()
    {
        const wxPGProperty& face = GetInspectorField("Right");
        assert(face.GetValueAsString().empty());
        face.GetGrid()->ChangePropertyValue(&face, "right.png");
    }

    void ReuseIdOfNodeWithSkybox()
    {
        assert(GetInspectorField("Right").GetValueAsString().Contains("right.png"));
        const CoreEngine::ECS::EntityID id = GetSelected()->GetEntityID();
        DeleteNode(GetSelected());
        while (CreateNode(Editor::NodePreset::Empty, nullptr)->GetEntityID() != id) // The oldest free id comes first
        { }
        GetSelected()->AddComponent<CoreEngine::SkyboxComponent>();
        RefreshInspector();
    }

    // The new node has the id of the deleted one, not its faces.
    void CheckSkyboxFacesOfDeletedNode() { assert(GetInspectorField("Right").GetValueAsString().empty()); }

    // ----- Animations -----

    // A cube at x = 100 whose clip moves it from 3 to 5, and another node.
    void MakeAnimatedNode()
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

    void StartPreview()
    {
        assert(IsAt(*mAnimated, 100));
        PressButton<Editor::AnimationPanel>("Preview");
    }

    void StopPreview()
    {
        assert(!IsAt(*mAnimated, 100));
        PressButton<Editor::AnimationPanel>("Stop");
        assert(IsAt(*mAnimated, 100));
        PressButton<Editor::AnimationPanel>("Preview");
    }

    // The preview ends when its panel turns to something else...
    void LeavePreview()
    {
        assert(!IsAt(*mAnimated, 100));
        Select(mOther);
    }

    void ComeBack()
    {
        assert(IsAt(*mAnimated, 100));
        Select(mAnimated);
    }

    // ...or is hidden.
    void HidePreview()
    {
        assert(!IsAt(*mAnimated, 100));
        ChooseMenu("View", "Animation", false);
        assert(IsAt(*mAnimated, 100));
        ChooseMenu("View", "Animation", true);
    }

    void StartStateMachine() { PressButton<Editor::AnimatorPanel>("Play"); }

    void StopStateMachine()
    {
        assert(!IsAt(*mAnimated, 100));
        PressButton<Editor::AnimatorPanel>("Stop");
        assert(IsAt(*mAnimated, 100));
        PressButton<Editor::AnimatorPanel>("Play");
    }

    // The file gets the scene, not the pose the animation is in just now.
    void ExportWhilePlaying()
    {
        assert(!IsAt(*mAnimated, 100));
        assert(ExportScene(GetFile()));
        assert(IsAt(*mAnimated, 100));
    }

    // Watching an animation is no edit: the scene is still the one in the file.
    void CheckExportedPose()
    {
        assert(IsAt(*mAnimated, 100)); // Nothing goes on playing after the export
        assert(!AsksBeforeNewScene());
        assert(ImportModel(GetFile()));
        std::filesystem::remove(GetFile());
        const CoreEngine::Node* cube = FindDescendant(*GetSceneRoot(), "Cube");
        assert(cube && IsAt(*cube, 100));
    }

    // Remove Component gives the values back too: nothing could do it later.
    void RemoveAnimator()
    {
        assert(!IsAt(*mAnimated, 100));
        Editor::AnimatorInspector().Remove(*mAnimated);
        assert(IsAt(*mAnimated, 100));
    }

    // ----- Names of animated nodes -----

    // Hero with the animator, Body and Head below it, and the track of the arm in the body.
    void MakeAnimatedArm()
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
    bool IsArmAnimated()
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

    static std::string GetStatusText() { return GetFrame()->GetStatusBar()->GetStatusText().utf8_string(); }

    void RenameAnimatedNodes()
    {
        assert(IsArmAnimated());
        assert(RenameNode(mAnimated->GetParent(), "Torso") && IsArmAnimated());
        assert(RenameNode(mAnimated, "Left Arm") && IsArmAnimated());
        Select(mAnimated);
    }

    // A '/' separates the names of a path: refused in the Inspector and in the tree.
    void TypeNameNoTrackFinds()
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

    void CheckRefusedName()
    {
        assert(mAnimated->GetName() == "Left Arm" && IsArmAnimated());
        assert(!RenameNode(mAnimated, "Left Arm") && !RenameNode(mAnimated, "")); // Not renames
        CoreEngine::Node* free = CreateNode(Editor::NodePreset::Empty, nullptr);
        assert(RenameNode(free, "L/R"));                       // No track looks for this one
        assert(GetStatusText() == "Renamed 'Empty' to 'L/R'"); // Not the refusal from before
    }

    void ReparentAnimatedNodes()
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

    // ----- Undo and Redo -----

    static const wxMenuItem& GetHistoryItem(int id)
    {
        const wxMenuItem* item = GetFrame()->GetMenuBar()->FindItem(id);
        assert(item && item->IsEnabled()); // A disabled item would keep its keys from the text fields
        return *item;
    }

    // The step that Edit > Undo names, "" when there is none.
    static std::string GetUndoName() { return GetStepName(wxID_UNDO, "Undo"); }
    static std::string GetRedoName() { return GetStepName(wxID_REDO, "Redo"); }

    static std::string GetStepName(int id, const std::string& command)
    {
        const std::string label = GetHistoryItem(id).GetItemLabelText().utf8_string();
        assert(label.starts_with(command));
        return label == command ? "" : label.substr(command.size() + 1);
    }

    static void PressUndo() { SendCommand(wxID_UNDO); }
    static void PressRedo() { SendCommand(wxID_REDO); }

    static void SendCommand(int id)
    {
        wxCommandEvent event(wxEVT_MENU, id);
        GetFrame()->ProcessWindowEvent(event);
    }

    void CheckUndoNodes()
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
    void CheckUndoMenuLabels()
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
    void CheckUndoGizmoDrag()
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
    void CheckClickOnGizmoIsNoStep()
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
    void CheckInterruptedGizmoDrag()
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

    void CheckUndoRefusedWhileDragging()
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

    // The sample scene with one step, and the cube in the Inspector.
    void ShowCube()
    {
        NewScene(true);
        CreateNode(Editor::NodePreset::Empty, nullptr);
        Select(GetSceneRoot()->FindChild("Cube"));
        mBefore = GetTransform(*GetSelected()).GetPosition().x;
    }

    void CheckUndoInspector()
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

    void CheckUndoAddComponent()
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

    static wxTextCtrl& EditPositionX()
    {
        const wxPGProperty* x = GetInspectorField("Position").Item(0);
        x->GetGrid()->SelectProperty(x, true);
        wxTextCtrl* text = x->GetGrid()->GetEditorTextCtrl();
        assert(text);
        return *text;
    }

    // The value the user hasn't confirmed yet is what Undo takes back, not the step before it.
    void CheckUndoHalfTypedValue()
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

    void ShowNewCube()
    {
        NewScene();
        CreateNode(Editor::NodePreset::Cube, nullptr);
    }

    // The fields still show the node that Undo has just destroyed: they are filled again between two frames. A node
    // that gets the memory of that one meanwhile is another node.
    void CheckRemovedNodeTakesNoValue()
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
    static void Type(wxTextCtrl& field, const wxString& text)
    {
        field.SetFocus();
        assert(wxWindow::FindFocus() == &field);
        field.SelectAll();
        field.WriteText(text);
        field.MarkDirty();
        assert(field.CanUndo());
    }

    // The field being typed in takes its own text back.
    void CheckUndoInTextField()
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
    void CheckUndoAfterTextField()
    {
        auto* name = FindWindow<wxTextCtrl>(FindWindow<Editor::InspectorPanel>(GetFrame()));
        name->SetFocus();
        assert(wxWindow::FindFocus() == name && name->GetValue() == "Box");
        PressUndo();
        assert(GetSelected()->GetName() == "Cube" && GetRedoName() == "Rename Cube");
    }

    // The same for a value: the editor stays open after Enter.
    void CheckUndoAfterGridField()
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

    // A model is one step, and the scene with only the model in it is the file.
    void CheckUndoImport()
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

    void CheckModelIsDrawn()
    {
        mPixel = mAnswers->CenterPixel;
        PressUndo();
        assert(GetSceneRoot()->GetChildCount() == 0 && !IsSceneChanged());
    }

    void CheckUndoneModelIsNotDrawn()
    {
        assert(mAnswers->CenterPixel != mPixel);
        PressRedo();
        assert(GetSceneRoot()->GetChildCount() == 1 && !IsSceneChanged());
        assert(GetSelected() == GetSceneRoot()->GetChildren().front().get());
        Select(nullptr);
    }

    void CheckRedoneModelIsDrawn() { assert(mAnswers->CenterPixel == mPixel); }

    void CheckUndoToExport()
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

    void CheckUndoWhilePreviewing()
    {
        assert(!IsAt(*mAnimated, 100));
        assert(RenameNode(mOther, "Other"));
        assert(!IsAt(*mAnimated, 100)); // Still watching
        PressUndo();
        assert(IsAt(*mAnimated, 100) && !mAnimated->GetComponent<CoreEngine::AnimatorComponent>()->IsPosing());
        assert(mOther->GetName() == "Empty" && GetRedoName() == "Rename Empty");
    }

    void CheckPreviewStaysStopped()
    {
        assert(IsAt(*mAnimated, 100));
        PressUndo(); // The animator goes, which both panels show
        assert(!mAnimated->HasComponent<CoreEngine::AnimatorComponent>());
    }

    void CheckHistoryClearedByNewScene()
    {
        assert(!GetUndoName().empty() && !GetRedoName().empty());
        mAnswers->Answer = true;
        ChooseMenu("File", "New Scene");
        assert(GetUndoName().empty() && GetRedoName().empty());
        assert(!Undo() && GetStatusText() == "Nothing to undo" && GetSceneRoot()->GetChildCount() == 0);
    }

    void CheckLookingIsNoStep()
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

    static std::string GetFile()
    {
        return (std::filesystem::temp_directory_path() / "input_processor_scene.glb").string();
    }

    static const CoreEngine::Node* FindDescendant(const CoreEngine::Node& node, const std::string& name)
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

    AnsweringEditorWindow* mAnswers;
    CoreEngine::Node* mAnimated = nullptr;
    CoreEngine::Node* mOther = nullptr;
    float mBefore = 0;                     // Where the cube of ShowCube was
    std::array<unsigned char, 4> mPixel{}; // With the model in the middle of the picture
    int mFrame = 0;
};
