#pragma once
#include <pch.h>
#include <Editor/Animation/AnimatorGraphLayout.hpp>
#include <Systems/Animation/AnimatorComponent.hpp>
#include <wx/panel.h>
#include <functional>

class wxKeyEvent;
class wxMouseEvent;
class wxMouseCaptureLostEvent;
class wxPaintEvent;

namespace Editor
{
    // What is selected on the graph.
    enum class AnimatorGraphSelectionKind
    {
        None, // The controller itself
        State,
        AnyState,
        Transition
    };

    struct AnimatorGraphSelection
    {
        AnimatorGraphSelectionKind Kind = AnimatorGraphSelectionKind::None;
        // State: the state. Transition: its source state (AnimatorController::NoIndex for Any State).
        size_t State = CoreEngine::AnimatorController::NoIndex;
        size_t Transition = CoreEngine::AnimatorController::NoIndex; // Index in the source's transitions
        size_t TransitionId = 0; // AnimatorTransition::Id, which finds the index again (FollowStates)

        bool operator==(const AnimatorGraphSelection&) const = default;
    };

    // The state machine of an AnimatorController drawn as a graph: a box per state (the default state in
    // orange; positions kept by the Editor in an AnimatorGraphLayout, per controller), the Any State box, and an arrow per pair of connected states (pointing at the
    // destination from the middle; transitions that can never fire in red).
    // Mouse: click selects, drag moves a box, middle drag or Alt + left drag on empty space pans, double click opens the state's clip, right click
    // opens a menu (Create State / Make Transition / Set as Default / Delete). Delete removes the selection.
    // While the animator plays, its current state shows its progress and the running transition is highlighted.
    class AnimatorGraphCtrl : public wxPanel
    {
    public:
        explicit AnimatorGraphCtrl(wxWindow* parent);

        // The controller drawn and edited (null: nothing); animator gives the runtime state to highlight, it is
        // asked at each paint (null when none).
        void SetController(Shared<CoreEngine::AnimatorController> controller, std::function<const CoreEngine::AnimatorComponent*()> animator);
        CORE_FORCE_INLINE const AnimatorGraphSelection& GetSelection() const { return mSelection; }
        // Call when others changed the controller (Undo, the Animation panel). What is selected, dragged or linked goes
        // with its state, which may have another index now, and ends when that is gone.
        void FollowStates();

        void SetSelectionChangedCallback(std::function<void()> callback) { mSelectionChanged = std::move(callback); }
        // States or transitions were added or removed: the edit has this name in the Edit menu (Undo).
        void SetStructureChangedCallback(std::function<void(const std::string&)> callback)
        {
            mStructureChanged = std::move(callback);
        }
        // Double click on a state.
        void SetOpenStateCallback(std::function<void(size_t)> callback) { mOpenState = std::move(callback); }

    private:
        // A box of the graph: a state index, or AnyStateNode.
        static constexpr size_t AnyStateNode = CoreEngine::AnimatorController::NoIndex - 1;
        static constexpr size_t NoNode = CoreEngine::AnimatorController::NoIndex;

        void OnPaint(wxPaintEvent& event);
        void OnLeftDown(wxMouseEvent& event);
        void OnLeftUp(wxMouseEvent& event);
        void OnLeftDoubleClick(wxMouseEvent& event);
        void OnRightDown(wxMouseEvent& event);
        void OnMiddleDown(wxMouseEvent& event);
        void OnMiddleUp(wxMouseEvent& event);
        void OnMotion(wxMouseEvent& event);
        void OnCaptureLost(wxMouseCaptureLostEvent& event);
        void OnKeyDown(wxKeyEvent& event);

        wxRect GetNodeRect(size_t node) const;
        glm::vec2 GetNodePosition(size_t node) const;
        void SetNodePosition(size_t node, glm::vec2 position);
        size_t HitNode(const wxPoint& point) const;
        // The transition under point: fills selection, false when none.
        bool HitTransition(const wxPoint& point, AnimatorGraphSelection& selection) const;
        // The ends of the arrow from one box to another, shifted aside so the two directions don't overlap.
        void GetArrow(size_t from, size_t to, wxPoint& start, wxPoint& end) const;

        void Select(const AnimatorGraphSelection& selection);
        void StartPan(const wxPoint& point, wxMouseButton button); // Keeps the pan already going on
        void EndPan(wxMouseButton button);                         // Only the button that began it ends it
        void CreateState(const wxPoint& point);
        void FinishLink(size_t target);
        void DeleteSelection();
        void ReleaseCapture();
        void NotifyStructureChanged(const std::string& name);

    private:
        Shared<CoreEngine::AnimatorController> mController;
        std::function<const CoreEngine::AnimatorComponent*()> mAnimator;
        AnimatorGraphSelection mSelection;
        std::vector<size_t> mStateIds; // AnimatorState::Id of the states mSelection, mDragNode and mLinkFrom count
        AnimatorGraphLayout mLayout; // Box positions of every controller shown, kept while the Editor runs

        wxPoint mPan = wxPoint(0, 0);
        wxMouseButton mPanButton = wxMOUSE_BTN_NONE; // The one that pans now
        wxPoint mPanStart;
        size_t mDragNode = NoNode;
        wxPoint mDragOffset; // Mouse position minus the dragged box's corner
        size_t mLinkFrom = NoNode; // "Make Transition": the source box, while choosing the destination
        wxPoint mMouse;

        std::function<void()> mSelectionChanged;
        std::function<void(const std::string&)> mStructureChanged;
        std::function<void(size_t)> mOpenState;
    };
}
