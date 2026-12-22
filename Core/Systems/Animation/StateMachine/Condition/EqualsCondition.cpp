#include <Systems/Animation/StateMachine/Condition/EqualsCondition.hpp>
#include <cmath>

namespace CoreEngine
{
    bool EqualsCondition::Evaluate(const AnimatorParameterValue& value) const
    {
        return std::fabs(value.AsNumber() - GetThreshold()) <= 1e-5f;
    }
}
