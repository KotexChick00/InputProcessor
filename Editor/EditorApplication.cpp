#include <Editor/EditorApplication.hpp>
#include <Editor/Assets/Model/Assimp/AssimpModelImporter.hpp>
#include <Editor/Assets/Model/ModelSceneBuilder.hpp>
#include <Editor/Camera/EditorCameraScript.hpp>
#include <Editor/Viewport/ViewportPicker.hpp>
#include <Editor/Window/WxEditorWindow.hpp>
#include <Input/KeyboardInput.hpp>
#include <Logger/Logger.hpp>
#include <Systems/Renderer/CameraManager.hpp>
#include <Systems/Renderer/LightManager.hpp>
#include <Systems/Renderer/Components/CameraComponent.hpp>
#include <Systems/Script/ScriptComponent.hpp>
#include <Systems/Transform/TransformComponent.hpp>
#include <algorithm>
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
    }

    EditorApplication::EditorApplication(CoreEngine::ApplicationConfiguration& configuration, WxEditorWindow& window)
        : Application(configuration)
        , mWindow(&window)
        , mModelImporter(std::make_unique<AssimpModelImporter>())
    {
    }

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
        mWindow->TickAnimationPanels();
    }

    // The panels stop using the scene before it is destroyed; the camera actor goes with the ECS shutdown.
    void EditorApplication::OnShutdownClient()
    {
        mWindow->DetachEditor();
        mSelected = nullptr;
        mSceneRoot.reset();
        mCameraScript = nullptr;
        mTextures.Clear(); // The renderer frees the textures
    }

    void EditorApplication::CreateEditorCamera()
    {
        mCameraActor = CoreEngine::ECS::CreateActor();
        mCameraActor.AddComponent<CoreEngine::TransformComponent>();
        mCameraActor.AddComponent<CoreEngine::CameraComponent>()->SetPerspective(glm::radians(60.0f), 0.05f, 1000.0f);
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
        const bool flying = mouse.CheckIsPressed(MouseButton::Button2);
        if (!flying && !mGizmo.IsDragging())
        {
            if (keyboard.CheckIsJustPressed(KeyboardKey::W))
            {
                SetGizmoMode(GizmoMode::Translate);
            }
            if (keyboard.CheckIsJustPressed(KeyboardKey::E))
            {
                SetGizmoMode(GizmoMode::Rotate);
            }
            if (keyboard.CheckIsJustPressed(KeyboardKey::R))
            {
                SetGizmoMode(GizmoMode::Scale);
            }
            if (keyboard.CheckIsJustPressed(KeyboardKey::F))
            {
                FocusSelected();
            }
            if (keyboard.CheckIsJustPressed(KeyboardKey::Delete))
            {
                DeleteNode(mSelected);
            }
            if (keyboard.CheckIsJustPressed(KeyboardKey::Escape))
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
            if (mouse.CheckIsPressed(MouseButton::Button1))
            {
                const bool snap = keyboard.CheckIsPressed(KeyboardKey::LeftControl) || keyboard.CheckIsPressed(KeyboardKey::RightControl);
                mGizmo.Drag(position, snap);
            }
            else
            {
                mGizmo.EndDrag();
                mWindow->RefreshInspector();
            }
            return;
        }

        if (mouse.CheckIsJustPressed(MouseButton::Button1) && !flying)
        {
            mClickPending = !mGizmo.BeginDrag(position);
            mClickStart = position;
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
        if (node == nullptr || !mSceneRoot)
        {
            return false;
        }
        return node == mSceneRoot.get() || mSceneRoot->IsAncestorOf(node);
    }

    const CoreEngine::ColorRGBA& EditorApplication::GetAmbient() const
    {
        return CoreEngine::LightManager::GetInstance().GetAmbient();
    }

    void EditorApplication::SetAmbient(const CoreEngine::ColorRGBA& ambient)
    {
        CoreEngine::LightManager::GetInstance().SetAmbient(ambient);
    }

    const CoreEngine::ShadowSettings& EditorApplication::GetShadowSettings() const
    {
        return CoreEngine::LightManager::GetInstance().GetShadowSettings();
    }

    void EditorApplication::SetShadowSettings(const CoreEngine::ShadowSettings& settings)
    {
        CoreEngine::LightManager::GetInstance().SetShadowSettings(settings);
    }

    void EditorApplication::NewScene(bool withDefaultContent)
    {
        mSelected = nullptr;
        mSceneRoot.reset();
        mSceneRoot = Node::Create("Scene");
        if (withDefaultContent)
        {
            NodePresets::CreateDefaultScene(*mSceneRoot);
        }
        ResetCamera();
        mWindow->RefreshScene();
    }

    Node* EditorApplication::CreateNode(NodePreset preset, Node* parent)
    {
        if (!mSceneRoot)
        {
            return nullptr;
        }
        if (!ContainsNode(parent))
        {
            parent = mSelected != nullptr ? mSelected : mSceneRoot.get();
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

        mSelected = node;
        mWindow->RefreshScene();
        mWindow->SetStatusText(std::format("Created '{}'", node->GetName()));
        return node;
    }

    Node* EditorApplication::ImportModel(const std::string& path, Node* parent)
    {
        if (!mSceneRoot || path.empty())
        {
            return nullptr;
        }
        if (!ContainsNode(parent))
        {
            parent = mSelected != nullptr ? mSelected : mSceneRoot.get();
        }

        const std::optional<ModelData> model = mModelImporter->Import(path);
        if (!model)
        {
            mWindow->SetStatusText(std::format("Couldn't import '{}' (see the log)", path));
            return nullptr;
        }

        const std::u8string stem = std::filesystem::path(std::u8string(path.begin(), path.end())).stem().u8string();
        const std::string name = stem.empty() ? std::string("Model") : std::string(stem.begin(), stem.end());
        ModelSceneBuilder builder(mTextures, GetConfiguration().RendererConfig);
        Node* node = builder.Build(*model, *parent, MakeUniqueChildName(*parent, name));

        // At the root, the model stands on the ground where the camera looks (like a new object).
        if (parent == mSceneRoot.get() && mCameraScript != nullptr)
        {
            const glm::vec3 pivot = mCameraScript->GetPivot();
            CoreEngine::TransformComponent* transform = node->GetComponent<CoreEngine::TransformComponent>();
            transform->SetPosition(transform->GetPosition() + glm::vec3(pivot.x, 0.0f, pivot.z));
        }

        mSelected = node;
        mWindow->RefreshScene();
        mWindow->SetStatusText(std::format("Imported '{}' ({} meshes)", node->GetName(), builder.GetMeshCount()));
        return node;
    }

    void EditorApplication::DeleteNode(Node* node)
    {
        if (!ContainsNode(node) || node == mSceneRoot.get())
        {
            return;
        }

        Node* parent = node->GetParent();
        if (mSelected == node || node->IsAncestorOf(mSelected))
        {
            mSelected = parent != mSceneRoot.get() ? parent : nullptr;
        }
        const std::string name = node->GetName();
        parent->DestroyChild(node);
        mWindow->RefreshScene();
        mWindow->SetStatusText(std::format("Deleted '{}'", name));
    }

    void EditorApplication::RenameNode(Node* node, const std::string& name)
    {
        if (!ContainsNode(node) || name.empty() || node->GetName() == name)
        {
            return;
        }
        node->SetName(name);
        mWindow->RefreshScene();
    }

    bool EditorApplication::ReparentNode(Node* node, Node* newParent)
    {
        if (!ContainsNode(node) || !ContainsNode(newParent) || node == mSceneRoot.get() || node->GetParent() == newParent)
        {
            return false;
        }
        if (!node->SetParent(newParent, true))
        {
            return false;
        }
        mWindow->RefreshScene();
        return true;
    }

    void EditorApplication::NotifyComponentsChanged()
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
        if (const CoreEngine::TransformComponent* transform = mSelected->GetComponent<CoreEngine::TransformComponent>())
        {
            const glm::mat4& model = transform->GetModelMatrix();
            target = glm::vec3(model[3]);
            radius = 0.5f * std::max({glm::length(glm::vec3(model[0])), glm::length(glm::vec3(model[1])), glm::length(glm::vec3(model[2]))});
        }
        mCameraScript->Focus(target, std::max(radius, 0.5f));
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
