#pragma once
#include <Application/Application.hpp>
#include <ECS/ECS.hpp>
#include <Scene/Node.hpp>
#include <Systems/Renderer/RendererPrimitives.hpp>
#include <Systems/Renderer/ToneMappingSpec.hpp>
#include <Systems/Renderer/Shadow/ShadowSettings.hpp>
#include <Editor/Assets/TextureLibrary.hpp>
#include <Editor/Gizmo/GridGizmo.hpp>
#include <Editor/Gizmo/LightGizmo.hpp>
#include <Editor/Gizmo/SelectionBoundsGizmo.hpp>
#include <Editor/Gizmo/TransformGizmo.hpp>
#include <Editor/Scene/NodePresets.hpp>
#include <Editor/Viewport/FrameStatistics.hpp>
#include <glm/glm.hpp>
#include <string>

namespace Editor
{
    class WxEditorWindow;
    class EditorCameraScript;

    // The editor: an Application drawing into the injected WxEditorWindow. It owns the edited scene (a Node tree
    // under mSceneRoot), the selection and the editor camera (an actor outside the scene, the CameraManager's main
    // camera, moved by an EditorCameraScript). The window's panels and menus change the scene through these commands
    // between two frames; each command asks the window to refresh what it shows.
    class EditorApplication : public CoreEngine::Application
    {
    public:
        // window is the configuration's InjectedWindow (owned by the Application).
        EditorApplication(CoreEngine::ApplicationConfiguration& configuration, WxEditorWindow& window);

        void OnInitClient() override;
        void OnLoopClient() override;
        void OnShutdownClient() override;

        // --- Scene ---
        CORE_FORCE_INLINE CoreEngine::Node* GetSceneRoot() const { return mSceneRoot.get(); }
        // True when node is in the scene tree (a panel may hold a pointer to a node destroyed since).
        bool ContainsNode(const CoreEngine::Node* node) const;
        // Replaces the scene with a new one: empty (only the ground grid shows), or the sample content when
        // withDefaultContent.
        void NewScene(bool withDefaultContent = false);
        // Adds a model file to the scene as a tree of nodes under the root (one node per node of the file, with its meshes,
        // materials and lights), selects it and frames it with the camera. A file with several scenes: the user chooses one.
        // False (logged, shown in the status bar) when the file can't be read; true when the user cancelled that choice.
        bool ImportModel(const std::string& path);
        // Writes the scene to a .glb or .gltf file (see ModelExport). False (logged, shown in the status bar) when it
        // can't be written.
        bool ExportScene(const std::string& path);
        // The same for the selected node and its subtree, which keep their place in the scene. False when none is selected.
        bool ExportSelected(const std::string& path);
        // A new node under parent (null: the selected node, else the root), selected. Returns it.
        CoreEngine::Node* CreateNode(NodePreset preset, CoreEngine::Node* parent);
        // Destroys the node and its subtree; the root can't be deleted. Nothing is selected when the selected node was in
        // it.
        void DeleteNode(CoreEngine::Node* node);
        void RenameNode(CoreEngine::Node* node, const std::string& name);
        // Moves node under newParent, keeping its world transform. False when not allowed (root, own subtree).
        bool ReparentNode(CoreEngine::Node* node, CoreEngine::Node* newParent);
        // Call after a component of a node was added, removed or changed outside the inspector.
        void NotifyComponentsChanged();

        // --- Selection ---
        CORE_FORCE_INLINE CoreEngine::Node* GetSelected() const { return mSelected; }
        void Select(CoreEngine::Node* node);

        // --- Camera ---
        void FocusSelected();
        void ResetCamera();

        // --- Tools ---
        // Move / Rotate / Scale handles of the selected node (W / E / R in the viewport).
        void SetGizmoMode(GizmoMode mode);
        CORE_FORCE_INLINE GizmoMode GetGizmoMode() const { return mGizmo.GetMode(); }
        // Ground grid on the y = 0 plane (View > Show Grid).
        CORE_FORCE_INLINE void SetGridVisible(bool visible) { mGrid.SetVisible(visible); }
        CORE_FORCE_INLINE bool IsGridVisible() const { return mGrid.IsVisible(); }
        CORE_FORCE_INLINE TextureLibrary& GetTextureLibrary() { return mTextures; }

        // --- Lighting (the Lighting panel; kept across New Scene) ---
        const CoreEngine::ColorRGBA& GetAmbient() const;
        void SetAmbient(const CoreEngine::ColorRGBA& ambient);
        // Stored clamped to the supported values (CoreEngine::LightManager::SetShadowSettings).
        const CoreEngine::ShadowSettings& GetShadowSettings() const;
        void SetShadowSettings(const CoreEngine::ShadowSettings& settings);
        CoreEngine::ToneMappingSpec GetToneMapping() const;
        void SetToneMapping(CoreEngine::ToneMappingSpec toneMapping);
        // Exposure (EV) of the editor camera; a Camera node of the scene has its own in the Inspector.
        float GetViewportExposure() const;
        void SetViewportExposure(float exposure);

    private:
        void CreateEditorCamera();
        void HandleViewportInput();
        static std::string MakeUniqueChildName(const CoreEngine::Node& parent, const std::string& name);
        // node: the scene root, or the node to write alone.
        bool Export(const std::string& path, const CoreEngine::Node& node);

    private:
        WxEditorWindow* mWindow;            // Borrowed (owned by the Application)
        Unique<CoreEngine::Node> mSceneRoot;
        CoreEngine::Node* mSelected = nullptr; // In mSceneRoot's tree, or null
        CoreEngine::ECS::Actor mCameraActor;
        EditorCameraScript* mCameraScript = nullptr; // Owned by mCameraActor's ScriptComponent
        TransformGizmo mGizmo;
        LightGizmo mLightGizmo;
        SelectionBoundsGizmo mBoundsGizmo;
        GridGizmo mGrid;
        TextureLibrary mTextures;

        // Left click selection: a press and release without dragging
        bool mClickPending = false;
        glm::vec2 mClickStart = glm::vec2(0.0f);

        // Averages the frame time for the right field of the status bar
        FrameStatistics mFrameStatistics;
    };
}
