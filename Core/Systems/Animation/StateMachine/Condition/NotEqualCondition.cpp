#include <Systems/Animation/StateMachine/Condition/NotEqualCondition.hpp>
#include <cmath>

namespace CoreEngine
{
    bool NotEqualCondition::Evaluate(const AnimatorParameterValue& value) const
    {
        return std::fabs(value.AsNumber() - GetThreshold()) > 1e-5f;
    }
}
