#include <Editor/Inspectors/AnimatorControllerInspector.hpp>
#include <Editor/Inspectors/PropertyHelpers.hpp>
#include <wx/propgrid/propgrid.h>
#include <algorithm>

namespace Editor
{
    using CoreEngine::AnimatorController;
    using CoreEngine::AnimatorParameter;
    using CoreEngine::AnimatorParameterSpec;
    using CoreEngine::AnimatorState;

    void AnimatorControllerInspector::Populate(wxPropertyGrid& grid, const Shared<AnimatorController>& controller)
    {
        PropertyBuilder builder(grid, "Controller", "Controller");
        PropertyEdit::Bind(
            builder.AddString("Name", controller->GetName()), [controller](const wxPGProperty& property) {
                const std::string name = PropertyReader::ReadString(property);
                if (!name.empty())
                {
                    controller->SetName(name);
                }
                return false;
            }
        );

        std::vector<std::string> states;
        for (const AnimatorState& state : controller->GetStates())
        {
            states.push_back(state.Name);
        }
        const size_t defaultState = controller->GetDefaultState();
        PropertyEdit::Bind(
            builder.AddEnum(
                "Default State", states, defaultState < states.size() ? static_cast<int>(defaultState) : -1
            ),
            [controller](const wxPGProperty& property) {
                controller->SetDefaultState(static_cast<size_t>(std::max(PropertyReader::ReadEnum(property), 0)));
                return false;
            }
        );
        builder.AddReadOnly("States", wxString::Format("%zu", states.size()));
        builder.AddReadOnly("Clips", wxString::Format("%zu", controller->GetClips().size()));

        PropertyBuilder defaults(grid, "Parameter Defaults", "Default");
        for (const AnimatorParameter& parameter : controller->GetParameters())
        {
            const AnimatorParameterSpec type = parameter.DefaultValue.Type;
            if (type == AnimatorParameterSpec::Trigger)
            {
                defaults.AddReadOnly(parameter.Name.c_str(), "Trigger (starts unset)");
                continue;
            }
            PropertyEdit::Bind(
                defaults.AddParameter(parameter.Name.c_str(), parameter.DefaultValue),
                [controller, name = parameter.Name, type](const wxPGProperty& property) {
                    const size_t index = controller->FindParameter(name);
                    if (index != AnimatorController::NoIndex)
                    {
                        controller->SetParameterDefault(index, PropertyReader::ReadParameter(property, type));
                    }
                    return false;
                }
            );
        }
    }
}
