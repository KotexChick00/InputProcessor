#include <Systems/Animation/StateMachine/Condition/GreaterCondition.hpp>

namespace CoreEngine
{
    bool GreaterCondition::Evaluate(const AnimatorParameterValue& value) const
    {
        return value.AsNumber() > GetThreshold();
    }
}
