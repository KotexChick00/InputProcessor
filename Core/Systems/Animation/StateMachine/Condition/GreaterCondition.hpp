#pragma once
#include <Systems/Animation/StateMachine/Condition/IAnimatorCondition.hpp>

namespace CoreEngine
{
    // AnimatorConditionSpec::Greater: the Float/Int parameter is above the threshold.
    class CORE_API GreaterCondition : public IAnimatorCondition
    {
    public:
        GreaterCondition(std::string parameter, float threshold = 0.f)
            : IAnimatorCondition(AnimatorConditionSpec::Greater, std::move(parameter), threshold)
        {
        }

        bool Evaluate(const AnimatorParameterValue& value) const override;
    };
}
