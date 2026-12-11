#pragma once
#include <pch.h>
#include <Editor/Animation/AnimatorSelection.hpp>
#include <Systems/Animation/AnimatorComponent.hpp>
#include <wx/panel.h>
#include <functional>

class wxButton;
class wxIdleEvent;
class wxPropertyGrid;
class wxPropertyGridEvent;
class wxStaticText;

namespace CoreEngine
{
    class Node;
}

namespace Editor
{
    class AnimatorGraphCtrl;
    class EditorApplication;

    // Edits the state machine (AnimatorController) of the animator of the selected node (the node or its nearest
    // ancestor with an AnimatorComponent), Unity Animator style:
    // - left: Play / Pause / Stop of the real state machine, the current state, and the parameters (Add / Remove /
    //   Rename); while it plays, changing a value here sets it on the animator (SetFloat, SetTrigger, ...) to try
    //   the transitions;
    // - middle: the graph of the states and transitions (AnimatorGraphCtrl);
    // - right: the properties of what is selected on the graph (the controller and its parameter defaults, a state,
    //   or a transition and its conditions).
    class AnimatorPanel : public wxPanel
    {
    public:
        explicit AnimatorPanel(wxWindow* parent);
        ~AnimatorPanel() override;

        // Null detaches.
        void SetEditor(EditorApplication* editor);
        // Follows the editor's selection and the animator's controller; the grids are recreated on idle.
        void Rebuild();
        // Every frame: the highlight of the graph, the parameter values and the state label while it plays.
        void Tick();
        // Called before removed (and its descendants) is destroyed: stop using it.
        void NodeRemoving(const CoreEngine::Node& removed);
        // Double click on a state: show its clip (the window opens it in the Animation panel).
        void SetOpenClipCallback(std::function<void(const Shared<CoreEngine::AnimationClip>&)> callback) { mOpenClip = std::move(callback); }

    private:
        CoreEngine::AnimatorComponent* GetAnimator() const;
        // The transition selected on the graph, null when none.
        CoreEngine::AnimatorTransition* GetSelectedTransition() const;

        // Recreates both grids once no property editor control uses them (see InspectorPanel::Rebuild).
        void RequestGridRebuild();
        void RebuildGridsNow();
        void BuildParameterGrid();
        void BuildSelectionGrid();
        void UpdateParameterValues();
        void UpdateStatus();
        void OnIdle(wxIdleEvent& event);

        void OnParameterChanged(wxPropertyGridEvent& event);
        void OnSelectionPropertyChanged(wxPropertyGridEvent& event);
        void OnAddParameter();
        void OnRemoveParameter();
        void OnRenameParameter();
        void OnAddCondition();
        void OnRemoveCondition();

        // The controller's structure changed: the animator rebinds now, the other panels refresh.
        void NotifyStructureChanged();
        // Inspector and Animation panel refresh.
        void NotifyChanged();

    private:
        EditorApplication* mEditor = nullptr;      // Borrowed
        AnimatorSelection mSelection; // The animator being edited
        bool mRebuildPending = false;
        int mIdlePassesToWait = 0;
        std::function<void(const Shared<CoreEngine::AnimationClip>&)> mOpenClip;

        wxPanel* mEmpty = nullptr;
        wxStaticText* mEmptyText = nullptr;
        wxButton* mAddAnimatorButton = nullptr;
        wxPanel* mContent = nullptr;
        wxButton* mPlayButton = nullptr;
        wxStaticText* mStatus = nullptr;
        wxPropertyGrid* mParameterGrid = nullptr;
        AnimatorGraphCtrl* mGraph = nullptr;
        wxPropertyGrid* mSelectionGrid = nullptr;
        wxButton* mAddConditionButton = nullptr;
        wxButton* mRemoveConditionButton = nullptr;
    };
}
