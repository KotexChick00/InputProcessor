#include <Editor/EditorApplication.hpp>
#include <Editor/Animation/AnimationEditing.hpp>
#include <Editor/Animation/TrackTargets.hpp>
#include <Editor/Camera/EditorCameraScript.hpp>
#include <Editor/Scene/ModelExport.hpp>
#include <Editor/Scene/ModelImport.hpp>
#include <Editor/Scene/NodeBounds.hpp>
#include <Editor/Viewport/FrameStatistics.hpp>
#include <Editor/Viewport/ViewportPicker.hpp>
#include <Editor/Window/WxEditorWindow.hpp>
#include <ECS/ComponentContainer.hpp>
#include <ECS/EntityManager.hpp>
#include <Input/KeyboardInput.hpp>
#include <Logger/Logger.hpp>
#include <Systems/Renderer/CameraManager.hpp>
#include <Systems/Renderer/LightManager.hpp>
#include <Systems/Renderer/Components/CameraComponent.hpp>
#include <Systems/Script/ScriptComponent.hpp>
#include <Systems/Transform/TransformComponent.hpp>
#include <algorithm>
#include <exception>
#include <filesystem>
#include <format>

namespace Editor
{
    using CoreEngine::KeyboardKey;
    using CoreEngine::MouseButton;
    using CoreEngine::Node;

    namespace
    {
        constexpr float ClickDragThreshold = 4.0f; // Pixels: a longer move is a drag, not a click
        // Components of one type that the ECS can hold; every node has two of its own (Node and Transform), and a model
        // that doesn't fit is merged into one node. The margin is for the editor's actors and what the user adds next.
        constexpr size_t EntityCapacity = CoreEngine::ECS::COMPONENT_COUNT_PER_CHUNK * CoreEngine::ECS::MAX_COMPONENT_CHUNK_COUNT;
        constexpr size_t EntityMargin = 64;

        // ", 2 warnings (see the log)" for the status bar, nothing when there are none.
        std::string DescribeWarnings(size_t count)
        {
            return count == 0 ? std::string() : std::format(", {} warning{} (see the log)", count, count == 1 ? "" : "s");
        }

        // ": 2 tracks lost their node" for the status bar, nothing when none did.
        std::string DescribeLostTracks(size_t count)
        {
            if (count == 0)
            {
                return std::string();
            }
            return count == 1 ? ": 1 track lost its node" : std::format(": {} tracks lost their node", count);
        }

        std::string GetFileName(const std::string& path)
        {
            return path.substr(path.find_last_of("/\\") + 1);
        }

        // However the two paths (UTF-8) are written. False when one of the files doesn't exist.
        bool IsSameFile(const std::string& a, const std::string& b)
        {
            std::error_code error;
            const std::filesystem::path first(std::u8string(a.begin(), a.end()));
            const std::filesystem::path second(std::u8string(b.begin(), b.end()));
            return std::filesystem::equivalent(first, second, error);
        }

        // Compares addresses only: node may be gone.
        bool IsInTree(const Node& tree, const Node* node)
        {
            return &tree == node || std::ranges::any_of(tree.GetChildren(), [node](const Unique<Node>& child) {
                return IsInTree(*child, node);
            });
        }

        const char* GetDragName(GizmoMode mode)
        {
            switch (mode)
            {
            case GizmoMode::Rotate: return "Rotate";
            case GizmoMode::Scale:  return "Scale";
            default:                return "Translate";
            }
        }
    }

    EditorApplication::EditorApplication(CoreEngine::ApplicationConfiguration& configuration, WxEditorWindow& window)
        : Application(configuration)
        , mWindow(&window)
        , mHistory([this](const Node& node) {
            mSelected = mSelected == &node ? nullptr : mSelected;
            mWindow->NodeRemoving(node);
        })
    { }

    void EditorApplication::OnInitClient()
    {
        CoreEngine::LightManager::GetInstance().SetAmbient(CoreEngine::ColorRGBA(0.15f, 0.15f, 0.18f));
        CreateEditorCamera();
        mGrid.Create(GetConfiguration().RendererConfig);
        mGizmo.Create(GetConfiguration().RendererConfig);
        mLightGizmo.Create(GetConfiguration().RendererConfig);
        mBoundsGizmo.Create(GetConfiguration().RendererConfig);
        NewScene();
        mWindow->AttachEditor(this);
        mWindow->ShowGizmoMode(mGizmo.GetMode());
        IP_CLIENT_DEBUG("Editor initialized");
    }

    void EditorApplication::OnLoopClient()
    {
        HandleViewportInput();
        mWindow->TickAnimationPanels(GetTime()->GetDeltaTime());
        if (mFrameStatistics.AddFrame(GetTime()->GetDeltaTime()))
        {
            mWindow->SetFrameStatisticsText(mFrameStatistics.Format());
        }
    }

    // The panels stop using the scene before it is destroyed; the camera actor goes with the ECS shutdown.
    void EditorApplication::OnShutdownClient()
    {
        mWindow->DetachEditor();
        mSelected = nullptr;
        mHistory.Clear(); // It keeps meshes, whose buffers go while there is a GL context
        mSceneRoot.reset();
        mCameraScript = nullptr;
        mTextures.Clear(); // The renderer frees the textures
    }

    void EditorApplication::CreateEditorCamera()
    {
        mCameraActor = CoreEngine::ECS::CreateActor();
        mCameraActor.AddComponent<CoreEngine::TransformComponent>();
        mCameraActor.AddComponent<CoreEngine::CameraComponent>()->SetPerspective(
            glm::radians(60.0f), EditorCameraScript::MinNearClip, EditorCameraScript::MinFarClip
        ); // The script moves the clip planes
        mCameraScript = CoreEngine::ScriptComponent::AddTo<EditorCameraScript>(mCameraActor, GetInput(), *mWindow);
        CoreEngine::CameraManager::GetInstance().SetMainCamera(mCameraActor.GetID());
    }

    void EditorApplication::HandleViewportInput()
    {
        const CoreEngine::InputState& input = GetInput();
        const CoreEngine::CameraComponent* camera = mCameraActor.GetComponent<CoreEngine::CameraComponent>();
        if (input.KeyboardInput == nullptr || input.MouseInput == nullptr || camera == nullptr)
        {
            return;
        }

        // Keys reach the input only while the viewport has the focus. W / E / R / F are free while not flying.
        CoreEngine::KeyboardInput& keyboard = *input.KeyboardInput;
        CoreEngine::MouseInput& mouse = *input.MouseInput;
        const bool flying = mouse.CheckIsHeld(MouseButton::Button2);
        if (!flying && !mGizmo.IsDragging())
        {
            if (keyboard.CheckIsSinglePressed(KeyboardKey::W))
            {
                SetGizmoMode(GizmoMode::Translate);
            }
            if (keyboard.CheckIsSinglePressed(KeyboardKey::E))
            {
                SetGizmoMode(GizmoMode::Rotate);
            }
            if (keyboard.CheckIsSinglePressed(KeyboardKey::R))
            {
                SetGizmoMode(GizmoMode::Scale);
            }
            if (keyboard.CheckIsSinglePressed(KeyboardKey::F))
            {
                FocusSelected();
            }
            if (keyboard.CheckIsSinglePressed(KeyboardKey::Delete))
            {
                DeleteNode(mSelected);
            }
            if (keyboard.CheckIsSinglePressed(KeyboardKey::Escape))
            {
                Select(nullptr);
            }
        }

        const glm::vec2 position(mouse.GetPositionX(), mouse.GetPositionY());
        const glm::vec2 viewportSize = mWindow->GetViewportSize();
        mGizmo.Update(mSelected, *camera, position, viewportSize);
        mLightGizmo.Update(mSelected, *camera);
        mBoundsGizmo.Update(mSelected, *camera, viewportSize);
        mGrid.Update(*camera);

        // A handle takes the left button first; otherwise a click (press and release without dragging) selects.
        if (mGizmo.IsDragging())
        {
            if (mouse.CheckIsHeld(MouseButton::Button1))
            {
                const bool snap = keyboard.CheckIsHeld(KeyboardKey::LeftControl) || keyboard.CheckIsHeld(KeyboardKey::RightControl);
                mHandleMoved = mHandleMoved || position != mClickStart;
                if (mHandleMoved)
                {
                    mGizmo.Drag(position, snap); // Not for a click: even a move by nothing rounds the values
                }
            }
            else
            {
                FinishDrag();
            }
            return;
        }

        if (mouse.CheckIsSinglePressed(MouseButton::Button1) && !flying)
        {
            mClickPending = !mGizmo.BeginDrag(position);
            mClickStart = position;
            mHandleMoved = false;
        }
        if (mClickPending && glm::length(position - mClickStart) > ClickDragThreshold)
        {
            mClickPending = false;
        }
        if (mClickPending && mouse.GetMouseButtonState(MouseButton::Button1) == CoreEngine::MouseButtonState::Released)
        {
            mClickPending = false;
            if (mSceneRoot)
            {
                Select(ViewportPicker::Pick(*mSceneRoot, *camera, position, viewportSize));
            }
        }
    }

    bool EditorApplication::ContainsNode(const Node* node) const
    {
        return node != nullptr && mSceneRoot && IsInTree(*mSceneRoot, node);
    }

    const CoreEngine::ColorRGBA& EditorApplication::GetAmbient() const
    {
        return CoreEngine::LightManager::GetInstance().GetAmbient();
    }

    void EditorApplication::SetAmbient(const CoreEngine::ColorRGBA& ambient)
    {
        CoreEngine::LightManager::GetInstance().SetAmbient(ambient);
    }

    const CoreEngine::EnvironmentSettings& EditorApplication::GetEnvironmentSettings() const
    {
        return CoreEngine::LightManager::GetInstance().GetEnvironmentSettings();
    }

    void EditorApplication::SetEnvironmentSettings(const CoreEngine::EnvironmentSettings& settings)
    {
        CoreEngine::LightManager::GetInstance().SetEnvironmentSettings(settings);
    }

    const CoreEngine::ShadowSettings& EditorApplication::GetShadowSettings() const
    {
        return CoreEngine::LightManager::GetInstance().GetShadowSettings();
    }

    void EditorApplication::SetShadowSettings(const CoreEngine::ShadowSettings& settings)
    {
        CoreEngine::LightManager::GetInstance().SetShadowSettings(settings);
    }

    CoreEngine::ToneMappingSpec EditorApplication::GetToneMapping() const
    {
        return CoreEngine::LightManager::GetInstance().GetToneMapping();
    }

    void EditorApplication::SetToneMapping(CoreEngine::ToneMappingSpec toneMapping)
    {
        CoreEngine::LightManager::GetInstance().SetToneMapping(toneMapping);
    }

    float EditorApplication::GetViewportExposure() const
    {
        const CoreEngine::CameraComponent* camera = mCameraActor.GetComponent<CoreEngine::CameraComponent>();
        return camera != nullptr ? camera->GetExposure() : 0.0f;
    }

    void EditorApplication::SetViewportExposure(float exposure)
    {
        if (CoreEngine::CameraComponent* camera = mCameraActor.GetComponent<CoreEngine::CameraComponent>())
        {
            camera->SetExposure(exposure);
        }
    }

    void EditorApplication::NewScene(bool withDefaultContent)
    {
        mSelected = nullptr;
        if (mSceneRoot)
        {
            mWindow->NodeRemoving(*mSceneRoot);
        }
        mHistory.Clear();
        mSceneRoot.reset();
        mSceneRoot = Node::Create("Scene");
        if (withDefaultContent)
        {
            NodePresets::CreateDefaultScene(*mSceneRoot);
        }
        mHistory.Reset(*mSceneRoot);
        mSceneFile.clear();
        ShowHistory();
        ResetCamera();
        mWindow->RefreshScene();
    }

    bool EditorApplication::ImportModel(const std::string& path)
    {
        if (!mSceneRoot)
        {
            return false;
        }

        const size_t used = CoreEngine::ECS::EntityManager::GetInstance().GetAliveCount();
        if (used + EntityMargin >= EntityCapacity)
        {
            mWindow->SetStatusText("The scene is full, can't add a model");
            return false;
        }

        // The importer creates the model's textures through the resource manager the texture library already reaches.
        CoreEngine::BaseResourceManager* resources = mTextures.GetResourceManager();

        const bool isNew = mSceneRoot->GetChildCount() == 0 && !IsSceneChanged();
        ModelImportResult result;
        try
        {
            const std::string name = MakeUniqueChildName(*mSceneRoot, ModelImport::GetModelName(path));
            const SceneChooser chooseScene = [this](const std::vector<std::string>& names, size_t defaultScene) {
                return mWindow->AskForScene(names, defaultScene);
            };
            result = ModelImport::Load(
                path, *mSceneRoot, name, resources, EntityCapacity - EntityMargin - used, chooseScene
            );
        }
        catch (const std::exception& error)
        {
            IP_CLIENT_ERROR("Importing '{}' failed: {}", path, error.what());
        }

        if (result.Cancelled)
        {
            mWindow->SetStatusText(std::format("Opening '{}' was cancelled", path));
            return true;
        }
        if (result.Root == nullptr)
        {
            mWindow->SetStatusText(std::format("Couldn't open '{}'", path));
            return false;
        }

        // The importer made the textures itself: tell the library where they came from, so the Inspector shows them
        for (const ModelTexture& texture : result.Textures)
        {
            mTextures.Register(texture.Texture, texture.Origin);
        }

        CommitEdit("Open " + GetFileName(path));
        if (isNew)
        {
            mHistory.MarkClean(); // Alone in the scene, the model is what its file holds
            mSceneFile = path;
        }
        mSelected = result.Root;
        mWindow->RefreshScene();
        FocusSelected();
        const std::string notes = (result.Flattened ? " (merged into one node: too many nodes)" : "") + DescribeWarnings(result.Warnings.size());
        mWindow->SetStatusText(std::format("Opened '{}' in {:.1f} ms: {} nodes, {} meshes, {} vertices, {} triangles{}", result.Root->GetName(), result.LoadMilliseconds, result.NodeCount, result.MeshCount, result.VertexCount, result.TriangleCount, notes));
        return true;
    }

    bool EditorApplication::ExportScene(const std::string& path, const Model::MeshExportOptions& mesh)
    {
        return mSceneRoot != nullptr && Export(path, *mSceneRoot, mesh);
    }

    bool EditorApplication::ExportSelected(const std::string& path, const Model::MeshExportOptions& mesh)
    {
        return mSelected != nullptr && Export(path, *mSelected, mesh);
    }

    void EditorApplication::StopAnimations()
    {
        if (AnimationEditing::StopAnimators(*mSceneRoot))
        {
            RefreshInspector();
        }
    }

    bool EditorApplication::Export(const std::string& path, const Node& node, const Model::MeshExportOptions& mesh)
    {
        mWindow->FinishEditing(); // The file holds that value too
        StopAnimations();
        ModelExportResult result;
        try
        {
            result = ModelExport::Save(path, node, mTextures, mesh);
        }
        catch (const std::exception& error)
        {
            IP_CLIENT_ERROR("Exporting '{}' failed: {}", path, error.what());
        }

        if (!result.Succeeded)
        {
            mWindow->SetStatusText(std::format("Couldn't export '{}'", path));
            return false;
        }
        if (&node == mSceneRoot.get() && result.HoldsScene && result.Warnings.empty())
        {
            mHistory.MarkSaved();
            mSceneFile = path;
        }
        else if (IsSameFile(path, mSceneFile))
        {
            mHistory.MarkUnsaved(); // A part of the scene took the place of the whole
            mSceneFile.clear();
        }
        mWindow->SetStatusText(
            std::format(
                "Exported '{}': {} nodes, {} meshes{}",
                GetFileName(path),
                result.NodeCount,
                result.MeshCount,
                DescribeWarnings(result.Warnings.size())
            )
        );
        return true;
    }

    Node* EditorApplication::CreateNode(NodePreset preset, Node* parent)
    {
        if (!mSceneRoot)
        {
            return nullptr;
        }
        if (!ContainsNode(parent))
        {
            // Not the selected node: that is the one just created, and it would hold the next one
            parent = mSceneRoot.get();
        }

        Node* node = parent->CreateChild(MakeUniqueChildName(*parent, GetNodePresetName(preset)));
        NodePresets::Apply(*node, preset);

        // New objects at the root appear where the camera looks (resting on the ground); lights and cameras keep
        // the place of their preset.
        const bool isObject = preset == NodePreset::Empty || preset == NodePreset::Cube || preset == NodePreset::Plane || preset == NodePreset::Sphere || preset == NodePreset::Cylinder;
        if (parent == mSceneRoot.get() && mCameraScript != nullptr && isObject)
        {
            const glm::vec3 pivot = mCameraScript->GetPivot();
            const float height = preset == NodePreset::Plane || preset == NodePreset::Empty ? 0.0f : 0.5f;
            node->GetComponent<CoreEngine::TransformComponent>()->SetPosition(glm::vec3(pivot.x, height, pivot.z));
        }

        CommitEdit("Create " + node->GetName());
        mSelected = node;
        mWindow->RefreshScene();
        mWindow->SetStatusText(std::format("Created '{}'", node->GetName()));
        return node;
    }

    void EditorApplication::DeleteNode(Node* node)
    {
        if (!ContainsNode(node) || node == mSceneRoot.get())
        {
            return;
        }

        if (mSelected == node || node->IsAncestorOf(mSelected))
        {
            mSelected = nullptr; // Not the parent: pressing Delete once more would delete it too
        }
        const std::string name = node->GetName();
        mWindow->NodeRemoving(*node);
        node->GetParent()->DestroyChild(node);
        CommitEdit("Delete " + name);
        mWindow->RefreshScene();
        mWindow->SetStatusText(std::format("Deleted '{}'", name));
    }

    bool EditorApplication::RenameNode(Node* node, const std::string& name)
    {
        if (!ContainsNode(node) || name.empty() || node->GetName() == name)
        {
            return false;
        }
        TrackTargets tracks(*node);
        const std::string oldName = node->GetName();
        node->SetName(name);
        if (tracks.GetLostCount() > 0)
        {
            node->SetName(oldName);
            mWindow->SetStatusText(
                std::format("Can't rename to '{}': an animation finds its node by the names on the way there", name)
            );
            return false;
        }
        tracks.Follow();
        CommitEdit("Rename " + oldName);
        mWindow->RefreshScene();
        mWindow->SetStatusText(std::format("Renamed '{}' to '{}'", oldName, name));
        return true;
    }

    bool EditorApplication::ReparentNode(Node* node, Node* newParent)
    {
        if (!ContainsNode(node) || !ContainsNode(newParent) || node == mSceneRoot.get() || node->GetParent() == newParent)
        {
            return false;
        }
        StopAnimations();
        TrackTargets tracks(*node, newParent);
        const std::string name = MakeUniqueChildName(*newParent, node->GetName());
        if (!node->SetParent(newParent, true))
        {
            return false;
        }
        node->SetName(name);
        const size_t lost = tracks.GetLostCount();
        tracks.Follow();
        CommitEdit("Move " + name);
        mWindow->RefreshScene();
        mWindow->SetStatusText(std::format("Moved '{}'{}", name, DescribeLostTracks(lost)));
        return true;
    }

    void EditorApplication::CommitEdit(const std::string& name, const std::string& mergeKey)
    {
        if (mHistory.Commit({name, mergeKey, GetTime()->GetTimeNow()}))
        {
            ShowHistory();
        }
    }

    void EditorApplication::NotifyComponentsChanged(const std::string& name, const std::string& mergeKey)
    {
        CommitEdit(name, mergeKey);
        RefreshInspector();
    }

    bool EditorApplication::Undo()
    {
        return StepHistory(false);
    }

    bool EditorApplication::Redo()
    {
        return StepHistory(true);
    }

    bool EditorApplication::StepHistory(bool redo)
    {
        const std::string command = redo ? "redo" : "undo";
        if (mGizmo.IsDragging() || mWindow->IsDraggingKey())
        {
            mWindow->SetStatusText(std::format("Can't {} while dragging", command));
            return false;
        }
        mWindow->FinishEditing(); // That value is the last edit, the one Undo takes back

        const float now = GetTime()->GetTimeNow();
        mHistory.CommitUncommitted(now); // The pose is off while it compares, so the animators go on
        if ((redo ? mHistory.GetRedoName() : mHistory.GetUndoName()).empty())
        {
            ShowHistory();
            mWindow->SetStatusText(std::format("Nothing to {}", command));
            return false; // Nothing changes, so what is being watched goes on
        }
        StopAnimations();
        redo ? mHistory.Redo(now) : mHistory.Undo(now);
        ShowHistory();
        if (Node* restored = mHistory.GetRestoredNode())
        {
            mSelected = restored;
        }
        mWindow->RefreshScene();
        mWindow->SetStatusText(
            redo ? std::format("Redid '{}'", mHistory.GetUndoName()) : std::format("Undid '{}'", mHistory.GetRedoName())
        );
        return true;
    }

    void EditorApplication::ShowHistory()
    {
        mWindow->ShowHistory(mHistory.GetUndoName(), mHistory.GetRedoName());
    }

    void EditorApplication::FinishDrag()
    {
        if (!mGizmo.IsDragging() || mSelected == nullptr)
        {
            return;
        }
        mGizmo.EndDrag();
        CommitEdit(std::format("{} {}", GetDragName(mGizmo.GetMode()), mSelected->GetName()));
        mWindow->RefreshInspector();
    }

    void EditorApplication::RefreshInspector()
    {
        mWindow->RefreshInspector();
    }

    void EditorApplication::Select(Node* node)
    {
        if (node != nullptr && !ContainsNode(node))
        {
            node = nullptr;
        }
        if (node == mSelected)
        {
            return;
        }
        FinishDrag(); // It drags the node selected so far
        mSelected = node;
        mWindow->RefreshSelection();
    }

    void EditorApplication::FocusSelected()
    {
        if (mCameraScript == nullptr || mSelected == nullptr)
        {
            return;
        }

        glm::vec3 target(0.0f);
        float radius = 0.5f;
        glm::vec3 minimum;
        glm::vec3 maximum;
        if (NodeBounds::GetWorldBounds(*mSelected, minimum, maximum))
        {
            // Frame the meshes (a model's root has none of its own)
            target = (minimum + maximum) * 0.5f;
            radius = 0.5f * glm::length(maximum - minimum);
        }
        else if (const CoreEngine::TransformComponent* transform = mSelected->GetComponent<CoreEngine::TransformComponent>())
        {
            const glm::mat4& model = transform->GetModelMatrix();
            target = glm::vec3(model[3]);
            radius = std::max(0.5f, 0.5f * std::max({glm::length(glm::vec3(model[0])), glm::length(glm::vec3(model[1])), glm::length(glm::vec3(model[2]))}));
        }
        mCameraScript->Focus(target, radius);
    }

    void EditorApplication::ResetCamera()
    {
        if (mCameraScript != nullptr)
        {
            mCameraScript->Reset();
        }
    }

    void EditorApplication::SetGizmoMode(GizmoMode mode)
    {
        mGizmo.SetMode(mode);
        mWindow->ShowGizmoMode(mGizmo.GetMode());
    }

    std::string EditorApplication::MakeUniqueChildName(const Node& parent, const std::string& name)
    {
        std::string candidate = name;
        for (int index = 1; parent.FindChild(candidate) != nullptr; ++index)
        {
            candidate = std::format("{} ({})", name, index);
        }
        return candidate;
    }
}
