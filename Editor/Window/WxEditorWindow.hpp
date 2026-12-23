#pragma once
#include <pch.h>
#include <Window/IWindow.hpp>
#include <Editor/Window/WxEditorKeyboardInput.hpp>
#include <Editor/Window/WxEditorMouseInput.hpp>
#include <Editor/Gizmo/TransformGizmo.hpp>
#include <array>
#include <glm/glm.hpp>
#include <chrono>
#include <optional>
#include <string>

class wxFrame;
class wxGLContext;
class wxAuiManager;
class wxEventLoopBase;
class wxEventLoopActivator;
class wxCommandEvent;
class wxNotebook;
class wxTextCtrl;
class wxToggleButton;
class wxWindow;

namespace CoreEngine
{
    class Node;
}

namespace Editor
{
    class EditorApplication;
    class WxEditorViewportCanvas;
    class HierarchyPanel;
    class InspectorPanel;
    class LightingPanel;
    class AnimatorPanel;
    class AnimationPanel;

    // The editor's own platform window, written for the editor (it doesn't use the engine's WxWindow): a wxFrame with
    // a menu bar, the Hierarchy and Inspector panels docked by wxAUI around the OpenGL viewport
    // (WxEditorViewportCanvas), and the viewport's input (WxEditorKeyboardInput / WxEditorMouseInput).
    // It is given to the Application through ApplicationConfiguration::InjectedWindow: the Application calls Init,
    // drives the frame loop (PollEvents dispatches the wx events, so the panels run between two frames) and deletes
    // the window at shutdown, after the GPU resources are released.
    class WxEditorWindow : public CoreEngine::IWindow
    {
    public:
        WxEditorWindow();
        ~WxEditorWindow() override;

        WxEditorWindow(const WxEditorWindow&) = delete;
        WxEditorWindow& operator=(const WxEditorWindow&) = delete;

        // --- IWindow ---
        void Init(const CoreEngine::WindowConfiguration& config) override;
        void PollEvents() override;
        void SwapBuffers() override;
        bool CheckShouldClose() override { return mShouldClose; }
        void Close() override { mShouldClose = true; }

        void OnMouseMoveEventCallback(std::function<void(const CoreEngine::WindowMouseMoveEventContext&)> callback) override;
        void OnMouseButtonEventCallback(std::function<void(const CoreEngine::WindowMouseButtonEventContext&)> callback) override;
        void OnKeyboardEventCallback(std::function<void(const CoreEngine::WindowKeyboardKeyEventContext&)> callback) override;
        void OnMouseSrollEventCallback(std::function<void(const CoreEngine::WindowMouseScrollEventContext&)> callback) override;
        // Also called right away with the current viewport size.
        void OnWindowReiszeEventCallback(std::function<void(const CoreEngine::WindowSizeEventContext&)> callback) override;

        CoreEngine::InputState GetInput() const override;
        float GetCurrentSeconds() override;
        void Accept(CoreEngine::IWindowVisitor* visitor) override;
        void EndFrame() override;

        // --- Editor ---
        // Connects the panels and menus to the editor (OnInitClient); DetachEditor before the scene is destroyed.
        void AttachEditor(EditorApplication* editor);
        void DetachEditor();
        // Rebuilds the hierarchy and the inspector (after the next event dispatch).
        void RefreshScene();
        // Shows the editor's selection in the hierarchy and rebuilds the inspector.
        void RefreshSelection();
        // Rebuilds the inspector only (components added, removed or changed outside it).
        void RefreshInspector();
        // Every frame (frameTime: seconds since the previous one): the Animator and Animation panels follow the playing animators.
        void TickAnimationPanels(float frameTime);
        // Called before node (and its descendants) is destroyed: the panels that keep nodes stop using them.
        void NodeRemoving(const CoreEngine::Node& node);
        // The name field and the property grids hand over the value that is still being typed.
        void FinishEditing();
        // Whether a key of the timeline is being dragged.
        bool IsDraggingKey() const;
        // Names the steps that Edit > Undo and Redo would take; empty: there is none.
        void ShowHistory(const std::string& undoName, const std::string& redoName);
        // Checks the tool of the mode in the toolbar and the Tools menu.
        void ShowGizmoMode(GizmoMode mode);
        void SetStatusText(const std::string& text);
        // Shows the names of a model file's scenes, defaultScene selected. The chosen index, nullopt when cancelled.
        std::optional<size_t> AskForScene(const std::vector<std::string>& names, size_t defaultScene);
        // The right field of the status bar: frames per second and frame time.
        void SetFrameStatisticsText(const std::string& text);
        // Size of the viewport in logical pixels (the mouse coordinates).
        glm::vec2 GetViewportSize() const;

        // --- Used by WxEditorViewportCanvas ---
        CORE_FORCE_INLINE WxEditorKeyboardInput& GetKeyboard() { return *mKeyboard; }
        CORE_FORCE_INLINE WxEditorMouseInput& GetMouse() { return *mMouse; }
        void DispatchMouseMove(const CoreEngine::WindowMouseMoveEventContext& context);
        void DispatchMouseButton(const CoreEngine::WindowMouseButtonEventContext& context);
        void DispatchKeyboard(const CoreEngine::WindowKeyboardKeyEventContext& context);
        void DispatchMouseScroll(const CoreEngine::WindowMouseScrollEventContext& context);
        void DispatchResize(const CoreEngine::WindowSizeEventContext& context);

    protected:
        // Asks whether the edits of the scene may be lost; true: yes. A test answers here instead of in a dialog.
        virtual bool AskDiscardScene();

    private:
        // True when the scene may go: it has no edits to lose, or the user agrees to lose them.
        bool ConfirmDiscardScene();
        void CreateMenuBar();
        wxWindow* CreateToolBar();
        void OnMenu(wxCommandEvent& event);
        // Edit > Undo and Redo: of the text being typed, or else of the scene.
        void StepHistory(bool redo);
        // Lets go of the handle or the key being dragged, which makes the step of that drag.
        void FinishDrag();
        // Asks for a file, then writes the whole scene or only the selected node to it.
        void ShowExportDialog(bool onlySelected);

    private:
        // wx objects: the frame owns its children (canvas, panels); the window owns the frame and the GL context.
        wxFrame* mFrame = nullptr;
        WxEditorViewportCanvas* mCanvas = nullptr;
        HierarchyPanel* mHierarchy = nullptr;
        InspectorPanel* mInspector = nullptr;
        LightingPanel* mLighting = nullptr;
        wxNotebook* mAnimationBook = nullptr; // Bottom pane: the Animator and Animation tabs
        AnimatorPanel* mAnimator = nullptr;
        AnimationPanel* mAnimation = nullptr;
        std::array<wxToggleButton*, 3> mToolButtons{}; // Move, Rotate, Scale (GizmoMode order)
        wxGLContext* mGLContext = nullptr;
        Unique<wxAuiManager> mAui;
        Unique<wxEventLoopBase> mEventLoop;
        Unique<wxEventLoopActivator> mEventLoopActivator;
        bool mOwnsWxApp = false;

        Unique<WxEditorKeyboardInput> mKeyboard;
        Unique<WxEditorMouseInput> mMouse;

        std::function<void(const CoreEngine::WindowMouseMoveEventContext&)> mMouseMoveCallback;
        std::function<void(const CoreEngine::WindowMouseButtonEventContext&)> mMouseButtonCallback;
        std::function<void(const CoreEngine::WindowKeyboardKeyEventContext&)> mKeyboardCallback;
        std::function<void(const CoreEngine::WindowMouseScrollEventContext&)> mMouseScrollCallback;
        std::function<void(const CoreEngine::WindowSizeEventContext&)> mResizeCallback;

        EditorApplication* mEditor = nullptr; // Borrowed, between AttachEditor and DetachEditor
        const wxTextCtrl* mUndoneField = nullptr; // That took its text back last; only compared, it may be gone
        std::string mUndoneText;                  // What it held after that
        bool mShouldClose = false;
        bool mSceneRefreshQueued = false;
        bool mInspectorRefreshQueued = false;
        std::chrono::steady_clock::time_point mStartTime;
    };
}
