#include <Systems/Animation/StateMachine/Condition/NotEqualCondition.hpp>
#include <cmath>

namespace CoreEngine
{
    bool NotEqualCondition::Evaluate(const AnimatorParameterValue& value) const
    {
        if (value.Type == AnimatorParameterSpec::Int) // No tolerance for an integer
        {
            return value.AsNumber() != GetThreshold();
        }
        return std::fabs(value.AsNumber() - GetThreshold()) > 1e-5f;
    }
}
