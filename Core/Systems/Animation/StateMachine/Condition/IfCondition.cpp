#include <Systems/Animation/StateMachine/Condition/IfCondition.hpp>

namespace CoreEngine
{
    bool IfCondition::Evaluate(const AnimatorParameterValue& value) const
    {
        return value.AsNumber() != 0.f;
    }
}
