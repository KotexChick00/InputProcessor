#pragma once
#include <pch.h>
#include <Editor/Animation/AnimatorSelection.hpp>
#include <Systems/Animation/AnimatorComponent.hpp>
#include <wx/panel.h>

class wxButton;
class wxChoice;
class wxListBox;
class wxSpinCtrlDouble;

namespace CoreEngine
{
    class Node;
}

namespace Editor
{
    class EditorApplication;
    class NoAnimatorPage;
    class TimelineCtrl;

    // Edits the clips of the animator of the selected node (the node or its nearest ancestor with an
    // AnimatorComponent): the clip library of its controller, the tracks of a clip (a property of a node of the
    // animated subtree) and their keys on a timeline. Add Key records the current value of the property (set it with
    // the gizmo or the inspector) at the playhead. Preview plays the clip alone (PreviewClip), without the state
    // machine, and scrubbing applies the clip at that time. The nodes only show the clip: they get their own values
    // back from Stop, and when the panel turns to another clip or animator or is hidden.
    class AnimationPanel : public wxPanel
    {
    public:
        explicit AnimationPanel(wxWindow* parent);
        ~AnimationPanel() override;

        // Null detaches.
        void SetEditor(EditorApplication* editor);
        // Follows the editor's selection and the animator's controller; keeps the clip, track and key shown when
        // they still exist.
        void Rebuild();
        // Every frame (frameTime: seconds since the previous one): the clip preview and the playhead while the state machine plays.
        void Tick(float frameTime);
        // Called before removed (and its descendants) is destroyed: stop using it.
        void NodeRemoving(const CoreEngine::Node& removed);
        // Shows a clip of the current controller (double click on a state of the Animator panel).
        void ShowClip(const Shared<CoreEngine::AnimationClip>& clip);
        // Gives the nodes the clip moved their own values back.
        void EndPreview();
        // Whether a key of the timeline is being dragged; it becomes a step of Undo when it is let go.
        bool IsDraggingKey() const;
        // Lets go of it.
        void FinishDrag();

    private:
        CoreEngine::AnimatorComponent* GetAnimator() const;
        CoreEngine::IAnimationTrack* GetTrack() const;
        // The node of the track under the animator node, null when missing.
        CoreEngine::Node* GetTrackTarget(const CoreEngine::IAnimationTrack& track) const;
        CoreEngine::KeyInterpolationSpec GetChosenInterpolation() const;

        void RebuildClipChoice();
        void RebuildTrackList();
        void UpdateClipControls();
        void UpdateKeyControls();
        void UpdateTimeline();
        // Moves the playhead and applies the clip there.
        void SetPreviewTime(float time);
        // Stops the clock of the preview; the nodes stay where the clip put them.
        void PausePreview();
        // The controls of a preview that is over: playhead at 0, nothing shown.
        void ResetPreview();
        // The clip was edited: a step of Undo called name; inspector and Animator panel refresh.
        void NotifyChanged(const std::string& name);
        // The same refresh when the clip only moved the nodes.
        void ShowPreviewedValues();

        void OnNewClip();
        void OnRenameClip();
        void OnDeleteClip();
        void OnAddTrack();
        void OnRemoveTrack();
        // Notes which track is at mTrackIndex, so that Rebuild finds it again. Call after choosing another one.
        void RememberTrack();
        void OnAddKey();
        void OnDeleteKey();

    private:
        EditorApplication* mEditor = nullptr;         // Borrowed
        AnimatorSelection mSelection; // The animator being edited
        Shared<CoreEngine::AnimationClip> mClip;
        int mTrackIndex = -1;
        std::string mTrackPath; // Of that track, which may be at another index after Undo
        const CoreEngine::IAnimatableProperty* mTrackProperty = nullptr;
        size_t mKeyIndex = CoreEngine::IAnimationTrack::NoKey;
        float mKeyTime = 0.f;        // Of that key, to notice that another one has its index now (Undo)
        float mTime = 0.f;           // Playhead (seconds in the clip)
        float mPreviewClock = 0.f;   // Unwrapped preview time
        bool mPreviewing = false;    // The clip runs
        bool mShowsClip = false;     // The nodes show mClip at mTime, running or not

        NoAnimatorPage* mEmpty = nullptr;
        wxPanel* mContent = nullptr;
        wxChoice* mClipChoice = nullptr;
        wxChoice* mWrapChoice = nullptr;
        wxSpinCtrlDouble* mLengthSpin = nullptr;
        wxButton* mPlayButton = nullptr;
        wxSpinCtrlDouble* mTimeSpin = nullptr;
        wxChoice* mInterpolationChoice = nullptr;
        wxButton* mAddKeyButton = nullptr;
        wxButton* mDeleteKeyButton = nullptr;
        wxListBox* mTrackList = nullptr;
        wxButton* mRemoveTrackButton = nullptr;
        TimelineCtrl* mTimeline = nullptr;
    };
}
