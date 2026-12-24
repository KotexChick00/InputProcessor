#pragma once
#include "../ActiveAssert.hpp"
#include <Application/Application.hpp>
#include <Editor/Animation/AnimationEditing.hpp>
#include <Editor/EditorApplication.hpp>
#include <Editor/History/ControllerRecord.hpp>
#include <Editor/Inspectors/AnimatorInspector.hpp>
#include <Editor/Panels/AnimationPanel.hpp>
#include <Editor/Panels/AnimatorGraphCtrl.hpp>
#include <Editor/Panels/AnimatorPanel.hpp>
#include <Editor/Panels/HierarchyPanel.hpp>
#include <Editor/Panels/InspectorPanel.hpp>
#include <Editor/Panels/TimelineCtrl.hpp>
#include <Editor/Viewport/ViewportPicker.hpp>
#include <Editor/Window/WxEditorViewportCanvas.hpp>
#include <Editor/Window/WxEditorWindow.hpp>
#include <Scene/Node.hpp>
#include <Systems/Animation/AnimationTrack.hpp>
#include <Systems/Animation/AnimatorComponent.hpp>
#include <Systems/Renderer/CameraManager.hpp>
#include <Systems/Renderer/Components/CameraComponent.hpp>
#include <Systems/Renderer/Components/SkyboxComponent.hpp>
#include <Systems/Renderer/Skinning/JointComponent.hpp>
#include <Systems/Transform/TransformComponent.hpp>
#include <glad/glad.h>
#include <glm/glm.hpp>
#include <wx/accel.h>
#include <wx/button.h>
#include <wx/choice.h>
#include <wx/eventfilter.h>
#include <wx/frame.h>
#include <wx/listbox.h>
#include <wx/menu.h>
#include <wx/modalhook.h>
#include <wx/msgdlg.h>
#include <wx/notebook.h>
#include <wx/propgrid/propgrid.h>
#include <wx/spinctrl.h>
#include <wx/textctrl.h>
#include <wx/textdlg.h>
#include <wx/toplevel.h>
#include <wx/treectrl.h>
#ifdef __WXMSW__
    #include <wx/msw/wrapwin.h>
#endif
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

// Answers the dialogs and the popup menus of the panels, which would wait for the user: OK with Text, Yes, and the menu
// item called Item.
class PanelAnswers : public wxModalDialogHook, public wxEventFilter
{
public:
    PanelAnswers()
    {
        Register();
        wxEvtHandler::AddFilter(this);
    }
    ~PanelAnswers() override { wxEvtHandler::RemoveFilter(this); }

    wxString Text;
    wxString Item;

    int FilterEvent(wxEvent& event) override
    {
#ifdef __WXMSW__
        if (event.GetEventType() == wxEVT_MENU_OPEN && !Item.empty())
        {
            const wxMenu* menu = static_cast<wxMenuEvent&>(event).GetMenu();
            const int id = menu->FindItem(Item);
            assert(id != wxNOT_FOUND);
            Item.clear();
            wxCommandEvent chosen(wxEVT_MENU, id);
            menu->GetInvokingWindow()->ProcessWindowEvent(chosen);
            ::EndMenu();
        }
#endif
        return Event_Skip;
    }

protected:
    int Enter(wxDialog* dialog) override
    {
        if (auto* question = dynamic_cast<wxTextEntryDialog*>(dialog))
        {
            question->SetValue(Text);
            return wxID_OK;
        }
        return dynamic_cast<wxMessageDialog*>(dialog) != nullptr ? wxID_YES : wxID_NONE;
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
            &EditorSceneApplication::CheckDoubleClickPresses,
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
            &EditorSceneApplication::ShowCube,
            &EditorSceneApplication::CheckUndoTwiceInTextField,
            &EditorSceneApplication::ShowCube,
            &EditorSceneApplication::CheckUndoTwiceInGridField,
            &EditorSceneApplication::ShowSavedCube,
            &EditorSceneApplication::CheckHalfTypedValueIsAsked,
            &EditorSceneApplication::ShowSavedCube,
            &EditorSceneApplication::CheckHalfTypedNameIsAsked,
            &EditorSceneApplication::ShowSavedCube,
            &EditorSceneApplication::CheckHalfTypedValueIsExported,
            &EditorSceneApplication::CheckUndoImport,
            &EditorSceneApplication::CheckModelIsDrawn,
            &EditorSceneApplication::CheckUndoneModelIsNotDrawn,
            &EditorSceneApplication::CheckRedoneModelIsDrawn,
            &EditorSceneApplication::CheckUndoToExport,
            &EditorSceneApplication::CheckExportOverSavedFile,
            &EditorSceneApplication::MakeAnimatedNode,
            &EditorSceneApplication::StartPreview,
            &EditorSceneApplication::CheckUndoWhilePreviewing,
            &EditorSceneApplication::CheckPreviewStaysStopped,
            &EditorSceneApplication::CheckHistoryClearedByNewScene,
            &EditorSceneApplication::MakeAnimatedNode,
            &EditorSceneApplication::StartPreview,
            &EditorSceneApplication::CheckLookingIsNoStep,
            &EditorSceneApplication::CheckUndoKeyDrag,
            &EditorSceneApplication::CheckUndoKeyPastAnother,
            &EditorSceneApplication::CheckKeyDraggedNowhere,
            &EditorSceneApplication::CheckDoubleClickDragsKey,
            &EditorSceneApplication::CheckInterruptedKeyDrag,
            &EditorSceneApplication::CheckUndoAddKey,
            &EditorSceneApplication::CheckUndoClipLength,
            &EditorSceneApplication::CheckUndoShownClip,
            &EditorSceneApplication::CheckUndoClipSteps,
            &EditorSceneApplication::CheckUndoSelectedState,
            &EditorSceneApplication::CheckSelectionFollowsState,
            &EditorSceneApplication::CheckUndoWhileDraggingState,
            &EditorSceneApplication::CheckUndoWhileLinking,
            &EditorSceneApplication::CheckUndoStateSteps,
            &EditorSceneApplication::CheckUndoSameFieldOfTwoAnimators,
            &EditorSceneApplication::ShowNewCamera,
            &EditorSceneApplication::CheckUndoChoiceChangedBack,
            &EditorSceneApplication::CheckSelectionFollowsTransition,
            &EditorSceneApplication::CheckSelectionFollowsTrack,
            &EditorSceneApplication::MakeAnimatedNode,
            &EditorSceneApplication::ForgetAnimatorSteps,
            &EditorSceneApplication::StartPreview,
            &EditorSceneApplication::CheckUndoWithNothingKeepsPreview,
            &EditorSceneApplication::CheckEnterInSpinFields,
            &EditorSceneApplication::MakeAnimatedNode,
            &EditorSceneApplication::CheckGraphPan,
            &EditorSceneApplication::CheckNoEnabledBoxForJoint,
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
    // The second press of a fast double click, which Windows sends as a double-click event.
    void CheckDoubleClickPresses()
    {
        auto* canvas = FindWindow<Editor::WxEditorViewportCanvas>(GetFrame());
        wxMouseEvent press(wxEVT_RIGHT_DCLICK);
        press.SetPosition(wxPoint(10, 10));
        canvas->ProcessWindowEvent(press);
        assert(mAnswers->GetMouse().CheckIsHeld(CoreEngine::MouseButton::Button2));
        wxMouseEvent release(wxEVT_RIGHT_UP);
        release.SetPosition(wxPoint(10, 10));
        canvas->ProcessWindowEvent(release);
        LoopWithMouse();
    }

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

    // The history holds 100 steps: after 100 more, undone again, there is nothing to undo and the animator stays.
    void ForgetAnimatorSteps()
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
    void CheckUndoWithNothingKeepsPreview()
    {
        assert(!IsAt(*mAnimated, 100));
        PressUndo();
        assert(GetStatusText() == "Nothing to undo" && !IsAt(*mAnimated, 100));
        assert(RenameNode(mOther, "Other")); // Clears what there was to redo
        PressRedo();
        assert(GetStatusText() == "Nothing to redo" && !IsAt(*mAnimated, 100));
        PressButton<Editor::AnimationPanel>("Stop");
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

    void ShowNewCamera()
    {
        NewScene();
        CreateNode(Editor::NodePreset::Camera, nullptr);
    }

    // A choice changed and changed back right away: two steps, or Undo would seem to do nothing.
    void CheckUndoChoiceChangedBack()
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

    // Once its text is back, the field has no more to give: the next Undo is the scene's, not the typed text again.
    void CheckUndoTwiceInTextField()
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

    void CheckUndoTwiceInGridField()
    {
        const CoreEngine::Node& cube = *GetSelected();
        Type(EditPositionX(), "7");
        PressUndo();
        PressUndo();
        assert(GetUndoName().empty() && GetRedoName() == "Create Empty");
        assert(GetTransform(cube).GetPosition().x == mBefore);
    }

    // A cube that is in a file, shown in the Inspector.
    void ShowSavedCube()
    {
        ShowNewCube();
        assert(ExportScene(GetFile()) && !IsSceneChanged());
    }

    // What the user hasn't confirmed yet is an edit too: it isn't thrown away without the question...
    void CheckHalfTypedValueIsAsked()
    {
        EditPositionX().SetValue("7");
        assert(AsksBeforeNewScene() && IsAt(*GetSelected(), 7));
    }

    void CheckHalfTypedNameIsAsked()
    {
        Type(*FindWindow<wxTextCtrl>(FindWindow<Editor::InspectorPanel>(GetFrame())), "Box");
        assert(AsksBeforeNewScene() && GetSelected()->GetName() == "Box");
    }

    // ...and is in the file.
    void CheckHalfTypedValueIsExported()
    {
        EditPositionX().SetValue("7");
        assert(ExportScene(GetFile()) && !IsSceneChanged());
        NewScene();
        assert(ImportModel(GetFile()));
        std::filesystem::remove(GetFile());
        assert(IsAt(*GetSelected(), 7)); // Alone in the file, the cube is the root of the model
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

    // Something else is in the file now: Undo comes back to a scene that is in no file.
    void CheckExportOverSavedFile()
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

    // Alt + left drag on empty space pans the state machine graph. A plain drag there does not, and a drag that starts
    // on a box moves the box, with Alt too.
    void CheckGraphPan()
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
    void CheckNoEnabledBoxForJoint()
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

    // ----- Undo and Redo of animation edits -----

    CoreEngine::AnimatorController& GetController() const
    {
        return *mAnimated->GetComponent<CoreEngine::AnimatorComponent>()->GetController();
    }

    CoreEngine::IAnimationTrack& GetTrack() const { return *GetController().GetClips().front()->GetTracks().front(); }

    float GetKeyX(size_t key) const
    {
        return dynamic_cast<const CoreEngine::AnimationTrack<glm::vec3>&>(GetTrack()).GetKeys()[key].Value.x;
    }

    // What happens between two frames: the panels are filled again.
    void SettlePanels()
    {
        for (int i = 0; i < 4; ++i)
        {
            mAnswers->PollEvents();
            LoopWithMouse();
        }
    }

    void ShowTab(int tab)
    {
        FindWindow<wxNotebook>(GetFrame())->SetSelection(tab);
        SettlePanels();
    }

    // The clip of MakeAnimatedNode in the Animation panel, its first key between two notches of the timeline.
    void ShowClipToEdit()
    {
        MakeAnimatedNode();
        Editor::AnimationEditing::MoveKey(GetTrack(), 0, 0.004f);
        NotifyComponentsChanged("Make Clip");
        ShowTab(1);
    }

    template <typename T, typename TPanel>
    static T& GetControl(const std::function<bool(const T&)>& fits = [](const T&) { return true; })
    {
        T* control = FindWindow<T>(FindWindow<TPanel>(GetFrame()), fits);
        assert(control);
        return *control;
    }

    static wxButton& GetClipButton(const wxString& label)
    {
        return GetControl<wxButton, Editor::AnimationPanel>([&](const wxButton& b) { return b.GetLabel() == label; });
    }

    static void SendMouse(wxWindow& window, wxEventType type, const wxPoint& point)
    {
        wxMouseEvent mouse(type);
        mouse.SetPosition(point);
        mouse.SetLeftDown(type == wxEVT_LEFT_DOWN || type == wxEVT_MOTION);
        window.ProcessWindowEvent(mouse);
    }

    static void SendMouseToKeys(wxEventType type, int x)
    {
        auto& timeline = GetControl<Editor::TimelineCtrl, Editor::AnimationPanel>();
        SendMouse(timeline, type, wxPoint(x, timeline.GetClientSize().y * 3 / 4));
    }

    // Clicks the first key of the track, which selects it. Returns where it is.
    static int ClickFirstKey()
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

    static int PressKeyAndDrag(int pixels)
    {
        const int x = ClickFirstKey();
        SendMouseToKeys(wxEVT_LEFT_DOWN, x);
        for (int i = 1; i <= 5; ++i)
        {
            SendMouseToKeys(wxEVT_MOTION, x + pixels * i / 5);
        }
        return x + pixels;
    }

    void CheckUndoKeyDrag()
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
    void CheckUndoKeyPastAnother()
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
    void CheckKeyDraggedNowhere()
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
    void CheckDoubleClickDragsKey()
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
    void CheckInterruptedKeyDrag()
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
    void CheckUndoAddKey()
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

    static wxSpinCtrlDouble& GetLengthField()
    {
        return GetControl<wxSpinCtrlDouble, Editor::AnimationPanel>([](const wxSpinCtrlDouble& field) {
            return field.GetToolTipText().StartsWith("Length");
        });
    }

    void CheckUndoClipLength()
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

    static wxString GetShownClip() { return GetControl<wxChoice, Editor::AnimationPanel>().GetStringSelection(); }

    void CheckUndoShownClip()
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
    void CheckStep(const std::string& name, const std::function<void()>& edit)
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

    static void Choose(wxChoice& choice, int item)
    {
        choice.SetSelection(item);
        wxCommandEvent chosen(wxEVT_CHOICE, choice.GetId());
        chosen.SetInt(item);
        chosen.SetEventObject(&choice);
        choice.ProcessWindowEvent(chosen);
    }

    static wxChoice& GetChoiceWith(const wxString& item)
    {
        return GetControl<wxChoice, Editor::AnimationPanel>([&](const wxChoice& choice) {
            return choice.FindString(item) != wxNOT_FOUND;
        });
    }

    void CheckUndoClipSteps()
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

    static Editor::AnimatorGraphCtrl& GetGraph()
    {
        return GetControl<Editor::AnimatorGraphCtrl, Editor::AnimatorPanel>();
    }

    static void ClickGraph(const wxPoint& point)
    {
        SendMouse(GetGraph(), wxEVT_LEFT_DOWN, point);
        SendMouse(GetGraph(), wxEVT_LEFT_UP, point);
    }

    static void ChooseOnGraph(const wxPoint& point, const wxString& item)
    {
        PanelAnswers answers;
        answers.Item = item;
        SendMouse(GetGraph(), wxEVT_RIGHT_DOWN, point);
        assert(answers.Item.empty());
    }

    static void PressDeleteOnGraph()
    {
        wxKeyEvent key(wxEVT_KEY_DOWN);
        key.m_keyCode = WXK_DELETE;
        GetGraph().ProcessWindowEvent(key);
    }

    // The name of the state selected on the graph, empty when none is.
    std::string GetSelectedState() const
    {
        const Editor::AnimatorGraphSelection& selection = GetGraph().GetSelection();
        const CoreEngine::AnimatorState* state = GetController().GetState(selection.State);
        return selection.Kind == Editor::AnimatorGraphSelectionKind::State && state != nullptr ? state->Name : "";
    }

    // Empty places of the graph, for the states the test makes
    static wxPoint GetPlace(int place) { return wxPoint(480, 25 + 40 * place); }
    // The first state, where the graph puts it by itself
    static wxPoint GetIdlePlace() { return wxPoint(270, 78); }

    // The state machine of MakeAnimatedNode in the Animator panel.
    void ShowStatesToEdit()
    {
        MakeAnimatedNode();
        ShowTab(0);
    }

    void CheckUndoSelectedState()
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
    void CheckSelectionFollowsState()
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
    void CheckUndoWhileDraggingState()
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
    void CheckUndoWhileLinking()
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
    size_t GetSelectedTarget() const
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
    void ClickArrow(int place, size_t target) const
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
    void CheckSelectionFollowsTransition()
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
    void CheckSelectionFollowsTrack()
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
    static void EnterInSpin(bool hasTooltip, const wxString& value)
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
    void CheckEnterInSpinFields()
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

    static void ChangeSelectionField(const wxString& label, const wxVariant& value)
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

    void CheckUndoStateSteps()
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
    void CheckUndoSameFieldOfTwoAnimators()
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
