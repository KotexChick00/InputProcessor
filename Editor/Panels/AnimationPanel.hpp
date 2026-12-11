#pragma once
#include <pch.h>
#include <Editor/Animation/AnimatorSelection.hpp>
#include <Systems/Animation/AnimatorComponent.hpp>
#include <wx/panel.h>

class wxButton;
class wxChoice;
class wxListBox;
class wxSpinCtrlDouble;
class wxStaticText;

namespace CoreEngine
{
    class Node;
}

namespace Editor
{
    class EditorApplication;
    class TimelineCtrl;

    // Edits the clips of the animator of the selected node (the node or its nearest ancestor with an
    // AnimatorComponent): the clip library of its controller, the tracks of a clip (a property of a node of the
    // animated subtree) and their keys on a timeline. Add Key records the current value of the property (set it with
    // the gizmo or the inspector) at the playhead. Preview plays the clip alone (PreviewClip), without the state
    // machine, and scrubbing applies the clip at that time.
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
        void StopPreview();
        // The clip was edited: inspector and Animator panel refresh.
        void NotifyChanged();

        void OnNewClip();
        void OnRenameClip();
        void OnDeleteClip();
        void OnAddTrack();
        void OnRemoveTrack();
        void OnAddKey();
        void OnDeleteKey();

    private:
        EditorApplication* mEditor = nullptr;         // Borrowed
        AnimatorSelection mSelection; // The animator being edited
        Shared<CoreEngine::AnimationClip> mClip;
        int mTrackIndex = -1;
        size_t mKeyIndex = CoreEngine::IAnimationTrack::NoKey;
        float mTime = 0.f;           // Playhead (seconds in the clip)
        float mPreviewClock = 0.f;   // Unwrapped preview time
        bool mPreviewing = false;

        wxPanel* mEmpty = nullptr;
        wxStaticText* mEmptyText = nullptr;
        wxButton* mAddAnimatorButton = nullptr;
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
