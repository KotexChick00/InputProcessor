#include <Editor/Inspectors/AnimatorTransitionInspector.hpp>
#include <Editor/Animation/AnimationEditing.hpp>
#include <Editor/Inspectors/PropertyHelpers.hpp>
#include <Systems/Animation/StateMachine/Condition/AnimatorConditionFactory.hpp>
#include <wx/propgrid/propgrid.h>
#include <algorithm>

namespace Editor
{
    using CoreEngine::AnimatorConditionFactory;
    using CoreEngine::AnimatorConditionSpec;
    using CoreEngine::AnimatorController;
    using CoreEngine::AnimatorParameter;
    using CoreEngine::AnimatorParameterSpec;
    using CoreEngine::AnimatorTransition;
    using CoreEngine::IAnimatorCondition;

    namespace
    {
        // Finds a transition again when one of its fields changes: the grid may have been filled some time ago.
        struct TransitionReference
        {
            Shared<AnimatorController> Controller;
            size_t FromState;
            size_t Index;
        };

        // write(transition, property) stores the new value. None of these fields changes the controller's structure.
        template <typename Write>
        void Bind(wxPGProperty* field, const TransitionReference& reference, const Write& write)
        {
            PropertyEdit::Bind(field, [reference, write](const wxPGProperty& property) {
                AnimatorTransition* transition =
                    AnimationEditing::FindTransition(*reference.Controller, reference.FromState, reference.Index);
                if (transition != nullptr)
                {
                    write(*transition, property);
                }
                return false;
            });
        }

        // The same for condition index of the transition.
        template <typename Write>
        void BindCondition(wxPGProperty* field, const TransitionReference& reference, size_t index, const Write& write)
        {
            Bind(field, reference, [index, write](AnimatorTransition& transition, const wxPGProperty& property) {
                if (index < transition.GetConditions().size())
                {
                    write(transition, *transition.GetConditions()[index], property);
                }
            });
        }

        void PopulateCondition(
            wxPropertyGrid& grid,
            const TransitionReference& reference,
            size_t index,
            const IAnimatorCondition& condition
        )
        {
            const Shared<AnimatorController>& controller = reference.Controller;
            const std::vector<AnimatorParameter>& parameters = controller->GetParameters();
            PropertyBuilder builder(
                grid, "Condition " + std::to_string(index + 1), "Condition" + std::to_string(index)
            );

            const size_t parameterIndex = controller->FindParameter(condition.GetParameter());
            const bool isMissing = parameterIndex == AnimatorController::NoIndex;
            std::vector<std::string> names;
            names.reserve(parameters.size() + 1);
            for (const AnimatorParameter& parameter : parameters)
            {
                names.push_back(parameter.Name);
            }
            if (isMissing)
            {
                names.push_back("(missing: " + condition.GetParameter() + ")");
            }
            BindCondition(
                builder.AddEnum("Parameter", names, static_cast<int>(isMissing ? names.size() - 1 : parameterIndex)),
                reference,
                index,
                [controller, index](AnimatorTransition& transition, IAnimatorCondition&, const wxPGProperty& property) {
                    const int choice = PropertyReader::ReadEnum(property);
                    if (choice >= 0 && choice < static_cast<int>(controller->GetParameters().size())) // Not "(missing)"
                    {
                        const AnimatorParameter& parameter = controller->GetParameters()[static_cast<size_t>(choice)];
                        AnimationEditing::SetConditionParameter(transition, index, parameter);
                    }
                }
            );
            if (isMissing)
            {
                return;
            }

            const AnimatorParameterSpec type = parameters[parameterIndex].DefaultValue.Type;
            const std::vector<AnimatorConditionSpec> allowed = AnimationEditing::GetAllowedConditionSpecs(type);
            std::vector<std::string> modes;
            modes.reserve(allowed.size());
            for (const AnimatorConditionSpec mode : allowed)
            {
                modes.push_back(AnimationEditing::GetConditionSpecNames()[static_cast<size_t>(mode)]);
            }
            const auto mode = std::ranges::find(allowed, condition.GetSpec());
            BindCondition(
                builder.AddEnum("Mode", modes, mode != allowed.end() ? static_cast<int>(mode - allowed.begin()) : -1),
                reference,
                index,
                [allowed,
                 index](AnimatorTransition& transition, IAnimatorCondition& edited, const wxPGProperty& property) {
                    const int choice = PropertyReader::ReadEnum(property);
                    if (choice >= 0 && choice < static_cast<int>(allowed.size()))
                    {
                        const AnimatorConditionSpec chosen = allowed[static_cast<size_t>(choice)];
                        transition.SetCondition(
                            index,
                            AnimatorConditionFactory::Create(chosen, edited.GetParameter(), edited.GetThreshold())
                        );
                    }
                }
            );
            if (AnimationEditing::IsNumericParameter(type))
            {
                BindCondition(
                    builder.AddFloat(
                        "Threshold", condition.GetThreshold(), type == AnimatorParameterSpec::Int ? 1.0 : 0.1
                    ),
                    reference,
                    index,
                    [](AnimatorTransition&, IAnimatorCondition& edited, const wxPGProperty& property) {
                        edited.SetThreshold(PropertyReader::ReadFloat(property));
                    }
                );
            }
        }
    }

    void AnimatorTransitionInspector::Populate(
        wxPropertyGrid& grid, const Shared<AnimatorController>& controller, size_t fromState, size_t transitionIndex
    )
    {
        const AnimatorTransition* transition =
            AnimationEditing::FindTransition(*controller, fromState, transitionIndex);
        if (transition == nullptr)
        {
            return;
        }
        const auto stateName = [&controller](size_t index) {
            const CoreEngine::AnimatorState* state = controller->GetState(index);
            return state != nullptr ? wxString::FromUTF8(state->Name) : wxString("Any State");
        };
        const TransitionReference reference{controller, fromState, transitionIndex};

        PropertyBuilder builder(grid, "Transition", "Transition");
        builder.AddReadOnly("From", stateName(fromState));
        builder.AddReadOnly("To", stateName(transition->TargetState));
        Bind(
            builder.AddBool("Has Exit Time", transition->HasExitTime),
            reference,
            [](AnimatorTransition& edited, const wxPGProperty& property) {
                edited.HasExitTime = PropertyReader::ReadBool(property);
            }
        );
        wxPGProperty* exitTime = builder.AddFloat("Exit Time", transition->ExitTime, 0.05, 0.0, 100.0);
        exitTime->SetHelpString("Normalized time of the source state: 1 = end of its clip");
        Bind(exitTime, reference, [](AnimatorTransition& edited, const wxPGProperty& property) {
            edited.ExitTime = std::max(PropertyReader::ReadFloat(property), 0.f);
        });
        wxPGProperty* duration =
            builder.AddFloat("Duration", transition->Duration, 0.05, 0.0, 100.0, PropertyUnit::Second);
        duration->SetHelpString("Crossfade length");
        Bind(duration, reference, [](AnimatorTransition& edited, const wxPGProperty& property) {
            edited.Duration = std::max(PropertyReader::ReadFloat(property), 0.f);
        });
        if (!transition->IsValid())
        {
            builder.AddReadOnly("Warning", "Never fires: add a condition or an exit time");
        }

        const std::vector<Unique<IAnimatorCondition>>& conditions = transition->GetConditions();
        for (size_t i = 0; i < conditions.size(); ++i)
        {
            PopulateCondition(grid, reference, i, *conditions[i]);
        }
    }
}
