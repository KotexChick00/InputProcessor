#include <Editor/Panels/AnimatorPanel.hpp>
#include <Editor/Panels/AnimatorGraphCtrl.hpp>
#include <Editor/Animation/AnimationEditing.hpp>
#include <Editor/EditorApplication.hpp>
#include <Editor/Inspectors/PropertyHelpers.hpp>
#include <Systems/Animation/StateMachine/Condition/AnimatorConditionFactory.hpp>
#include <wx/button.h>
#include <wx/menu.h>
#include <wx/msgdlg.h>
#include <wx/propgrid/propgrid.h>
#include <wx/propgrid/props.h>
#include <wx/sizer.h>
#include <wx/stattext.h>
#include <wx/textdlg.h>
#include <algorithm>
#include <cmath>
#include <format>

namespace Editor
{
    using CoreEngine::AnimationClip;
    using CoreEngine::AnimationWrapMode;
    using CoreEngine::AnimatorComponent;
    using CoreEngine::AnimatorConditionFactory;
    using CoreEngine::AnimatorConditionSpec;
    using CoreEngine::AnimatorController;
    using CoreEngine::AnimatorParameter;
    using CoreEngine::AnimatorParameterSpec;
    using CoreEngine::AnimatorParameterValue;
    using CoreEngine::AnimatorState;
    using CoreEngine::AnimatorTransition;
    using CoreEngine::IAnimatorCondition;
    using CoreEngine::Node;

    namespace
    {
        constexpr int IdlePassesBeforeRebuild = 2; // As InspectorPanel
        constexpr const char* ParameterGroup = "Param";
        constexpr const char* ControllerGroup = "Controller";
        constexpr const char* DefaultsGroup = "Default";
        constexpr const char* StateGroup = "State";
        constexpr const char* TransitionGroup = "Transition";
        constexpr const char* ConditionGroup = "Condition"; // + index

        // Splits a property name "Group.Field" (Field may hold dots: parameter names).
        bool SplitName(const wxString& name, std::string& group, std::string& field)
        {
            const std::string text = name.utf8_string();
            const size_t dot = text.find('.');
            if (dot == std::string::npos)
            {
                return false;
            }
            group = text.substr(0, dot);
            field = text.substr(dot + 1);
            return true;
        }

        wxPropertyGrid* CreateGrid(wxWindow* parent)
        {
            return new wxPropertyGrid(parent, wxID_ANY, wxDefaultPosition, wxDefaultSize, wxPG_DEFAULT_STYLE | wxPG_SPLITTER_AUTO_CENTER);
        }
    }

    AnimatorPanel::AnimatorPanel(wxWindow* parent)
        : wxPanel(parent, wxID_ANY)
    {
        wxPropertyGrid::RegisterAdditionalEditors(); // Spin editors

        // --- Shown when the selection has no animator ---
        mEmpty = new wxPanel(this);
        mEmptyText = new wxStaticText(mEmpty, wxID_ANY, "Select a node to animate it.");
        mAddAnimatorButton = new wxButton(mEmpty, wxID_ANY, "Add Animator");
        auto* emptySizer = new wxBoxSizer(wxVERTICAL);
        emptySizer->AddStretchSpacer();
        emptySizer->Add(mEmptyText, 0, wxALIGN_CENTER | wxALL, 6);
        emptySizer->Add(mAddAnimatorButton, 0, wxALIGN_CENTER | wxALL, 6);
        emptySizer->AddStretchSpacer();
        mEmpty->SetSizer(emptySizer);

        mContent = new wxPanel(this);

        // --- Left: playback and parameters ---
        mPlayButton = new wxButton(mContent, wxID_ANY, "Play", wxDefaultPosition, wxDefaultSize, wxBU_EXACTFIT);
        auto* stopButton = new wxButton(mContent, wxID_ANY, "Stop", wxDefaultPosition, wxDefaultSize, wxBU_EXACTFIT);
        stopButton->SetToolTip("Back to the default state with the default parameter values");
        mStatus = new wxStaticText(mContent, wxID_ANY, wxEmptyString);
        mParameterGrid = CreateGrid(mContent);
        auto* addParameterButton = new wxButton(mContent, wxID_ANY, "Add", wxDefaultPosition, wxDefaultSize, wxBU_EXACTFIT);
        auto* removeParameterButton = new wxButton(mContent, wxID_ANY, "Remove", wxDefaultPosition, wxDefaultSize, wxBU_EXACTFIT);
        auto* renameParameterButton = new wxButton(mContent, wxID_ANY, "Rename", wxDefaultPosition, wxDefaultSize, wxBU_EXACTFIT);

        auto* playRow = new wxBoxSizer(wxHORIZONTAL);
        playRow->Add(mPlayButton, 1, wxRIGHT, 2);
        playRow->Add(stopButton, 1);
        auto* parameterButtons = new wxBoxSizer(wxHORIZONTAL);
        parameterButtons->Add(addParameterButton, 1, wxRIGHT, 2);
        parameterButtons->Add(removeParameterButton, 1, wxRIGHT, 2);
        parameterButtons->Add(renameParameterButton, 1);
        auto* leftColumn = new wxBoxSizer(wxVERTICAL);
        leftColumn->Add(playRow, 0, wxEXPAND | wxBOTTOM, 2);
        leftColumn->Add(mStatus, 0, wxEXPAND | wxBOTTOM, 4);
        leftColumn->Add(mParameterGrid, 1, wxEXPAND | wxBOTTOM, 2);
        leftColumn->Add(parameterButtons, 0, wxEXPAND);

        // --- Middle: the graph ---
        mGraph = new AnimatorGraphCtrl(mContent);

        // --- Right: the selection ---
        mSelectionGrid = CreateGrid(mContent);
        mAddConditionButton = new wxButton(mContent, wxID_ANY, "Add Condition", wxDefaultPosition, wxDefaultSize, wxBU_EXACTFIT);
        mRemoveConditionButton = new wxButton(mContent, wxID_ANY, "Remove Condition", wxDefaultPosition, wxDefaultSize, wxBU_EXACTFIT);
        auto* conditionButtons = new wxBoxSizer(wxHORIZONTAL);
        conditionButtons->Add(mAddConditionButton, 1, wxRIGHT, 2);
        conditionButtons->Add(mRemoveConditionButton, 1);
        auto* rightColumn = new wxBoxSizer(wxVERTICAL);
        rightColumn->Add(mSelectionGrid, 1, wxEXPAND | wxBOTTOM, 2);
        rightColumn->Add(conditionButtons, 0, wxEXPAND);

        auto* body = new wxBoxSizer(wxHORIZONTAL);
        body->Add(leftColumn, 0, wxEXPAND | wxRIGHT, 4);
        body->Add(mGraph, 1, wxEXPAND | wxRIGHT, 4);
        body->Add(rightColumn, 0, wxEXPAND);
        mParameterGrid->SetMinSize(wxSize(220, -1));
        mSelectionGrid->SetMinSize(wxSize(280, -1));
        auto* contentSizer = new wxBoxSizer(wxVERTICAL);
        contentSizer->Add(body, 1, wxEXPAND | wxALL, 4);
        mContent->SetSizer(contentSizer);

        auto* sizer = new wxBoxSizer(wxVERTICAL);
        sizer->Add(mEmpty, 1, wxEXPAND);
        sizer->Add(mContent, 1, wxEXPAND);
        SetSizer(sizer);

        // --- Events ---
        mAddAnimatorButton->Bind(wxEVT_BUTTON, [this](wxCommandEvent&)
        {
            Node* selected = mEditor != nullptr ? mEditor->GetSelected() : nullptr;
            if (selected != nullptr)
            {
                AnimationEditing::EnsureAnimator(*selected);
                mEditor->NotifyComponentsChanged();
            }
        });
        mPlayButton->Bind(wxEVT_BUTTON, [this](wxCommandEvent&)
        {
            if (AnimatorComponent* animator = GetAnimator())
            {
                if (animator->IsPlaying())
                {
                    animator->Pause();
                    NotifyChanged(); // The inspector shows the values where it paused
                }
                else
                {
                    animator->Play();
                }
                UpdateStatus();
            }
        });
        stopButton->Bind(wxEVT_BUTTON, [this](wxCommandEvent&)
        {
            if (AnimatorComponent* animator = GetAnimator())
            {
                animator->Stop();
                UpdateStatus();
                RequestGridRebuild(); // Parameter values back to the defaults
                NotifyChanged();
            }
        });
        addParameterButton->Bind(wxEVT_BUTTON, [this](wxCommandEvent&) { OnAddParameter(); });
        removeParameterButton->Bind(wxEVT_BUTTON, [this](wxCommandEvent&) { OnRemoveParameter(); });
        renameParameterButton->Bind(wxEVT_BUTTON, [this](wxCommandEvent&) { OnRenameParameter(); });
        mAddConditionButton->Bind(wxEVT_BUTTON, [this](wxCommandEvent&) { OnAddCondition(); });
        mRemoveConditionButton->Bind(wxEVT_BUTTON, [this](wxCommandEvent&) { OnRemoveCondition(); });
        mParameterGrid->Bind(wxEVT_PG_CHANGED, &AnimatorPanel::OnParameterChanged, this);
        mSelectionGrid->Bind(wxEVT_PG_CHANGED, &AnimatorPanel::OnSelectionPropertyChanged, this);
        Bind(wxEVT_IDLE, &AnimatorPanel::OnIdle, this);

        mGraph->SetSelectionChangedCallback([this]() { RequestGridRebuild(); });
        mGraph->SetStructureChangedCallback([this]() { NotifyStructureChanged(); });
        mGraph->SetOpenStateCallback([this](size_t index)
        {
            const AnimatorState* state = mSelection.GetController() != nullptr ? mSelection.GetController()->GetState(index) : nullptr;
            if (state != nullptr && state->Clip != nullptr && mOpenClip)
            {
                mOpenClip(state->Clip);
            }
        });

        Rebuild();
    }

    AnimatorPanel::~AnimatorPanel() = default;

    void AnimatorPanel::SetEditor(EditorApplication* editor)
    {
        mEditor = editor;
        mSelection.Clear();
        mGraph->SetController(nullptr, nullptr);
        // Now: attach/detach doesn't come from a grid event.
        mRebuildPending = false;
        mParameterGrid->ClearSelection(false);
        mSelectionGrid->ClearSelection(false);
        Rebuild();
        RebuildGridsNow();
    }

    AnimatorComponent* AnimatorPanel::GetAnimator() const
    {
        return mSelection.GetAnimator();
    }

    void AnimatorPanel::NodeRemoving(const Node& removed)
    {
        if (mSelection.NodeRemoving(removed))
        {
            mGraph->SetController(nullptr, nullptr); // Rebuild() follows with the new selection
        }
    }

    AnimatorTransition* AnimatorPanel::GetSelectedTransition() const
    {
        const AnimatorGraphSelection& selection = mGraph->GetSelection();
        if (mSelection.GetController() == nullptr || selection.Kind != AnimatorGraphSelectionKind::Transition)
        {
            return nullptr;
        }
        std::vector<AnimatorTransition>* transitions = mSelection.GetController()->GetTransitions(selection.State);
        return transitions != nullptr && selection.Transition < transitions->size() ? &(*transitions)[selection.Transition] : nullptr;
    }

    // ------------------------------------------------------------------------------------------------------------
    // Rebuild
    // ------------------------------------------------------------------------------------------------------------

    void AnimatorPanel::Rebuild()
    {
        Node* selected = mEditor != nullptr ? mEditor->GetSelected() : nullptr;

        if (mSelection.Follow(selected))
        {
            mGraph->SetController(mSelection.GetController(), [this]() -> const AnimatorComponent* { return GetAnimator(); });
        }

        // The selected state or transition may have been removed meanwhile (e.g. by the Animation panel).
        const AnimatorGraphSelection& selection = mGraph->GetSelection();
        const bool stateGone = selection.Kind == AnimatorGraphSelectionKind::State && (mSelection.GetController() == nullptr || mSelection.GetController()->GetState(selection.State) == nullptr);
        if (stateGone || (selection.Kind == AnimatorGraphSelectionKind::Transition && GetSelectedTransition() == nullptr))
        {
            mGraph->SetSelection(AnimatorGraphSelection());
        }

        const bool hasController = mSelection.GetController() != nullptr;
        if (!hasController)
        {
            mEmptyText->SetLabel(selected != nullptr ? wxString::FromUTF8(selected->GetName() + " and its parents have no Animator.") : wxString("Select a node to animate it."));
            mAddAnimatorButton->Enable(selected != nullptr);
        }
        mEmpty->Show(!hasController);
        mContent->Show(hasController);
        mGraph->Refresh();
        UpdateStatus();
        RequestGridRebuild();
        Layout();
    }

    void AnimatorPanel::RequestGridRebuild()
    {
        if (mRebuildPending)
        {
            return;
        }
        if (mParameterGrid->GetSelection() == nullptr && mSelectionGrid->GetSelection() == nullptr)
        {
            RebuildGridsNow();
            return;
        }
        // Hides the editor controls; the grids destroy them on idle.
        mParameterGrid->ClearSelection(false);
        mSelectionGrid->ClearSelection(false);
        mRebuildPending = true;
        mIdlePassesToWait = IdlePassesBeforeRebuild;
    }

    void AnimatorPanel::OnIdle(wxIdleEvent& event)
    {
        event.Skip();
        if (!mRebuildPending)
        {
            return;
        }
        if (mParameterGrid->GetSelection() != nullptr || mSelectionGrid->GetSelection() != nullptr)
        {
            mParameterGrid->ClearSelection(false);
            mSelectionGrid->ClearSelection(false);
            mIdlePassesToWait = IdlePassesBeforeRebuild;
        }
        if (mIdlePassesToWait > 0)
        {
            --mIdlePassesToWait;
            event.RequestMore();
            return;
        }
        mRebuildPending = false;
        RebuildGridsNow();
    }

    void AnimatorPanel::RebuildGridsNow()
    {
        BuildParameterGrid();
        BuildSelectionGrid();
        const bool transition = GetSelectedTransition() != nullptr;
        mAddConditionButton->Enable(transition);
        mRemoveConditionButton->Enable(transition && !GetSelectedTransition()->GetConditions().empty());
    }

    void AnimatorPanel::BuildParameterGrid()
    {
        mParameterGrid->Freeze();
        mParameterGrid->Clear();
        if (mSelection.GetController() != nullptr)
        {
            wxPGProperty* category = mParameterGrid->Append(new wxPropertyCategory("Parameters", "Category.Parameters"));
            PropertyBuilder builder(*mParameterGrid, category, ParameterGroup);
            const AnimatorComponent* animator = GetAnimator();
            const auto& parameters = mSelection.GetController()->GetParameters();
            const bool bound = animator != nullptr && animator->GetParameterValues().size() == parameters.size();
            for (size_t i = 0; i < parameters.size(); ++i)
            {
                const AnimatorParameterValue value = bound ? animator->GetParameterValues()[i] : parameters[i].DefaultValue;
                const char* label = parameters[i].Name.c_str();
                switch (parameters[i].DefaultValue.Type)
                {
                case AnimatorParameterSpec::Float:
                    builder.AddFloat(label, value.Float);
                    break;
                case AnimatorParameterSpec::Int:
                    builder.AddFloat(label, value.Int, 1.0);
                    break;
                case AnimatorParameterSpec::Bool:
                case AnimatorParameterSpec::Trigger:
                    builder.AddBool(label, value.Bool)->SetHelpString(parameters[i].DefaultValue.Type == AnimatorParameterSpec::Trigger ? "Trigger: reset when a transition using it fires" : "");
                    break;
                }
            }
            if (parameters.empty())
            {
                builder.AddReadOnly("(none)", "Add one below");
            }
        }
        mParameterGrid->Thaw();
    }

    void AnimatorPanel::BuildSelectionGrid()
    {
        mSelectionGrid->Freeze();
        mSelectionGrid->Clear();
        if (mSelection.GetController() == nullptr)
        {
            mSelectionGrid->Thaw();
            return;
        }

        const auto& states = mSelection.GetController()->GetStates();
        const auto stateName = [&states](size_t index) -> std::string
        {
            return index < states.size() ? states[index].Name : std::string("Any State");
        };
        const AnimatorGraphSelection& selection = mGraph->GetSelection();

        switch (selection.Kind)
        {
        case AnimatorGraphSelectionKind::None:
        {
            wxPGProperty* category = mSelectionGrid->Append(new wxPropertyCategory("Controller", "Category.Controller"));
            PropertyBuilder builder(*mSelectionGrid, category, ControllerGroup);
            builder.AddString("Name", mSelection.GetController()->GetName());
            std::vector<std::string> names;
            for (const AnimatorState& state : states)
            {
                names.push_back(state.Name);
            }
            const size_t defaultState = mSelection.GetController()->GetDefaultState();
            builder.AddEnum("Default State", names, defaultState < names.size() ? static_cast<int>(defaultState) : -1);
            builder.AddReadOnly("States", wxString::Format("%zu", states.size()));
            builder.AddReadOnly("Clips", wxString::Format("%zu", mSelection.GetController()->GetClips().size()));

            wxPGProperty* defaults = mSelectionGrid->Append(new wxPropertyCategory("Parameter Defaults", "Category.Defaults"));
            PropertyBuilder defaultBuilder(*mSelectionGrid, defaults, DefaultsGroup);
            for (const AnimatorParameter& parameter : mSelection.GetController()->GetParameters())
            {
                switch (parameter.DefaultValue.Type)
                {
                case AnimatorParameterSpec::Float:
                    defaultBuilder.AddFloat(parameter.Name.c_str(), parameter.DefaultValue.Float);
                    break;
                case AnimatorParameterSpec::Int:
                    defaultBuilder.AddFloat(parameter.Name.c_str(), parameter.DefaultValue.Int, 1.0);
                    break;
                case AnimatorParameterSpec::Bool:
                    defaultBuilder.AddBool(parameter.Name.c_str(), parameter.DefaultValue.Bool);
                    break;
                case AnimatorParameterSpec::Trigger:
                    defaultBuilder.AddReadOnly(parameter.Name.c_str(), "Trigger (starts unset)");
                    break;
                }
            }
            break;
        }
        case AnimatorGraphSelectionKind::State:
        {
            const AnimatorState* state = mSelection.GetController()->GetState(selection.State);
            if (state == nullptr)
            {
                break;
            }
            wxPGProperty* category = mSelectionGrid->Append(new wxPropertyCategory("State", "Category.State"));
            PropertyBuilder builder(*mSelectionGrid, category, StateGroup);
            builder.AddString("Name", state->Name);
            std::vector<std::string> clips = {"(None)"};
            int clipIndex = 0;
            const auto& library = mSelection.GetController()->GetClips();
            for (size_t i = 0; i < library.size(); ++i)
            {
                clips.push_back(library[i]->GetName());
                if (library[i] == state->Clip)
                {
                    clipIndex = static_cast<int>(i) + 1;
                }
            }
            clips.push_back("<New Clip>");
            builder.AddEnum("Clip", clips, clipIndex);
            builder.AddFloat("Speed", state->Speed, 0.1, 0.0, 100.0);
            if (state->Clip != nullptr)
            {
                builder.AddEnum("Wrap Mode", AnimationEditing::GetWrapModeNames(), static_cast<int>(state->Clip->GetWrapMode()));
                builder.AddReadOnly("Clip Duration", wxString::Format("%.2f s", state->Clip->GetDuration()));
            }
            builder.AddReadOnly("Default", selection.State == mSelection.GetController()->GetDefaultState() ? "Yes" : "No");
            builder.AddReadOnly("Transitions", wxString::Format("%zu", state->Transitions.size()));
            break;
        }
        case AnimatorGraphSelectionKind::AnyState:
        {
            wxPGProperty* category = mSelectionGrid->Append(new wxPropertyCategory("Any State", "Category.AnyState"));
            PropertyBuilder builder(*mSelectionGrid, category, "AnyState");
            builder.AddReadOnly("Transitions", wxString::Format("%zu", mSelection.GetController()->GetAnyStateTransitions().size()));
            builder.AddReadOnly("Note", "Its transitions are checked first, from any state");
            break;
        }
        case AnimatorGraphSelectionKind::Transition:
        {
            const AnimatorTransition* transition = GetSelectedTransition();
            if (transition == nullptr)
            {
                break;
            }
            wxPGProperty* category = mSelectionGrid->Append(new wxPropertyCategory("Transition", "Category.Transition"));
            PropertyBuilder builder(*mSelectionGrid, category, TransitionGroup);
            builder.AddReadOnly("From", wxString::FromUTF8(stateName(selection.State)));
            builder.AddReadOnly("To", wxString::FromUTF8(stateName(transition->TargetState)));
            builder.AddBool("Has Exit Time", transition->HasExitTime);
            builder.AddFloat("Exit Time", transition->ExitTime, 0.05, 0.0, 100.0)->SetHelpString("Normalized time of the source state: 1 = end of its clip");
            builder.AddFloat("Duration", transition->Duration, 0.05, 0.0, 100.0)->SetHelpString("Crossfade length in seconds");
            if (!transition->IsValid())
            {
                builder.AddReadOnly("Warning", "Never fires: add a condition or an exit time");
            }

            std::vector<std::string> parameterNames;
            for (const AnimatorParameter& parameter : mSelection.GetController()->GetParameters())
            {
                parameterNames.push_back(parameter.Name);
            }
            const auto& conditions = transition->GetConditions();
            for (size_t i = 0; i < conditions.size(); ++i)
            {
                const IAnimatorCondition& condition = *conditions[i];
                const std::string group = ConditionGroup + std::to_string(i);
                wxPGProperty* conditionCategory = mSelectionGrid->Append(new wxPropertyCategory(wxString::Format("Condition %zu", i + 1), "Category." + group));
                PropertyBuilder conditionBuilder(*mSelectionGrid, conditionCategory, group);

                const size_t parameterIndex = mSelection.GetController()->FindParameter(condition.GetParameter());
                std::vector<std::string> choices = parameterNames;
                if (parameterIndex == AnimatorController::NoIndex)
                {
                    choices.push_back("(missing: " + condition.GetParameter() + ")");
                }
                conditionBuilder.AddEnum("Parameter", choices, parameterIndex != AnimatorController::NoIndex ? static_cast<int>(parameterIndex) : static_cast<int>(choices.size()) - 1);
                if (parameterIndex == AnimatorController::NoIndex)
                {
                    continue;
                }

                const AnimatorParameterSpec type = mSelection.GetController()->GetParameters()[parameterIndex].DefaultValue.Type;
                const std::vector<AnimatorConditionSpec> allowed = AnimationEditing::GetAllowedConditionSpecs(type);
                std::vector<std::string> modes;
                int modeIndex = -1;
                for (size_t m = 0; m < allowed.size(); ++m)
                {
                    modes.push_back(AnimationEditing::GetConditionSpecNames()[static_cast<size_t>(allowed[m])]);
                    if (allowed[m] == condition.GetSpec())
                    {
                        modeIndex = static_cast<int>(m);
                    }
                }
                conditionBuilder.AddEnum("Mode", modes, modeIndex);
                if (AnimationEditing::IsNumericParameter(type))
                {
                    conditionBuilder.AddFloat("Threshold", condition.GetThreshold(), type == AnimatorParameterSpec::Int ? 1.0 : 0.1);
                }
            }
            break;
        }
        }
        mSelectionGrid->ExpandAll();
        mSelectionGrid->Thaw();
    }

    // ------------------------------------------------------------------------------------------------------------
    // Every frame
    // ------------------------------------------------------------------------------------------------------------

    void AnimatorPanel::Tick()
    {
        if (mEditor == nullptr)
        {
            return;
        }
        const AnimatorComponent* animator = GetAnimator();
        if (animator == nullptr || !animator->IsPlaying())
        {
            return;
        }
        mGraph->Refresh();
        UpdateStatus();
        UpdateParameterValues();
    }

    void AnimatorPanel::UpdateParameterValues()
    {
        const AnimatorComponent* animator = GetAnimator();
        if (animator == nullptr || mSelection.GetController() == nullptr || mRebuildPending)
        {
            return;
        }
        const auto& parameters = mSelection.GetController()->GetParameters();
        const auto& values = animator->GetParameterValues();
        if (values.size() != parameters.size())
        {
            return; // Not rebound yet
        }
        for (size_t i = 0; i < parameters.size(); ++i)
        {
            wxPGProperty* property = mParameterGrid->GetPropertyByName(wxString(ParameterGroup) + "." + wxString::FromUTF8(parameters[i].Name));
            if (property == nullptr || property == mParameterGrid->GetSelection())
            {
                continue; // Being edited
            }
            const AnimatorParameterValue& value = values[i];
            if (value.Type == AnimatorParameterSpec::Bool || value.Type == AnimatorParameterSpec::Trigger)
            {
                if (property->GetValue().GetBool() != value.Bool)
                {
                    mParameterGrid->SetPropertyValue(property, value.Bool);
                }
            }
            else
            {
                const double number = value.AsNumber();
                if (property->GetValue().GetDouble() != number)
                {
                    mParameterGrid->SetPropertyValue(property, number);
                }
            }
        }
    }

    void AnimatorPanel::UpdateStatus()
    {
        const AnimatorComponent* animator = GetAnimator();
        if (animator == nullptr || mSelection.GetController() == nullptr)
        {
            mStatus->SetLabel(wxEmptyString);
            return;
        }
        mPlayButton->SetLabel(animator->IsPlaying() ? "Pause" : "Play");
        std::string text = animator->GetCurrentStateName();
        if (text.empty())
        {
            text = "(no state)";
        }
        if (animator->IsInTransition())
        {
            const AnimatorState* next = mSelection.GetController()->GetState(animator->GetNextState());
            text += std::format(" -> {} ({:.0f}%)", next != nullptr ? next->Name : std::string("?"), animator->GetTransitionProgress() * 100.f);
        }
        text += animator->IsPlaying() ? "  [playing]" : "  [paused]";
        const wxString label = wxString::FromUTF8(text);
        if (mStatus->GetLabel() != label)
        {
            mStatus->SetLabel(label);
        }
    }

    // ------------------------------------------------------------------------------------------------------------
    // Edits
    // ------------------------------------------------------------------------------------------------------------

    void AnimatorPanel::OnParameterChanged(wxPropertyGridEvent& event)
    {
        AnimatorComponent* animator = GetAnimator();
        wxPGProperty* property = event.GetProperty();
        std::string group, name;
        if (animator == nullptr || mSelection.GetController() == nullptr || property == nullptr || !SplitName(property->GetName(), group, name) || group != ParameterGroup)
        {
            return;
        }
        const size_t index = mSelection.GetController()->FindParameter(name);
        if (index == AnimatorController::NoIndex)
        {
            return;
        }
        switch (mSelection.GetController()->GetParameters()[index].DefaultValue.Type)
        {
        case AnimatorParameterSpec::Float:
            animator->SetFloat(name, PropertyReader::ReadFloat(*property));
            break;
        case AnimatorParameterSpec::Int:
            animator->SetInt(name, static_cast<int>(std::lround(PropertyReader::ReadFloat(*property))));
            break;
        case AnimatorParameterSpec::Bool:
            animator->SetBool(name, PropertyReader::ReadBool(*property));
            break;
        case AnimatorParameterSpec::Trigger:
            if (PropertyReader::ReadBool(*property))
            {
                animator->SetTrigger(name);
            }
            else
            {
                animator->ResetTrigger(name);
            }
            break;
        }
    }

    void AnimatorPanel::OnSelectionPropertyChanged(wxPropertyGridEvent& event)
    {
        wxPGProperty* property = event.GetProperty();
        std::string group, field;
        if (mSelection.GetController() == nullptr || property == nullptr || !SplitName(property->GetName(), group, field))
        {
            return;
        }
        const AnimatorGraphSelection& selection = mGraph->GetSelection();
        bool structure = false;

        if (group == ControllerGroup)
        {
            if (field == "Name")
            {
                const std::string name = PropertyReader::ReadString(*property);
                if (!name.empty())
                {
                    mSelection.GetController()->SetName(name);
                }
            }
            else if (field == "Default State")
            {
                mSelection.GetController()->SetDefaultState(static_cast<size_t>(std::max(PropertyReader::ReadEnum(*property), 0)));
            }
        }
        else if (group == DefaultsGroup)
        {
            const size_t index = mSelection.GetController()->FindParameter(field);
            if (index != AnimatorController::NoIndex)
            {
                AnimatorParameterValue value = mSelection.GetController()->GetParameters()[index].DefaultValue;
                switch (value.Type)
                {
                case AnimatorParameterSpec::Float:
                    value.Float = PropertyReader::ReadFloat(*property);
                    break;
                case AnimatorParameterSpec::Int:
                    value.Int = static_cast<int>(std::lround(PropertyReader::ReadFloat(*property)));
                    break;
                case AnimatorParameterSpec::Bool:
                    value.Bool = PropertyReader::ReadBool(*property);
                    break;
                case AnimatorParameterSpec::Trigger:
                    break;
                }
                mSelection.GetController()->SetParameterDefault(index, value);
            }
        }
        else if (group == StateGroup)
        {
            AnimatorState* state = selection.Kind == AnimatorGraphSelectionKind::State ? mSelection.GetController()->GetState(selection.State) : nullptr;
            if (state == nullptr)
            {
                return;
            }
            if (field == "Name")
            {
                // Names identify the states (Play(name), CrossFade): keep them unique and non-empty.
                const std::string name = PropertyReader::ReadString(*property);
                const size_t existing = mSelection.GetController()->FindState(name);
                if (!name.empty() && (existing == AnimatorController::NoIndex || existing == selection.State))
                {
                    state->Name = name;
                }
                else
                {
                    wxMessageBox("A state needs a name no other state has.", "Rename State", wxOK | wxICON_WARNING, this);
                }
            }
            else if (field == "Clip")
            {
                const int choice = PropertyReader::ReadEnum(*property);
                const auto& clips = mSelection.GetController()->GetClips();
                if (choice <= 0)
                {
                    state->Clip = nullptr;
                }
                else if (choice <= static_cast<int>(clips.size()))
                {
                    state->Clip = clips[choice - 1];
                }
                else
                {
                    std::vector<std::string> names;
                    for (const Shared<AnimationClip>& clip : clips)
                    {
                        names.push_back(clip->GetName());
                    }
                    const std::string name = AnimationEditing::MakeUniqueName(state->Name, names);
                    state->Clip = mSelection.GetController()->CreateClip(name);
                }
                structure = true;
            }
            else if (field == "Speed")
            {
                state->Speed = std::max(PropertyReader::ReadFloat(*property), 0.f);
            }
            else if (field == "Wrap Mode" && state->Clip != nullptr)
            {
                state->Clip->SetWrapMode(static_cast<AnimationWrapMode>(PropertyReader::ReadEnum(*property)));
            }
        }
        else if (group == TransitionGroup)
        {
            AnimatorTransition* transition = GetSelectedTransition();
            if (transition == nullptr)
            {
                return;
            }
            if (field == "Has Exit Time")
            {
                transition->HasExitTime = PropertyReader::ReadBool(*property);
            }
            else if (field == "Exit Time")
            {
                transition->ExitTime = std::max(PropertyReader::ReadFloat(*property), 0.f);
            }
            else if (field == "Duration")
            {
                transition->Duration = std::max(PropertyReader::ReadFloat(*property), 0.f);
            }
        }
        else if (group.starts_with(ConditionGroup))
        {
            AnimatorTransition* transition = GetSelectedTransition();
            const size_t index = static_cast<size_t>(std::atoi(group.c_str() + std::char_traits<char>::length(ConditionGroup)));
            if (transition == nullptr || index >= transition->GetConditions().size())
            {
                return;
            }
            const IAnimatorCondition& condition = *transition->GetConditions()[index];
            const auto& parameters = mSelection.GetController()->GetParameters();
            if (field == "Parameter")
            {
                const int choice = PropertyReader::ReadEnum(*property);
                if (choice < 0 || choice >= static_cast<int>(parameters.size()))
                {
                    return; // The "(missing)" entry
                }
                const AnimatorParameter& parameter = parameters[choice];
                const std::vector<AnimatorConditionSpec> allowed = AnimationEditing::GetAllowedConditionSpecs(parameter.DefaultValue.Type);
                // Keep the mode when it fits the new parameter's type, else take the first that does.
                const bool fits = std::find(allowed.begin(), allowed.end(), condition.GetSpec()) != allowed.end();
                transition->SetCondition(index, AnimatorConditionFactory::Create(fits ? condition.GetSpec() : allowed.front(), parameter.Name, condition.GetThreshold()));
            }
            else if (field == "Mode")
            {
                const size_t parameterIndex = mSelection.GetController()->FindParameter(condition.GetParameter());
                const int choice = PropertyReader::ReadEnum(*property);
                if (parameterIndex == AnimatorController::NoIndex || choice < 0)
                {
                    return;
                }
                const std::vector<AnimatorConditionSpec> allowed = AnimationEditing::GetAllowedConditionSpecs(parameters[parameterIndex].DefaultValue.Type);
                if (choice < static_cast<int>(allowed.size()))
                {
                    transition->SetCondition(index, AnimatorConditionFactory::Create(allowed[choice], condition.GetParameter(), condition.GetThreshold()));
                }
            }
            else if (field == "Threshold")
            {
                transition->GetConditions()[index]->SetThreshold(PropertyReader::ReadFloat(*property));
            }
        }
        else
        {
            return;
        }

        if (structure)
        {
            NotifyStructureChanged();
            return;
        }
        mGraph->Refresh();
        RequestGridRebuild(); // After this event: names, validity and the allowed modes may have changed
        NotifyChanged();
    }

    void AnimatorPanel::OnAddParameter()
    {
        if (mSelection.GetController() == nullptr)
        {
            return;
        }
        wxMenu menu;
        const auto& typeNames = AnimationEditing::GetParameterSpecNames();
        for (size_t i = 0; i < typeNames.size(); ++i)
        {
            menu.Append(static_cast<int>(i) + 1, wxString::FromUTF8(typeNames[i]));
        }
        const int choice = GetPopupMenuSelectionFromUser(menu);
        if (choice < 1 || choice > static_cast<int>(typeNames.size()))
        {
            return;
        }
        const auto type = static_cast<AnimatorParameterSpec>(choice - 1);

        std::vector<std::string> names;
        for (const AnimatorParameter& parameter : mSelection.GetController()->GetParameters())
        {
            names.push_back(parameter.Name);
        }
        const wxString name = wxGetTextFromUser("Name of the new parameter:", "Add Parameter", wxString::FromUTF8(AnimationEditing::MakeUniqueName("New " + typeNames[choice - 1], names)), this);
        if (name.IsEmpty())
        {
            return;
        }
        if (!mSelection.GetController()->AddParameter(AnimationEditing::MakeUniqueName(name.utf8_string(), names), type))
        {
            return;
        }
        NotifyStructureChanged();
    }

    void AnimatorPanel::OnRemoveParameter()
    {
        if (mSelection.GetController() == nullptr || mSelection.GetController()->GetParameters().empty())
        {
            return;
        }
        wxMenu menu;
        const auto& parameters = mSelection.GetController()->GetParameters();
        for (size_t i = 0; i < parameters.size(); ++i)
        {
            menu.Append(static_cast<int>(i) + 1, wxString::FromUTF8(parameters[i].Name));
        }
        const int choice = GetPopupMenuSelectionFromUser(menu);
        if (choice < 1 || choice > static_cast<int>(parameters.size()))
        {
            return;
        }
        const std::string name = parameters[choice - 1].Name;
        const wxString message = wxString::FromUTF8("Remove the parameter '" + name + "'? The conditions using it will never pass.");
        if (wxMessageBox(message, "Remove Parameter", wxYES_NO | wxICON_QUESTION, this) == wxYES && mSelection.GetController()->RemoveParameter(name))
        {
            NotifyStructureChanged();
        }
    }

    void AnimatorPanel::OnRenameParameter()
    {
        if (mSelection.GetController() == nullptr || mSelection.GetController()->GetParameters().empty())
        {
            return;
        }
        wxMenu menu;
        const auto& parameters = mSelection.GetController()->GetParameters();
        for (size_t i = 0; i < parameters.size(); ++i)
        {
            menu.Append(static_cast<int>(i) + 1, wxString::FromUTF8(parameters[i].Name));
        }
        const int choice = GetPopupMenuSelectionFromUser(menu);
        if (choice < 1 || choice > static_cast<int>(parameters.size()))
        {
            return;
        }
        const size_t index = static_cast<size_t>(choice - 1);
        const wxString name = wxGetTextFromUser("New name of the parameter:", "Rename Parameter", wxString::FromUTF8(parameters[index].Name), this);
        if (name.IsEmpty() || name.utf8_string() == mSelection.GetController()->GetParameters()[index].Name)
        {
            return;
        }
        if (!mSelection.GetController()->RenameParameter(index, name.utf8_string()))
        {
            wxMessageBox("Another parameter already has this name.", "Rename Parameter", wxOK | wxICON_WARNING, this);
            return;
        }
        NotifyStructureChanged();
    }

    void AnimatorPanel::OnAddCondition()
    {
        AnimatorTransition* transition = GetSelectedTransition();
        if (transition == nullptr)
        {
            return;
        }
        const auto& parameters = mSelection.GetController()->GetParameters();
        if (parameters.empty())
        {
            wxMessageBox("Add a parameter first (left column).", "Add Condition", wxOK | wxICON_INFORMATION, this);
            return;
        }
        const AnimatorParameter& parameter = parameters.front();
        transition->AddCondition(AnimationEditing::GetAllowedConditionSpecs(parameter.DefaultValue.Type).front(), parameter.Name);
        mSelection.GetController()->MarkChanged();
        NotifyStructureChanged();
    }

    void AnimatorPanel::OnRemoveCondition()
    {
        AnimatorTransition* transition = GetSelectedTransition();
        if (transition == nullptr || transition->GetConditions().empty())
        {
            return;
        }
        size_t index = 0;
        const auto& conditions = transition->GetConditions();
        if (conditions.size() > 1)
        {
            wxMenu menu;
            for (size_t i = 0; i < conditions.size(); ++i)
            {
                menu.Append(static_cast<int>(i) + 1, wxString::FromUTF8(std::to_string(i + 1) + ": " + AnimationEditing::DescribeCondition(*conditions[i])));
            }
            const int choice = GetPopupMenuSelectionFromUser(menu);
            if (choice < 1 || choice > static_cast<int>(conditions.size()))
            {
                return;
            }
            index = static_cast<size_t>(choice - 1);
        }
        transition->RemoveCondition(index);
        mSelection.GetController()->MarkChanged();
        NotifyStructureChanged();
    }

    void AnimatorPanel::NotifyStructureChanged()
    {
        if (AnimatorComponent* animator = GetAnimator())
        {
            animator->Rebind(); // Now, so the parameter grid gets the new values
        }
        mGraph->Refresh();
        UpdateStatus();
        RequestGridRebuild();
        NotifyChanged();
    }

    void AnimatorPanel::NotifyChanged()
    {
        if (mEditor != nullptr)
        {
            mEditor->NotifyComponentsChanged();
        }
    }
}
