#include <Systems/Animation/StateMachine/Condition/IfNotCondition.hpp>

namespace CoreEngine
{
    bool IfNotCondition::Evaluate(const AnimatorParameterValue& value) const
    {
        return value.AsNumber() == 0.f;
    }
}
