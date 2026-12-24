#pragma once
#include <Application/Application.hpp>
#include <ECS/ECS.hpp>
#include <Scene/Node.hpp>
#include <Systems/Renderer/RendererPrimitives.hpp>
#include <Systems/Renderer/ToneMappingSpec.hpp>
#include <Systems/Renderer/Environment/EnvironmentSettings.hpp>
#include <Systems/Renderer/Shadow/ShadowSettings.hpp>
#include <Editor/Assets/TextureLibrary.hpp>
#include <Editor/Gizmo/GridGizmo.hpp>
#include <Editor/Gizmo/LightGizmo.hpp>
#include <Editor/Gizmo/SelectionBoundsGizmo.hpp>
#include <Editor/Gizmo/TransformGizmo.hpp>
#include <Editor/History/SceneHistory.hpp>
#include <Editor/Scene/NodePresets.hpp>
#include <Editor/Viewport/FrameStatistics.hpp>
#include <Model/Formats/MeshExportOptions.hpp>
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
        // What a panel remembers a node by: unlike a pointer it survives Undo and Redo making the node again.
        SceneNodeId GetNodeId(const CoreEngine::Node& node) { return mHistory.GetNodeId(node); }
        // Replaces the scene with a new one: empty (only the ground grid shows), or the sample content when
        // withDefaultContent.
        void NewScene(bool withDefaultContent = false);
        // Adds a model file to the scene as a tree of nodes under the root (one node per node of the file, with its meshes,
        // materials and lights), selects it and frames it with the camera. A file with several scenes: the user chooses one.
        // False (logged, shown in the status bar) when the file can't be read; true when the user cancelled that choice.
        bool ImportModel(const std::string& path);
        // Writes the scene to a .glb, .gltf, .stl, .ply or .obj file (see ModelExport; mesh is for the STL and PLY ones).
        // False (logged, shown in the status bar) when it can't be written. Stops the animations first: the file gets the
        // scene, not the pose they are in.
        bool ExportScene(const std::string& path, const Model::MeshExportOptions& mesh = {});
        // The same for the selected node and its subtree, which keep their place in the scene. False when none is selected.
        bool ExportSelected(const std::string& path, const Model::MeshExportOptions& mesh = {});
        // A new node under parent (null: the root, whatever is selected), selected. Returns it.
        CoreEngine::Node* CreateNode(NodePreset preset, CoreEngine::Node* parent);
        // Destroys the node and its subtree; the root can't be deleted. Nothing is selected when the selected node was in
        // it.
        void DeleteNode(CoreEngine::Node* node);
        // False when it keeps its name: the new one is empty, the same, or one with which a track of an animator above
        // wouldn't find its node (the status bar says so). The tracks get the new name.
        bool RenameNode(CoreEngine::Node* node, const std::string& name);
        // Moves node under newParent, keeping its world transform. False when not allowed (root, own subtree). Stops
        // the animations first, which would give the node a transform relative to its old parent back. The tracks go on
        // finding their node, unless it leaves their animator (the status bar says how many). A node called like one of
        // its new siblings gets a name of its own.
        bool ReparentNode(CoreEngine::Node* node, CoreEngine::Node* newParent);
        // Ends an edit of the scene: what changed since the last one becomes a step of Undo, called name in the Edit
        // menu ("Move Cube"). Call it after the change. Edits with the same mergeKey, one soon after the other, are one
        // step (a value changed notch by notch). Nothing happens when nothing changed; a pose of an animation is no
        // change.
        void CommitEdit(const std::string& name, const std::string& mergeKey = std::string());
        // CommitEdit, and the inspector shows the new values. For a component added, removed or changed outside it.
        void NotifyComponentsChanged(
            const std::string& name = "Edit Scene", const std::string& mergeKey = std::string()
        );
        // Shows the values the components have now. For the ones an animation wrote, which are no edit.
        void RefreshInspector();
        // Whether the scene holds edits that are in no file: New Scene and closing the window ask before they lose
        // them. A new scene has none, nor has a model opened into an empty one or a scene just exported whole (without
        // a warning), also when Undo or Redo comes back to it, until something else is written over that file. The
        // settings of the Lighting panel aren't part of the scene.
        CORE_FORCE_INLINE bool IsSceneChanged() const { return mHistory.IsChanged(); }

        // --- History (Edit > Undo, Redo) ---
        // A field still being edited becomes a step first, and the animations stop. False (the status bar says why) when
        // there is no step, or while a handle or a key is being dragged.
        bool Undo();
        bool Redo();
        // Lets go of the handle being dragged, which ends that edit. Called before something else happens to the scene.
        void FinishDrag();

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
        // How much the scene's skybox lights the PBR materials (CoreEngine::EnvironmentSettings).
        const CoreEngine::EnvironmentSettings& GetEnvironmentSettings() const;
        void SetEnvironmentSettings(const CoreEngine::EnvironmentSettings& settings);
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
        bool StepHistory(bool redo);
        // The Edit menu names the steps there are now.
        void ShowHistory();
        static std::string MakeUniqueChildName(const CoreEngine::Node& parent, const std::string& name);
        // Stops every animator of the scene, which gives the nodes their own values back.
        void StopAnimations();
        // node: the scene root, or the node to write alone.
        bool Export(const std::string& path, const CoreEngine::Node& node, const Model::MeshExportOptions& mesh);

    private:
        WxEditorWindow* mWindow;            // Borrowed (owned by the Application)
        Unique<CoreEngine::Node> mSceneRoot;
        CoreEngine::Node* mSelected = nullptr; // In mSceneRoot's tree, or null
        SceneHistory mHistory;                 // Of mSceneRoot
        std::string mSceneFile;                // UTF-8: that holds a state of the scene mHistory calls clean, or empty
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
        bool mHandleMoved = false; // The handle being dragged has left the place where it was pressed

        // Averages the frame time for the right field of the status bar
        FrameStatistics mFrameStatistics;
    };
}
