#include <Systems/Animation/StateMachine/Condition/EqualsCondition.hpp>
#include <cmath>

namespace CoreEngine
{
    bool EqualsCondition::Evaluate(const AnimatorParameterValue& value) const
    {
        if (value.Type == AnimatorParameterSpec::Int) // No tolerance for an integer
        {
            return value.AsNumber() == GetThreshold();
        }
        return std::fabs(value.AsNumber() - GetThreshold()) <= 1e-5f;
    }
}
