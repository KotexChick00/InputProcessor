#include <Editor/Panels/AnimatorPanel.hpp>
#include <Editor/Panels/AnimatorGraphCtrl.hpp>
#include <Editor/Animation/AnimationEditing.hpp>
#include <Editor/EditorApplication.hpp>
#include <Editor/Inspectors/AnimatorControllerInspector.hpp>
#include <Editor/Inspectors/AnimatorStateInspector.hpp>
#include <Editor/Inspectors/AnimatorTransitionInspector.hpp>
#include <Editor/Inspectors/PropertyHelpers.hpp>
#include <Editor/Panels/NoAnimatorPage.hpp>
#include <Editor/Panels/PropertyGridRebuilder.hpp>
#include <wx/button.h>
#include <wx/menu.h>
#include <wx/msgdlg.h>
#include <wx/propgrid/propgrid.h>
#include <wx/sizer.h>
#include <wx/stattext.h>
#include <wx/textdlg.h>
#include <format>

namespace Editor
{
    using CoreEngine::AnimationClip;
    using CoreEngine::AnimatorComponent;
    using CoreEngine::AnimatorController;
    using CoreEngine::AnimatorParameter;
    using CoreEngine::AnimatorParameterSpec;
    using CoreEngine::AnimatorParameterValue;
    using CoreEngine::AnimatorState;
    using CoreEngine::AnimatorTransition;
    using CoreEngine::Node;

    namespace
    {
        constexpr const char* ParameterGroup = "Param"; // Names the properties of the parameter grid

        wxPropertyGrid* CreateGrid(wxWindow* parent)
        {
            return new wxPropertyGrid(parent, wxID_ANY, wxDefaultPosition, wxDefaultSize, wxPG_DEFAULT_STYLE | wxPG_SPLITTER_AUTO_CENTER);
        }
    }

    AnimatorPanel::AnimatorPanel(wxWindow* parent)
        : wxPanel(parent, wxID_ANY)
    {
        wxPropertyGrid::RegisterAdditionalEditors(); // Spin editors

        mEmpty = new NoAnimatorPage(this);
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
        mPlayButton->Bind(wxEVT_BUTTON, [this](wxCommandEvent&)
        {
            if (AnimatorComponent* animator = GetAnimator())
            {
                if (animator->IsPlaying())
                {
                    animator->Pause();
                    mEditor->RefreshInspector(); // Shows the values where it paused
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
                mGrids->Request(); // Parameter values back to the defaults
                mEditor->RefreshInspector();
            }
        });
        addParameterButton->Bind(wxEVT_BUTTON, [this](wxCommandEvent&) { OnAddParameter(); });
        removeParameterButton->Bind(wxEVT_BUTTON, [this](wxCommandEvent&) { OnRemoveParameter(); });
        renameParameterButton->Bind(wxEVT_BUTTON, [this](wxCommandEvent&) { OnRenameParameter(); });
        mAddConditionButton->Bind(wxEVT_BUTTON, [this](wxCommandEvent&) { OnAddCondition(); });
        mRemoveConditionButton->Bind(wxEVT_BUTTON, [this](wxCommandEvent&) { OnRemoveCondition(); });
        mParameterGrid->Bind(wxEVT_PG_CHANGED, &AnimatorPanel::OnParameterChanged, this);
        mSelectionGrid->Bind(wxEVT_PG_CHANGED, &AnimatorPanel::OnSelectionPropertyChanged, this);
        mGrids = std::make_unique<PropertyGridRebuilder>(
            *this, std::vector<wxPropertyGrid*>{mParameterGrid, mSelectionGrid}, [this]() { FillGrids(); }
        );

        mGraph->SetSelectionChangedCallback([this]() { mGrids->Request(); });
        mGraph->SetStructureChangedCallback([this](const std::string& name) { NotifyStructureChanged(name); });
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
        mEmpty->SetEditor(editor);
        mSelection.Clear();
        mGraph->SetController(nullptr, nullptr);
        Rebuild();
        mGrids->RebuildNow(); // Attach/detach doesn't come from a grid event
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

    void AnimatorPanel::FinishEditing()
    {
        mParameterGrid->CommitChangesFromEditor();
        mSelectionGrid->CommitChangesFromEditor();
    }

    AnimatorTransition* AnimatorPanel::GetSelectedTransition() const
    {
        const AnimatorGraphSelection& selection = mGraph->GetSelection();
        if (mSelection.GetController() == nullptr || selection.Kind != AnimatorGraphSelectionKind::Transition)
        {
            return nullptr;
        }
        return AnimationEditing::FindTransition(*mSelection.GetController(), selection.State, selection.Transition);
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

        mGraph->FollowStates();

        const bool hasController = mSelection.GetController() != nullptr;
        if (hasController)
        {
            mEmpty->Hide();
        }
        else
        {
            mEmpty->ShowFor(selected);
        }
        mContent->Show(hasController);
        UpdateStatus();
        mGrids->Request();
        Layout();
    }

    void AnimatorPanel::FillGrids()
    {
        mParameterGrid->Freeze();
        mParameterGrid->Clear();
        mSelectionGrid->Freeze();
        mSelectionGrid->Clear();
        if (mSelection.GetController() != nullptr)
        {
            FillParameterGrid();
            FillSelectionGrid();
        }
        mSelectionGrid->Thaw();
        mParameterGrid->Thaw();

        const AnimatorTransition* transition = GetSelectedTransition();
        mAddConditionButton->Enable(transition != nullptr);
        mRemoveConditionButton->Enable(transition != nullptr && !transition->GetConditions().empty());
    }

    void AnimatorPanel::FillParameterGrid()
    {
        PropertyBuilder builder(*mParameterGrid, "Parameters", ParameterGroup);
        const AnimatorComponent* animator = GetAnimator();
        const auto& parameters = mSelection.GetController()->GetParameters();
        const bool bound = animator != nullptr && animator->GetParameterValues().size() == parameters.size();
        for (size_t i = 0; i < parameters.size(); ++i)
        {
            const AnimatorParameterSpec type = parameters[i].DefaultValue.Type;
            const AnimatorParameterValue value = bound ? animator->GetParameterValues()[i] : parameters[i].DefaultValue;
            wxPGProperty* property = builder.AddParameter(parameters[i].Name.c_str(), value);
            if (type == AnimatorParameterSpec::Trigger)
            {
                property->SetHelpString("Trigger: reset when a transition using it fires");
            }
            PropertyEdit::Bind(property, [this, name = parameters[i].Name, type](const wxPGProperty& changed) {
                if (AnimatorComponent* edited = GetAnimator())
                {
                    edited->SetParameter(name, PropertyReader::ReadParameter(changed, type));
                }
                return false;
            });
        }
        if (parameters.empty())
        {
            builder.AddReadOnly("(none)", "Add one below");
        }
    }

    void AnimatorPanel::FillSelectionGrid()
    {
        const Shared<AnimatorController>& controller = mSelection.GetController();
        const AnimatorGraphSelection& selection = mGraph->GetSelection();
        switch (selection.Kind)
        {
        case AnimatorGraphSelectionKind::None:
            AnimatorControllerInspector::Populate(*mSelectionGrid, controller);
            break;
        case AnimatorGraphSelectionKind::State:
            AnimatorStateInspector::Populate(*mSelectionGrid, controller, selection.State);
            break;
        case AnimatorGraphSelectionKind::AnyState:
            AnimatorStateInspector::PopulateAnyState(*mSelectionGrid, *controller);
            break;
        case AnimatorGraphSelectionKind::Transition:
            AnimatorTransitionInspector::Populate(*mSelectionGrid, controller, selection.State, selection.Transition);
            break;
        }
        mSelectionGrid->ExpandAll();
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
        if (animator == nullptr || mSelection.GetController() == nullptr || mGrids->IsPending())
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
            if (property == nullptr)
            {
                continue;
            }
            const AnimatorParameterValue& value = values[i];
            // A check box has no half-typed value: it follows the animator even when selected (a trigger resets itself).
            if (value.Type == AnimatorParameterSpec::Bool || value.Type == AnimatorParameterSpec::Trigger)
            {
                if (property->GetValue().GetBool() != value.Bool)
                {
                    mParameterGrid->SetPropertyValue(property, value.Bool);
                }
            }
            else
            {
                if (property == mParameterGrid->GetSelection())
                {
                    continue; // Being typed
                }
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
        if (const PropertyEdit::Function edit = PropertyEdit::Get(*event.GetProperty()))
        {
            edit(*event.GetProperty());
        }
    }

    void AnimatorPanel::OnSelectionPropertyChanged(wxPropertyGridEvent& event)
    {
        const wxPGProperty& property = *event.GetProperty();
        const PropertyEdit::Function edit = PropertyEdit::Get(property);
        if (!edit)
        {
            return;
        }
        // Read first: the edit may fill the grid again, which renames the properties it removes
        const std::string name = "Change " + property.GetLabel().utf8_string();
        const AnimatorGraphSelection& selection = mGraph->GetSelection();
        const std::string field = std::format(
            "{}@{}/{}/{}",
            property.GetName().utf8_string(),
            static_cast<const void*>(mSelection.GetController().get()),
            selection.State,
            selection.Transition
        );
        const std::string mergeKey = PropertyEdit::GetMergeKey(property, field);
        if (edit(property))
        {
            NotifyStructureChanged(name);
            return;
        }
        mGraph->Refresh();
        mGrids->Request(); // After this event: names, validity and the allowed modes may have changed
        NotifyChanged(name, mergeKey);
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
        NotifyStructureChanged("Add Parameter");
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
            NotifyStructureChanged("Remove Parameter");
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
        NotifyStructureChanged("Rename Parameter");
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
        NotifyStructureChanged("Add Condition");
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
        NotifyStructureChanged("Remove Condition");
    }

    void AnimatorPanel::NotifyStructureChanged(const std::string& name)
    {
        if (AnimatorComponent* animator = GetAnimator())
        {
            animator->Rebind(); // Now, so the parameter grid gets the new values
        }
        mGraph->Refresh();
        UpdateStatus();
        mGrids->Request();
        NotifyChanged(name);
    }

    void AnimatorPanel::NotifyChanged(const std::string& name, const std::string& mergeKey)
    {
        if (mEditor != nullptr)
        {
            mEditor->NotifyComponentsChanged(name, mergeKey);
        }
    }
}
