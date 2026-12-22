#include <Systems/Animation/StateMachine/Condition/LessCondition.hpp>

namespace CoreEngine
{
    bool LessCondition::Evaluate(const AnimatorParameterValue& value) const
    {
        return value.AsNumber() < GetThreshold();
    }
}
