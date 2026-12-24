#include <Editor/Panels/AnimatorGraphCtrl.hpp>
#include <Editor/Animation/AnimationEditing.hpp>
#include <wx/dcbuffer.h>
#include <wx/menu.h>
#include <wx/settings.h>
#include <algorithm>
#include <cmath>

namespace Editor
{
    using CoreEngine::AnimatorComponent;
    using CoreEngine::AnimatorController;
    using CoreEngine::AnimatorState;
    using CoreEngine::AnimatorTransition;

    namespace
    {
        constexpr int NodeWidth = 140;
        constexpr int NodeHeight = 36;
        constexpr int GridStep = 20;
        constexpr double ArrowShift = 6.0; // Pixels aside, so A -> B and B -> A don't overlap
        constexpr double ArrowHitDistance = 6.0;

        enum MenuID
        {
            ID_CreateState = 1,
            ID_MakeTransition,
            ID_SetDefault,
            ID_Delete
        };

        double DistanceToSegment(const wxPoint& point, const wxPoint& a, const wxPoint& b)
        {
            const double dx = b.x - a.x;
            const double dy = b.y - a.y;
            const double lengthSquared = dx * dx + dy * dy;
            double t = lengthSquared > 0.0 ? ((point.x - a.x) * dx + (point.y - a.y) * dy) / lengthSquared : 0.0;
            t = std::clamp(t, 0.0, 1.0);
            const double x = a.x + t * dx - point.x;
            const double y = a.y + t * dy - point.y;
            return std::sqrt(x * x + y * y);
        }
    }

    AnimatorGraphCtrl::AnimatorGraphCtrl(wxWindow* parent)
        : wxPanel(parent, wxID_ANY, wxDefaultPosition, wxDefaultSize, wxWANTS_CHARS)
    {
        SetBackgroundStyle(wxBG_STYLE_PAINT);
        Bind(wxEVT_PAINT, &AnimatorGraphCtrl::OnPaint, this);
        Bind(wxEVT_LEFT_DOWN, &AnimatorGraphCtrl::OnLeftDown, this);
        Bind(wxEVT_LEFT_UP, &AnimatorGraphCtrl::OnLeftUp, this);
        Bind(wxEVT_LEFT_DCLICK, &AnimatorGraphCtrl::OnLeftDoubleClick, this);
        Bind(wxEVT_RIGHT_DOWN, &AnimatorGraphCtrl::OnRightDown, this);
        Bind(wxEVT_MIDDLE_DOWN, &AnimatorGraphCtrl::OnMiddleDown, this);
        Bind(wxEVT_MIDDLE_UP, &AnimatorGraphCtrl::OnMiddleUp, this);
        Bind(wxEVT_MOTION, &AnimatorGraphCtrl::OnMotion, this);
        Bind(wxEVT_MOUSE_CAPTURE_LOST, &AnimatorGraphCtrl::OnCaptureLost, this);
        Bind(wxEVT_KEY_DOWN, &AnimatorGraphCtrl::OnKeyDown, this);
    }

    void AnimatorGraphCtrl::SetController(Shared<AnimatorController> controller, std::function<const AnimatorComponent*()> animator)
    {
        if (controller != mController)
        {
            mSelection = AnimatorGraphSelection();
            mLinkFrom = NoNode;
            mDragNode = NoNode;
            mPan = wxPoint(0, 0);
        }
        mController = std::move(controller);
        mAnimator = std::move(animator);
        FollowStates();
    }

    void AnimatorGraphCtrl::FollowStates()
    {
        const auto follow = [this](size_t& state) {
            if (state < mStateIds.size()) // Not the Any State box, nor none
            {
                state = mController != nullptr ? mController->FindStateById(mStateIds[state]) : NoNode;
            }
        };
        follow(mSelection.State);
        follow(mDragNode);
        follow(mLinkFrom);

        if (mSelection.Kind == AnimatorGraphSelectionKind::Transition)
        {
            // Others may have gone or come back before it (Undo)
            mSelection.Transition = AnimatorController::NoIndex;
            const auto* transitions = mController != nullptr ? mController->GetTransitions(mSelection.State) : nullptr;
            for (size_t i = 0; transitions != nullptr && i < transitions->size(); ++i)
            {
                if ((*transitions)[i].Id == mSelection.TransitionId)
                {
                    mSelection.Transition = i;
                }
            }
        }

        const bool isStateGone =
            mSelection.Kind == AnimatorGraphSelectionKind::State && mSelection.State == AnimatorController::NoIndex;
        const bool isTransitionGone = mSelection.Kind == AnimatorGraphSelectionKind::Transition &&
            AnimationEditing::FindTransition(*mController, mSelection.State, mSelection.Transition) == nullptr;
        if (isStateGone || isTransitionGone)
        {
            mSelection = AnimatorGraphSelection();
        }

        mStateIds.clear();
        if (mController != nullptr)
        {
            std::ranges::transform(mController->GetStates(), std::back_inserter(mStateIds), &AnimatorState::Id);
        }
        Refresh();
    }

    void AnimatorGraphCtrl::NotifyStructureChanged(const std::string& name)
    {
        if (mStructureChanged)
        {
            mStructureChanged(name);
        }
    }

    // ------------------------------------------------------------------------------------------------------------
    // Geometry
    // ------------------------------------------------------------------------------------------------------------

    glm::vec2 AnimatorGraphCtrl::GetNodePosition(size_t node) const
    {
        return node == AnyStateNode ? mLayout.GetAnyStatePosition(mController) : mLayout.GetStatePosition(mController, node);
    }

    void AnimatorGraphCtrl::SetNodePosition(size_t node, glm::vec2 position)
    {
        if (node == AnyStateNode)
        {
            mLayout.SetAnyStatePosition(mController, position);
        }
        else if (node < mController->GetStates().size())
        {
            mLayout.SetStatePosition(mController, node, position);
        }
    }

    wxRect AnimatorGraphCtrl::GetNodeRect(size_t node) const
    {
        const glm::vec2 position = GetNodePosition(node);
        return wxRect(static_cast<int>(position.x) + mPan.x, static_cast<int>(position.y) + mPan.y, NodeWidth, NodeHeight);
    }

    size_t AnimatorGraphCtrl::HitNode(const wxPoint& point) const
    {
        if (mController == nullptr)
        {
            return NoNode;
        }
        // Last drawn first (on top).
        for (size_t i = mController->GetStates().size(); i-- > 0;)
        {
            if (GetNodeRect(i).Contains(point))
            {
                return i;
            }
        }
        return GetNodeRect(AnyStateNode).Contains(point) ? AnyStateNode : NoNode;
    }

    void AnimatorGraphCtrl::GetArrow(size_t from, size_t to, wxPoint& start, wxPoint& end) const
    {
        const wxPoint a = GetNodeRect(from).GetPosition() + wxPoint(NodeWidth / 2, NodeHeight / 2);
        const wxPoint b = GetNodeRect(to).GetPosition() + wxPoint(NodeWidth / 2, NodeHeight / 2);
        const double dx = b.x - a.x;
        const double dy = b.y - a.y;
        const double length = std::max(std::sqrt(dx * dx + dy * dy), 1.0);
        // To the right of the direction: the opposite arrow goes to the other side.
        const wxPoint shift(static_cast<int>(std::lround(-dy / length * ArrowShift)), static_cast<int>(std::lround(dx / length * ArrowShift)));
        start = a + shift;
        end = b + shift;
    }

    bool AnimatorGraphCtrl::HitTransition(const wxPoint& point, AnimatorGraphSelection& selection) const
    {
        if (mController == nullptr)
        {
            return false;
        }
        const auto test = [&](size_t sourceNode, size_t source, const std::vector<AnimatorTransition>& transitions)
        {
            for (size_t i = 0; i < transitions.size(); ++i)
            {
                wxPoint start, end;
                GetArrow(sourceNode, transitions[i].TargetState, start, end);
                if (DistanceToSegment(point, start, end) <= ArrowHitDistance)
                {
                    selection.Kind = AnimatorGraphSelectionKind::Transition;
                    selection.State = source;
                    selection.Transition = i;
                    selection.TransitionId = transitions[i].Id;
                    return true;
                }
            }
            return false;
        };

        const auto& states = mController->GetStates();
        for (size_t s = 0; s < states.size(); ++s)
        {
            if (test(s, s, states[s].Transitions))
            {
                return true;
            }
        }
        return test(AnyStateNode, AnimatorController::NoIndex, mController->GetAnyStateTransitions());
    }

    // ------------------------------------------------------------------------------------------------------------
    // Drawing
    // ------------------------------------------------------------------------------------------------------------

    void AnimatorGraphCtrl::OnPaint(wxPaintEvent&)
    {
        wxAutoBufferedPaintDC dc(this);
        const wxSize size = GetClientSize();
        dc.SetBackground(wxBrush(wxColour(42, 42, 46)));
        dc.Clear();

        // Background grid, moving with the pan.
        dc.SetPen(wxPen(wxColour(52, 52, 57)));
        const int offsetX = ((mPan.x % GridStep) + GridStep) % GridStep;
        const int offsetY = ((mPan.y % GridStep) + GridStep) % GridStep;
        for (int x = offsetX; x < size.x; x += GridStep)
        {
            dc.DrawLine(x, 0, x, size.y);
        }
        for (int y = offsetY; y < size.y; y += GridStep)
        {
            dc.DrawLine(0, y, size.x, y);
        }

        dc.SetFont(wxSystemSettings::GetFont(wxSYS_DEFAULT_GUI_FONT));
        if (mController == nullptr)
        {
            dc.SetTextForeground(wxColour(170, 170, 170));
            dc.DrawText("No animator", 12, 12);
            return;
        }

        const AnimatorComponent* animator = mAnimator ? mAnimator() : nullptr;
        const size_t currentState = animator != nullptr ? animator->GetCurrentState() : NoNode;
        const size_t nextState = animator != nullptr ? animator->GetNextState() : NoNode;
        const bool playing = animator != nullptr && animator->IsPlaying();

        // --- Arrows (under the boxes) ---
        const auto drawArrows = [&](size_t sourceNode, size_t source, const std::vector<AnimatorTransition>& transitions)
        {
            for (size_t i = 0; i < transitions.size(); ++i)
            {
                const AnimatorTransition& transition = transitions[i];
                if (transition.TargetState >= mController->GetStates().size())
                {
                    continue;
                }
                const bool selected = mSelection.Kind == AnimatorGraphSelectionKind::Transition && mSelection.State == source && mSelection.Transition == i;
                const bool running = animator != nullptr && animator->IsInTransition() && animator->GetTransitionSource() == source && animator->GetTransitionIndex() == i;
                wxColour colour(185, 185, 190);
                if (!transition.IsValid())
                {
                    colour = wxColour(220, 80, 70); // Never fires
                }
                if (running)
                {
                    colour = wxColour(90, 170, 255);
                }
                if (selected)
                {
                    colour = wxColour(255, 200, 60);
                }

                wxPoint start, end;
                GetArrow(sourceNode, transition.TargetState, start, end);
                dc.SetPen(wxPen(colour, selected || running ? 3 : 2));
                dc.DrawLine(start, end);

                // Arrow head in the middle, pointing at the destination.
                const double dx = end.x - start.x;
                const double dy = end.y - start.y;
                const double length = std::max(std::sqrt(dx * dx + dy * dy), 1.0);
                const double ux = dx / length;
                const double uy = dy / length;
                const wxPoint middle((start.x + end.x) / 2, (start.y + end.y) / 2);
                const wxPoint tip(middle.x + static_cast<int>(ux * 7.0), middle.y + static_cast<int>(uy * 7.0));
                const wxPoint left(middle.x - static_cast<int>(ux * 5.0 - uy * 6.0), middle.y - static_cast<int>(uy * 5.0 + ux * 6.0));
                const wxPoint right(middle.x - static_cast<int>(ux * 5.0 + uy * 6.0), middle.y - static_cast<int>(uy * 5.0 - ux * 6.0));
                const wxPoint head[3] = {tip, left, right};
                dc.SetBrush(wxBrush(colour));
                dc.SetPen(wxPen(colour));
                dc.DrawPolygon(3, head);
            }
        };
        const auto& states = mController->GetStates();
        for (size_t s = 0; s < states.size(); ++s)
        {
            drawArrows(s, s, states[s].Transitions);
        }
        drawArrows(AnyStateNode, AnimatorController::NoIndex, mController->GetAnyStateTransitions());

        // The arrow being made.
        if (mLinkFrom != NoNode)
        {
            dc.SetPen(wxPen(wxColour(255, 200, 60), 2, wxPENSTYLE_SHORT_DASH));
            dc.DrawLine(GetNodeRect(mLinkFrom).GetPosition() + wxPoint(NodeWidth / 2, NodeHeight / 2), mMouse);
        }

        // --- Boxes ---
        const auto drawNode = [&](size_t node, const wxString& label, const wxColour& fill)
        {
            const wxRect rect = GetNodeRect(node);
            const bool selected = (node == AnyStateNode && mSelection.Kind == AnimatorGraphSelectionKind::AnyState) || (node != AnyStateNode && mSelection.Kind == AnimatorGraphSelectionKind::State && mSelection.State == node);
            dc.SetBrush(wxBrush(fill));
            dc.SetPen(selected ? wxPen(wxColour(255, 255, 255), 2) : wxPen(wxColour(20, 20, 22)));
            if (node == nextState)
            {
                dc.SetPen(wxPen(wxColour(90, 170, 255), 2, wxPENSTYLE_SHORT_DASH));
            }
            dc.DrawRoundedRectangle(rect, 5);

            // Progress of the current state while playing.
            if (node == currentState && node != AnyStateNode)
            {
                const float progress = playing ? animator->GetCurrentStateNormalizedTime() : 0.f;
                const float fraction = progress - std::floor(progress);
                dc.SetPen(*wxTRANSPARENT_PEN);
                dc.SetBrush(wxBrush(wxColour(40, 40, 44)));
                dc.DrawRectangle(rect.x + 4, rect.GetBottom() - 6, rect.width - 8, 4);
                dc.SetBrush(wxBrush(wxColour(90, 170, 255)));
                dc.DrawRectangle(rect.x + 4, rect.GetBottom() - 6, static_cast<int>((rect.width - 8) * std::min(fraction, 1.f)), 4);
            }

            dc.SetTextForeground(wxColour(245, 245, 245));
            const wxSize text = dc.GetTextExtent(label);
            dc.DrawText(label, rect.x + (rect.width - text.x) / 2, rect.y + (rect.height - text.y) / 2 - 2);
        };
        drawNode(AnyStateNode, "Any State", wxColour(55, 130, 120));
        for (size_t s = 0; s < states.size(); ++s)
        {
            const bool isDefault = s == mController->GetDefaultState();
            const wxColour fill = s == currentState ? (isDefault ? wxColour(205, 120, 40) : wxColour(70, 105, 160)) : (isDefault ? wxColour(180, 105, 40) : wxColour(82, 82, 90));
            drawNode(s, wxString::FromUTF8(states[s].Name), fill);
        }

        // Help line.
        dc.SetTextForeground(wxColour(130, 130, 135));
        dc.DrawText(
            "Right click: create / link / delete  |  Middle or Alt + left drag: pan  |  Double click: edit clip",
            8,
            size.y - 20
        );
    }

    // ------------------------------------------------------------------------------------------------------------
    // Mouse and keyboard
    // ------------------------------------------------------------------------------------------------------------

    void AnimatorGraphCtrl::Select(const AnimatorGraphSelection& selection)
    {
        if (selection == mSelection)
        {
            return;
        }
        mSelection = selection;
        Refresh();
        if (mSelectionChanged)
        {
            mSelectionChanged();
        }
    }

    void AnimatorGraphCtrl::OnLeftDown(wxMouseEvent& event)
    {
        SetFocus();
        mMouse = event.GetPosition();
        if (mController == nullptr)
        {
            return;
        }

        const size_t node = HitNode(mMouse);
        if (mLinkFrom != NoNode)
        {
            FinishLink(node);
            return;
        }

        if (node != NoNode)
        {
            AnimatorGraphSelection selection;
            selection.Kind = node == AnyStateNode ? AnimatorGraphSelectionKind::AnyState : AnimatorGraphSelectionKind::State;
            selection.State = node == AnyStateNode ? AnimatorController::NoIndex : node;
            Select(selection);
            mDragNode = node;
            mDragOffset = mMouse - GetNodeRect(node).GetPosition();
            if (!HasCapture()) // The middle button may be panning
            {
                CaptureMouse();
            }
            return;
        }

        AnimatorGraphSelection selection;
        const bool isOnArrow = HitTransition(mMouse, selection); // None when no arrow is there
        if (!isOnArrow && event.AltDown())
        {
            StartPan(mMouse, wxMOUSE_BTN_LEFT);
            return;
        }
        Select(selection);
    }

    void AnimatorGraphCtrl::OnLeftUp(wxMouseEvent&)
    {
        mDragNode = NoNode;
        EndPan(wxMOUSE_BTN_LEFT);
    }

    void AnimatorGraphCtrl::OnLeftDoubleClick(wxMouseEvent& event)
    {
        const size_t node = HitNode(event.GetPosition());
        // The second press of a double click comes here instead of OnLeftDown
        if (node == NoNode && event.AltDown())
        {
            OnLeftDown(event);
            return;
        }
        if (node != NoNode && node != AnyStateNode && mOpenState)
        {
            mOpenState(node);
        }
    }

    void AnimatorGraphCtrl::OnRightDown(wxMouseEvent& event)
    {
        SetFocus();
        mMouse = event.GetPosition();
        mLinkFrom = NoNode;
        if (mController == nullptr)
        {
            return;
        }

        wxMenu menu;
        const size_t node = HitNode(mMouse);
        AnimatorGraphSelection transition;
        if (node != NoNode)
        {
            AnimatorGraphSelection selection;
            selection.Kind = node == AnyStateNode ? AnimatorGraphSelectionKind::AnyState : AnimatorGraphSelectionKind::State;
            selection.State = node == AnyStateNode ? AnimatorController::NoIndex : node;
            Select(selection);
            menu.Append(ID_MakeTransition, "Make Transition");
            if (node != AnyStateNode)
            {
                menu.Append(ID_SetDefault, "Set as Default State")->Enable(node != mController->GetDefaultState());
                menu.AppendSeparator();
                menu.Append(ID_Delete, "Delete State");
            }
        }
        else if (HitTransition(mMouse, transition))
        {
            Select(transition);
            menu.Append(ID_Delete, "Delete Transition");
        }
        else
        {
            menu.Append(ID_CreateState, "Create State");
        }

        const wxPoint point = mMouse;
        switch (GetPopupMenuSelectionFromUser(menu, point))
        {
        case ID_CreateState:
            CreateState(point);
            break;
        case ID_MakeTransition:
            mLinkFrom = node;
            Refresh();
            break;
        case ID_SetDefault:
            mController->SetDefaultState(node);
            Refresh();
            NotifyStructureChanged("Set Default State");
            break;
        case ID_Delete:
            DeleteSelection();
            break;
        default:
            break;
        }
    }

    void AnimatorGraphCtrl::OnMiddleDown(wxMouseEvent& event)
    {
        StartPan(event.GetPosition(), wxMOUSE_BTN_MIDDLE);
    }

    void AnimatorGraphCtrl::StartPan(const wxPoint& point, wxMouseButton button)
    {
        if (mPanButton != wxMOUSE_BTN_NONE)
        {
            return;
        }
        mPanButton = button;
        mPanStart = point - mPan;
        if (!HasCapture())
        {
            CaptureMouse();
        }
    }

    void AnimatorGraphCtrl::EndPan(wxMouseButton button)
    {
        if (mPanButton == button)
        {
            mPanButton = wxMOUSE_BTN_NONE;
        }
        ReleaseCapture();
    }

    void AnimatorGraphCtrl::OnMiddleUp(wxMouseEvent&)
    {
        EndPan(wxMOUSE_BTN_MIDDLE);
    }

    void AnimatorGraphCtrl::OnMotion(wxMouseEvent& event)
    {
        mMouse = event.GetPosition();
        if (mPanButton != wxMOUSE_BTN_NONE)
        {
            mPan = mMouse - mPanStart;
            Refresh();
        }
        else if (mDragNode != NoNode && event.LeftIsDown() && mController != nullptr)
        {
            const wxPoint corner = mMouse - mDragOffset - mPan;
            SetNodePosition(mDragNode, glm::vec2(static_cast<float>(corner.x), static_cast<float>(corner.y)));
            Refresh();
        }
        else if (mLinkFrom != NoNode)
        {
            Refresh();
        }
    }

    void AnimatorGraphCtrl::OnCaptureLost(wxMouseCaptureLostEvent&)
    {
        mDragNode = NoNode;
        mPanButton = wxMOUSE_BTN_NONE;
    }

    void AnimatorGraphCtrl::ReleaseCapture()
    {
        if (HasCapture() && mDragNode == NoNode && mPanButton == wxMOUSE_BTN_NONE)
        {
            ReleaseMouse();
        }
    }

    void AnimatorGraphCtrl::OnKeyDown(wxKeyEvent& event)
    {
        if (event.GetKeyCode() == WXK_DELETE)
        {
            DeleteSelection();
        }
        else if (event.GetKeyCode() == WXK_ESCAPE && mLinkFrom != NoNode)
        {
            mLinkFrom = NoNode;
            Refresh();
        }
        else
        {
            event.Skip();
        }
    }

    // ------------------------------------------------------------------------------------------------------------
    // Edits
    // ------------------------------------------------------------------------------------------------------------

    void AnimatorGraphCtrl::CreateState(const wxPoint& point)
    {
        std::vector<std::string> names;
        for (const AnimatorState& state : mController->GetStates())
        {
            names.push_back(state.Name);
        }
        for (const Shared<CoreEngine::AnimationClip>& clip : mController->GetClips())
        {
            names.push_back(clip->GetName());
        }
        // The state and its new clip share the name.
        const std::string name = AnimationEditing::MakeUniqueName("State", names);
        mController->AddState(name, mController->CreateClip(name));
        FollowStates();

        AnimatorGraphSelection selection;
        selection.Kind = AnimatorGraphSelectionKind::State;
        selection.State = mController->GetStates().size() - 1;
        SetNodePosition(
            selection.State,
            glm::vec2(
                static_cast<float>(point.x - mPan.x) - NodeWidth / 2.f,
                static_cast<float>(point.y - mPan.y) - NodeHeight / 2.f
            )
        );
        mSelection = selection;
        Refresh();
        NotifyStructureChanged("Create State");
    }

    void AnimatorGraphCtrl::FinishLink(size_t target)
    {
        const size_t source = mLinkFrom;
        mLinkFrom = NoNode;
        Refresh();
        if (target == NoNode || target == AnyStateNode || target == source)
        {
            return; // Cancelled
        }

        AnimatorTransition* transition = source == AnyStateNode ? mController->AddAnyStateTransition(target) : mController->AddTransition(source, target);
        if (transition == nullptr)
        {
            return;
        }
        // Valid from the start: leaves at the end of the clip until conditions are added.
        transition->HasExitTime = true;
        transition->ExitTime = 1.f;

        AnimatorGraphSelection selection;
        selection.Kind = AnimatorGraphSelectionKind::Transition;
        selection.State = source == AnyStateNode ? AnimatorController::NoIndex : source;
        selection.Transition = mController->GetTransitions(selection.State)->size() - 1;
        selection.TransitionId = transition->Id;
        mSelection = selection;
        NotifyStructureChanged("Create Transition");
    }

    void AnimatorGraphCtrl::DeleteSelection()
    {
        if (mController == nullptr)
        {
            return;
        }
        bool deleted = false;
        const bool isState = mSelection.Kind == AnimatorGraphSelectionKind::State;
        if (isState)
        {
            deleted = mController->RemoveState(mSelection.State);
        }
        else if (mSelection.Kind == AnimatorGraphSelectionKind::Transition)
        {
            deleted = mController->RemoveTransition(mSelection.State, mSelection.Transition);
        }
        if (deleted)
        {
            mSelection = AnimatorGraphSelection();
            FollowStates();
            NotifyStructureChanged(isState ? "Delete State" : "Delete Transition");
        }
    }
}
