#pragma once
#include "../../ActiveAssert.hpp"
#include <glad/glad.h>
#include <Application/Application.hpp>
#include <ECS/SystemManager.hpp>
#include <Editor/EditorApplication.hpp>
#include <Editor/Window/WxEditorViewportCanvas.hpp>
#include <Editor/Window/WxEditorWindow.hpp>
#include <Scene/Node.hpp>
#include <Systems/Renderer/CameraManager.hpp>
#include <Systems/Renderer/Components/CameraComponent.hpp>
#include <Systems/Renderer/RendererSystem.hpp>
#include <glm/glm.hpp>
#include <wx/frame.h>
#include <wx/propgrid/propgrid.h>
#include <wx/toplevel.h>
#include <cmath>
#include <filesystem>
#include <fstream>
#include <iostream>
#include <string>

// The Editor with its real window: a command that fails leaves the scene, its history and the question before losing it
// as they were, the keys of the viewport act only when they may, and a viewport without a pixel breaks nothing.
class EditorCommandApplication : public Editor::EditorApplication
{
public:
    EditorCommandApplication(CoreEngine::ApplicationConfiguration& config, Editor::WxEditorWindow& window)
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
        switch (mFrame / FramesPerStep)
        {
        case 1:
            CheckFailedImport();
            CheckFailedExport();
            CheckRefusedReparent();
            CheckViewportKeys();
            break;
        case 2:
        {
            mCanvas = FindCanvas();
            mCanvasSize = mCanvas->GetSize();
            mCanvas->SetSize(0, 0);
            break;
        }
        case 3:
            CheckViewportWithoutPixels();
            mCanvas->SetSize(mCanvasSize);
            break;
        case 4:
            CheckViewportIsBack();
            // As in EditorWindowApplication: wx must not free the validators of its number fields twice
            wxPGGlobalVars->m_arrValidators.clear();
            checked = true;
            RequestClose();
            break;
        default: break;
        }
    }

private:
    static Editor::WxEditorViewportCanvas* FindCanvas(wxWindow* window = nullptr)
    {
        if (window == nullptr)
        {
            for (wxWindow* top : wxTopLevelWindows)
            {
                if (Editor::WxEditorViewportCanvas* found = FindCanvas(top))
                {
                    return found;
                }
            }
            return nullptr;
        }
        if (auto* canvas = dynamic_cast<Editor::WxEditorViewportCanvas*>(window))
        {
            return canvas;
        }
        for (wxWindow* child : window->GetChildren())
        {
            if (Editor::WxEditorViewportCanvas* found = FindCanvas(child))
            {
                return found;
            }
        }
        return nullptr;
    }

    // ----- Failed commands -----

    // A scene of one cube, made in one step.
    CoreEngine::Node* MakeCubeScene()
    {
        NewScene();
        return CreateNode(Editor::NodePreset::Cube, nullptr);
    }

    // The cube's step is still the only one: what was tried in between added none.
    void CheckOnlyTheCubeToUndo()
    {
        assert(IsSceneChanged());
        assert(Undo());
        assert(GetSceneRoot()->GetChildCount() == 0 && !IsSceneChanged() && !Undo());
        assert(Redo() && GetSceneRoot()->GetChildCount() == 1);
    }

    void CheckFailedImport()
    {
        const std::filesystem::path folder = std::filesystem::temp_directory_path();
        const std::filesystem::path damaged = folder / "input_processor_damaged.glb";
        std::ofstream(damaged, std::ios::binary) << "glTF but nothing of it";

        MakeCubeScene();
        const CoreEngine::Node* cube = GetSelected();
        assert(!ImportModel((folder / "input_processor_no_such_model.glb").string()));
        assert(!ImportModel(damaged.string()));
        assert(GetSceneRoot()->GetChildCount() == 1 && GetSelected() == cube);
        CheckOnlyTheCubeToUndo();

        // Nor does an empty scene count as changed, or as the file, after it
        NewScene();
        assert(!ImportModel(damaged.string()));
        assert(GetSceneRoot()->GetChildCount() == 0 && !IsSceneChanged() && !Undo());
        std::filesystem::remove(damaged);
    }

    // What couldn't be written isn't saved: New Scene and closing the window must still ask.
    void CheckFailedExport()
    {
        const std::filesystem::path blocker = std::filesystem::temp_directory_path() / "input_processor_blocker";
        std::ofstream(blocker) << "a file, not a folder";

        MakeCubeScene();
        for (const char* name : {"scene.glb", "scene.gltf", "scene.stl", "scene.ply", "scene.obj"})
        {
            assert(!ExportScene((blocker / name).string()));
            assert(IsSceneChanged());
        }
        Select(nullptr);
        assert(!ExportSelected((std::filesystem::temp_directory_path() / "input_processor_none.glb").string()));
        CheckOnlyTheCubeToUndo();
        std::filesystem::remove(blocker);
    }

    void CheckRefusedReparent()
    {
        NewScene();
        CoreEngine::Node* parent = CreateNode(Editor::NodePreset::Empty, nullptr);
        CoreEngine::Node* child = CreateNode(Editor::NodePreset::Empty, parent);
        CoreEngine::Node* grandchild = CreateNode(Editor::NodePreset::Empty, child);

        assert(!ReparentNode(parent, parent));
        assert(!ReparentNode(parent, grandchild)); // A cycle would take the branch out of the scene
        assert(!ReparentNode(child, parent));      // Where it is
        assert(!ReparentNode(GetSceneRoot(), parent));
        assert(!ReparentNode(parent, nullptr) && !ReparentNode(nullptr, parent));
        assert(parent->GetParent() == GetSceneRoot() && child->GetParent() == parent);
        assert(grandchild->GetParent() == child && grandchild->GetChildCount() == 0);

        // Three steps made the nodes, and there is no fourth
        for (int step = 0; step < 3; ++step)
        {
            assert(Undo());
        }
        assert(GetSceneRoot()->GetChildCount() == 0 && !Undo());
    }

    // ----- Keys of the viewport -----

    // A press and release, seen by the Editor in a frame of its own.
    void Press(int keyCode)
    {
        Editor::WxEditorViewportCanvas* canvas = FindCanvas();
        assert(canvas != nullptr);
        wxKeyEvent down(wxEVT_KEY_DOWN);
        down.m_keyCode = keyCode;
        canvas->ProcessWindowEvent(down);
        EditorApplication::OnLoopClient();
        wxKeyEvent up(wxEVT_KEY_UP);
        up.m_keyCode = keyCode;
        canvas->ProcessWindowEvent(up);
        mEditorWindow.EndFrame();
    }

    void CheckViewportKeys()
    {
        using Editor::GizmoMode;
        CoreEngine::Node* cube = MakeCubeScene();
        const CoreEngine::Node* other = CreateNode(Editor::NodePreset::Cube, nullptr);
        mEditorWindow.EndFrame();
        for (const auto& [key, mode] :
             {std::pair('E', GizmoMode::Rotate),
              std::pair('R', GizmoMode::Scale),
              std::pair('W', GizmoMode::Translate)})
        {
            Press(key);
            assert(GetGizmoMode() == mode);
        }

        // With the right button held the same keys fly the camera: no mode changes and nothing is deleted
        Select(cube);
        mEditorWindow.GetMouse().NotifyButtonDown(CoreEngine::MouseButton::Button2);
        for (const int key :
             {static_cast<int>('E'), static_cast<int>('R'), static_cast<int>(WXK_DELETE), static_cast<int>(WXK_ESCAPE)})
        {
            Press(key);
        }
        mEditorWindow.GetMouse().NotifyButtonUp(CoreEngine::MouseButton::Button2);
        mEditorWindow.EndFrame();
        assert(GetGizmoMode() == GizmoMode::Translate && GetSelected() == cube);
        assert(GetSceneRoot()->GetChildCount() == 2);

        // Escape lets go of the node; Delete then has nothing to delete
        Press(WXK_ESCAPE);
        assert(GetSelected() == nullptr);
        Press(WXK_DELETE);
        assert(GetSceneRoot()->GetChildCount() == 2);

        // Delete takes the selected node only, and pressed again nothing more
        Select(cube);
        Press(WXK_DELETE);
        Press(WXK_DELETE);
        assert(GetSceneRoot()->GetChildCount() == 1 && GetSceneRoot()->GetChild(0) == other);
        assert(Undo() && GetSceneRoot()->GetChildCount() == 2);
    }

    // ----- A viewport without pixels -----

    static const CoreEngine::CameraComponent& GetCamera()
    {
        const CoreEngine::CameraComponent* camera = CoreEngine::CameraManager::GetInstance().GetMainCamera();
        assert(camera != nullptr);
        return *camera;
    }

    static bool IsFinite(const glm::mat4& matrix)
    {
        for (int column = 0; column < 4; ++column)
        {
            for (int row = 0; row < 4; ++row)
            {
                if (!std::isfinite(matrix[column][row]))
                {
                    return false;
                }
            }
        }
        return true;
    }

    // The splitter can be dragged over the viewport: clicking, panning, zooming and framing then must not leave the
    // camera with numbers that aren't any.
    void CheckViewportWithoutPixels()
    {
        const glm::vec2 size = mEditorWindow.GetViewportSize();
        std::cout << "  editor viewport made " << size.x << " x " << size.y << "\n";
        assert(size.x == 0 && size.y == 0);

        NewScene();
        CoreEngine::Node* cube = CreateNode(Editor::NodePreset::Cube, nullptr);
        Editor::WxEditorViewportCanvas* canvas = mCanvas;
        for (const wxEventType type : {wxEVT_LEFT_DOWN, wxEVT_LEFT_UP})
        {
            wxMouseEvent click(type);
            canvas->ProcessWindowEvent(click);
            EditorApplication::OnLoopClient();
            mEditorWindow.EndFrame();
        }
        Select(cube);

        wxKeyEvent shift(wxEVT_KEY_DOWN);
        shift.m_keyCode = WXK_SHIFT;
        canvas->ProcessWindowEvent(shift);
        wxMouseEvent middle(wxEVT_MIDDLE_DOWN);
        canvas->ProcessWindowEvent(middle);
        wxMouseEvent move(wxEVT_MOTION);
        move.SetPosition(wxPoint(7, 5));
        canvas->ProcessWindowEvent(move);
        wxMouseEvent wheel(wxEVT_MOUSEWHEEL);
        wheel.m_wheelDelta = 120;
        wheel.m_wheelRotation = 120;
        canvas->ProcessWindowEvent(wheel);
        CoreEngine::ECS::SystemManager::GetInstance().Update(0.016f); // Moves the camera and draws
        mEditorWindow.EndFrame();
        wxMouseEvent release(wxEVT_MIDDLE_UP);
        canvas->ProcessWindowEvent(release);
        wxKeyEvent shiftUp(wxEVT_KEY_UP);
        shiftUp.m_keyCode = WXK_SHIFT;
        canvas->ProcessWindowEvent(shiftUp);
        FocusSelected();
        EditorApplication::OnLoopClient();
        mEditorWindow.EndFrame();

        assert(IsFinite(GetCamera().GetViewMatrix()) && IsFinite(GetCamera().GetProjectionMatrix()));
        assert(GetSceneRoot()->GetChildCount() == 1 && GetSelected() == cube);
    }

    // The viewport draws at its old size again, and the cube that was framed is in the middle of it.
    void CheckViewportIsBack()
    {
        const glm::vec2 size = mEditorWindow.GetViewportSize();
        assert(size.x == static_cast<float>(mCanvasSize.x) && size.y == static_cast<float>(mCanvasSize.y));
        const auto viewport =
            CoreEngine::ECS::SystemManager::GetInstance()
                .GetSystem<CoreEngine::RendererSystem>()
                ->GetConfig()
                .ViewPortOptions;
        const wxSize pixels = mCanvas->GetFramebufferSize();
        assert(viewport.Width == static_cast<unsigned int>(pixels.x));
        assert(viewport.Height == static_cast<unsigned int>(pixels.y));
        assert(IsFinite(GetCamera().GetViewMatrix()) && IsFinite(GetCamera().GetProjectionMatrix()));
        assert(std::abs(GetCamera().GetAspectRatio() - size.x / size.y) < 1e-3f);

        // The cube is 1 wide and was framed: its center is in the middle of the view
        const glm::vec3 center =
            glm::vec3(GetSelected()->GetComponent<CoreEngine::TransformComponent>()->GetModelMatrix()[3]);
        const glm::vec4 clip = GetCamera().GetProjectionMatrix() * GetCamera().GetViewMatrix() * glm::vec4(center, 1);
        assert(clip.w > 0 && std::abs(clip.x / clip.w) < 0.01f && std::abs(clip.y / clip.w) < 0.01f);
        assert(glGetError() == GL_NO_ERROR);
    }

    Editor::WxEditorWindow& mEditorWindow;
    Editor::WxEditorViewportCanvas* mCanvas = nullptr;
    wxSize mCanvasSize;
    int mFrame = 0;
};
