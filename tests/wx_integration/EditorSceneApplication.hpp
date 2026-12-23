#pragma once
#include "../ActiveAssert.hpp"
#include <Application/Application.hpp>
#include <Editor/Animation/AnimationEditing.hpp>
#include <Editor/EditorApplication.hpp>
#include <Editor/Inspectors/AnimatorInspector.hpp>
#include <Editor/Panels/AnimationPanel.hpp>
#include <Editor/Panels/AnimatorPanel.hpp>
#include <Editor/Panels/HierarchyPanel.hpp>
#include <Editor/Panels/InspectorPanel.hpp>
#include <Editor/Viewport/ViewportPicker.hpp>
#include <Editor/Window/WxEditorWindow.hpp>
#include <Scene/Node.hpp>
#include <Systems/Animation/AnimationTrack.hpp>
#include <Systems/Animation/AnimatorComponent.hpp>
#include <Systems/Renderer/CameraManager.hpp>
#include <Systems/Renderer/Components/CameraComponent.hpp>
#include <Systems/Renderer/Components/SkyboxComponent.hpp>
#include <Systems/Transform/TransformComponent.hpp>
#include <glm/glm.hpp>
#include <wx/button.h>
#include <wx/frame.h>
#include <wx/menu.h>
#include <wx/propgrid/propgrid.h>
#include <wx/textctrl.h>
#include <wx/toplevel.h>
#include <wx/treectrl.h>
#include <cmath>
#include <filesystem>
#include <functional>
#include <string>
#include <vector>

// The Editor's window with the answer to its question given by the test: a dialog would wait for a click.
class AnsweringEditorWindow : public Editor::WxEditorWindow
{
public:
    bool Answer = false; // true: throw the scene away
    int Questions = 0;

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

    // Presses the mouse on the X arrow of the node, moves it and lets go: a frame each.
    void DragArrow(CoreEngine::Node& node, float pixels)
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

        Editor::WxEditorMouseInput& mouse = mAnswers->GetMouse();
        mouse.MoveTo(arrow.x, arrow.y);
        mouse.NotifyButtonDown(CoreEngine::MouseButton::Button1);
        EditorApplication::OnLoopClient();
        mouse.Update();
        mouse.MoveTo(arrow.x + pixels, arrow.y);
        EditorApplication::OnLoopClient();
        mouse.Update();
        mouse.NotifyButtonUp(CoreEngine::MouseButton::Button1);
        EditorApplication::OnLoopClient();
        mouse.Update();
        assert(GetSelected() == &node); // It was the arrow, not a click beside it
    }

    void CheckWhatChangesTheScene()
    {
        assert(AsksAfter([this](CoreEngine::Node&) { CreateNode(Editor::NodePreset::Empty, nullptr); }));
        assert(AsksAfter([this](CoreEngine::Node& cube) { DeleteNode(&cube); }));
        assert(AsksAfter([this](CoreEngine::Node& cube) { RenameNode(&cube, "Box"); }));
        assert(AsksAfter([this](CoreEngine::Node& cube) { ReparentNode(&cube, GetSceneRoot()->FindChild("Sphere")); }));
        assert(AsksAfter([this](CoreEngine::Node&) { NotifyComponentsChanged(); }));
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
    int mFrame = 0;
};
