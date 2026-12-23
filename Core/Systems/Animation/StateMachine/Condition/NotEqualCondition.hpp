#pragma once
#include <Systems/Animation/StateMachine/Condition/IAnimatorCondition.hpp>

namespace CoreEngine
{
    // AnimatorConditionSpec::NotEqual: the Float/Int parameter differs from the threshold (an Int at
    // all, a Float by more than 1e-5).
    class CORE_API NotEqualCondition : public IAnimatorCondition
    {
    public:
        NotEqualCondition(std::string parameter, float threshold = 0.f)
            : IAnimatorCondition(AnimatorConditionSpec::NotEqual, std::move(parameter), threshold)
        {
        }

        bool Evaluate(const AnimatorParameterValue& value) const override;
    };
}
