#pragma once
#include "../../ActiveAssert.hpp"
#include <Application/Application.hpp>
#include <Editor/EditorApplication.hpp>
#include <Editor/Panels/HierarchyPanel.hpp>
#include <Editor/Panels/InspectorPanel.hpp>
#include <Editor/Panels/LightingPanel.hpp>
#include <Editor/Window/WxEditorWindow.hpp>
#include <Scene/Node.hpp>
#include <Systems/Renderer/CameraManager.hpp>
#include <Systems/Renderer/Components/CameraComponent.hpp>
#include <Systems/Renderer/LightManager.hpp>
#include <Systems/Transform/TransformComponent.hpp>
#include <glm/glm.hpp>
#include <wx/propgrid/propgrid.h>
#include <wx/textctrl.h>
#include <wx/toplevel.h>
#include <wx/treectrl.h>
#include <algorithm>
#include <cmath>
#include <iostream>
#include <string>
#include <vector>

// The Editor with its real window and panels: what only goes wrong when a property grid, the selection and the editor
// camera work together. A panel is rebuilt between two frames, so every step waits a few of them for the one before.
class EditorWindowApplication : public Editor::EditorApplication
{
public:
    EditorWindowApplication(CoreEngine::ApplicationConfiguration& config, Editor::WxEditorWindow& window)
        : EditorApplication(config, window)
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
        switch (mFrame / FramesPerStep)
        {
        case 1:
            mFirst = CreateCube(1);
            mSecond = CreateCube(2);
            Select(mFirst);
            break;
        case 2:
            TypePositionX("50");
            Select(mSecond);
            break;
        case 3:
            // The value belongs to the node it was typed for, not to the one selected when the grid lets go of it
            assert(GetPositionX(*mFirst) == 50 && GetPositionX(*mSecond) == 2);
            TypePositionX("60");
            DeleteNode(mSecond);
            mSecond = nullptr;
            Select(mFirst);
            break;
        case 4:
            assert(GetPositionX(*mFirst) == 50); // What was typed for a deleted node goes nowhere
            CheckDeleteSelectsNothing();
            CheckFocusShowsTheWholeNode();
            CheckSkyLightingFields();
            CreateBranches();
            break;
        case 5: CollapseBranchesThenRename(); break;
        case 6:
            CheckBranchesStayCollapsed();
            DeleteNode(FindNode("Closed"));
            break;
        case 7: Undo(); break;
        case 8:
            // The node is a new one, the branch is the one the user closed
            CheckBranchesStayCollapsed();
            CreateNode(Editor::NodePreset::Empty, FindNode("Closed"));
            break;
        case 9:
            // A node added to a closed branch is selected, so it is shown
            assert(GetTree()->IsExpanded(FindItem("Closed")));
            GetTree()->Collapse(GetTree()->GetRootItem());
            Select(nullptr);
            assert(RenameNode(FindNode("Other"), "Last"));
            break;
        case 10:
            assert(!GetTree()->IsExpanded(GetTree()->GetRootItem()));
            // wx frees the validators of its number fields when it ends, but goes on using them when the next window of
            // this process starts it again (static s_ptr in WX_PG_DOGETVALIDATOR_ENTRY). So these are never freed.
            wxPGGlobalVars->m_arrValidators.clear();
            checked = true;
            RequestClose();
            break;
        default: break;
        }
    }

private:
    // Closed > Inner > Leaf, Open > Child, and a node beside them.
    void CreateBranches()
    {
        CoreEngine::Node* closed = CreateNamed("Closed", nullptr);
        CreateNamed("Leaf", CreateNamed("Inner", closed));
        CreateNamed("Child", CreateNamed("Open", nullptr));
        CreateNamed("Beside", nullptr);
    }

    CoreEngine::Node* CreateNamed(const std::string& name, CoreEngine::Node* parent)
    {
        CoreEngine::Node* node = CreateNode(Editor::NodePreset::Empty, parent);
        assert(RenameNode(node, name));
        return node;
    }

    void CollapseBranchesThenRename()
    {
        Select(nullptr);
        GetTree()->Collapse(FindItem("Inner"));
        GetTree()->Collapse(FindItem("Closed"));
        assert(RenameNode(FindNode("Beside"), "Other"));
    }

    // Leaves them as it found them.
    void CheckBranchesStayCollapsed()
    {
        wxTreeCtrl* tree = GetTree();
        assert(!tree->IsExpanded(FindItem("Closed")) && tree->IsExpanded(FindItem("Open")));
        tree->Expand(FindItem("Closed"));
        assert(!tree->IsExpanded(FindItem("Inner"))); // Closed inside a closed branch
        tree->Collapse(FindItem("Closed"));
    }

    // A child of the scene root, or null.
    CoreEngine::Node* FindNode(const std::string& name)
    {
        for (const auto& child : GetSceneRoot()->GetChildren())
        {
            if (child->GetName() == name)
            {
                return child.get();
            }
        }
        return nullptr;
    }

    static wxTreeCtrl* GetTree()
    {
        Editor::HierarchyPanel* hierarchy = nullptr;
        for (wxWindow* window : wxTopLevelWindows)
        {
            hierarchy = hierarchy != nullptr ? hierarchy : FindWindow<Editor::HierarchyPanel>(window);
        }
        assert(hierarchy);
        auto* tree = FindWindow<wxTreeCtrl>(hierarchy);
        assert(tree);
        return tree;
    }

    static wxTreeItemId FindItem(const wxString& name)
    {
        const wxTreeCtrl* tree = GetTree();
        std::vector<wxTreeItemId> open{tree->GetRootItem()};
        while (!open.empty())
        {
            const wxTreeItemId item = open.back();
            open.pop_back();
            if (tree->GetItemText(item) == name)
            {
                return item;
            }
            wxTreeItemIdValue cookie;
            for (wxTreeItemId child = tree->GetFirstChild(item, cookie); child.IsOk();
                 child = tree->GetNextChild(item, cookie))
            {
                open.push_back(child);
            }
        }
        assert(false && "no such item");
        return wxTreeItemId();
    }

    CoreEngine::Node* CreateCube(float positionX)
    {
        CoreEngine::Node* node = CreateNode(Editor::NodePreset::Cube, GetSceneRoot());
        node->GetComponent<CoreEngine::TransformComponent>()->SetPosition(glm::vec3(positionX, 0, 0));
        return node;
    }

    static float GetPositionX(const CoreEngine::Node& node)
    {
        return node.GetComponent<CoreEngine::TransformComponent>()->GetPosition().x;
    }

    template <typename T>
    static T* FindWindow(wxWindow* window)
    {
        if (T* found = dynamic_cast<T*>(window))
        {
            return found;
        }
        for (wxWindow* child : window->GetChildren())
        {
            if (T* found = FindWindow<T>(child))
            {
                return found;
            }
        }
        return nullptr;
    }

    // Types a value in the Position X field of the Inspector and leaves it there, without Enter.
    static void TypePositionX(const wxString& value)
    {
        Editor::InspectorPanel* inspector = nullptr;
        for (wxWindow* window : wxTopLevelWindows)
        {
            inspector = inspector != nullptr ? inspector : FindWindow<Editor::InspectorPanel>(window);
        }
        assert(inspector);
        auto* grid = FindWindow<wxPropertyGrid>(inspector);
        assert(grid);
        for (wxPropertyGridIterator it = grid->GetIterator(wxPG_ITERATE_ALL); !it.AtEnd(); it++)
        {
            const wxPGProperty* property = *it;
            if (property->GetLabel() == "X" && property->GetParent()->GetLabel() == "Position")
            {
                grid->SelectProperty(property, true);
                wxTextCtrl* text = grid->GetEditorTextCtrl();
                assert(text);
                text->SetValue(value);
                return;
            }
        }
        assert(false && "no Position X field");
    }

    // Deleting again and again must stop at the node the user chose, not go on with its parents.
    void CheckDeleteSelectsNothing()
    {
        CoreEngine::Node* child = CreateNode(Editor::NodePreset::Cube, mFirst);
        const CoreEngine::Node* grandchild = CreateNode(Editor::NodePreset::Cube, child);
        assert(GetSelected() == grandchild);
        DeleteNode(GetSelected());
        assert(GetSelected() == nullptr);
        DeleteNode(GetSelected());
        assert(mFirst->GetChildCount() == 1 && mFirst->GetChild(0) == child);

        CoreEngine::Node* other = CreateCube(3);
        Select(child);
        DeleteNode(other); // Another node than the selected one
        assert(GetSelected() == child);
        CreateNode(Editor::NodePreset::Cube, child);
        DeleteNode(child); // An ancestor of the selected one
        assert(GetSelected() == nullptr);
    }

    // The Lighting pane edits how much the scene's skybox lights the PBR materials.
    static void CheckSkyLightingFields()
    {
        Editor::LightingPanel* panel = nullptr;
        for (wxWindow* window : wxTopLevelWindows)
        {
            panel = panel != nullptr ? panel : FindWindow<Editor::LightingPanel>(window);
        }
        assert(panel);
        auto* grid = FindWindow<wxPropertyGrid>(panel);
        assert(grid);
        const CoreEngine::LightManager& lights = CoreEngine::LightManager::GetInstance();
        wxPGProperty* const enabled = grid->GetPropertyByName("Environment.Sky Lighting");
        wxPGProperty* const intensity = grid->GetPropertyByName("Environment.Sky Intensity");
        assert(enabled && intensity && lights.GetEnvironmentSettings().Enabled);

        grid->ChangePropertyValue(enabled, false);
        assert(!lights.GetEnvironmentSettings().Enabled);
        grid->ChangePropertyValue(enabled, true);
        grid->ChangePropertyValue(intensity, 2.5);
        assert(lights.GetEnvironmentSettings().Enabled && lights.GetEnvironmentSettings().Intensity == 2.5f);
        grid->ChangePropertyValue(intensity, 1.0);
    }

    // The farthest and the nearest corner of a cube of the scene, as distances in front of the camera, and whether
    // every corner is inside the view.
    struct CubeInView
    {
        float Nearest = 0;
        float Farthest = 0;
        bool IsWhole = true;
    };

    static CubeInView LookAtCube(const CoreEngine::Node& cube)
    {
        const CoreEngine::CameraComponent& camera = *CoreEngine::CameraManager::GetInstance().GetMainCamera();
        const glm::mat4& model = cube.GetComponent<CoreEngine::TransformComponent>()->GetModelMatrix();
        CubeInView result;
        for (int corner = 0; corner < 8; ++corner)
        {
            const glm::vec3 local(corner & 1 ? 0.5f : -0.5f, corner & 2 ? 0.5f : -0.5f, corner & 4 ? 0.5f : -0.5f);
            const glm::vec4 view = camera.GetViewMatrix() * model * glm::vec4(local, 1);
            const glm::vec4 clip = camera.GetProjectionMatrix() * view;
            result.IsWhole = result.IsWhole && clip.w > 0 && std::abs(clip.x) <= clip.w && std::abs(clip.y) <= clip.w &&
                std::abs(clip.z) <= clip.w;
            result.Nearest = corner == 0 ? -view.z : std::min(result.Nearest, -view.z);
            result.Farthest = std::max(result.Farthest, -view.z);
        }
        return result;
    }

    // A file without a unit counts one unit as a meter, so a part drawn in millimeters is a kilometer long: it must
    // show like any other when it is opened.
    void CheckFocusShowsTheWholeNode()
    {
        CoreEngine::Node* cube = CreateCube(0);
        auto* transform = cube->GetComponent<CoreEngine::TransformComponent>();
        for (const glm::vec3& size :
             {glm::vec3(0.02f, 0.03f, 0.02f), glm::vec3(1), glm::vec3(1200, 60, 400), glm::vec3(20000, 9000, 15000)})
        {
            transform->SetScale(size);
            Select(cube);
            FocusSelected();
            assert(LookAtCube(*cube).IsWhole);
        }

        // Framing something small beside it doesn't cut the big one off again
        CoreEngine::Node* pebble = CreateCube(0);
        Select(pebble);
        FocusSelected();
        assert(LookAtCube(*pebble).IsWhole);
        const CoreEngine::CameraComponent& camera = *CoreEngine::CameraManager::GetInstance().GetMainCamera();
        assert(
            camera.GetFarClip() >= LookAtCube(*cube).Farthest && camera.GetNearClip() <= LookAtCube(*pebble).Nearest
        );
    }

    int mFrame = 0;
    CoreEngine::Node* mFirst = nullptr;
    CoreEngine::Node* mSecond = nullptr;
};
