#pragma once
#include <Systems/Animation/StateMachine/Condition/IAnimatorCondition.hpp>

namespace CoreEngine
{
    // AnimatorConditionSpec::Less: the Float/Int parameter is below the threshold.
    class CORE_API LessCondition : public IAnimatorCondition
    {
    public:
        LessCondition(std::string parameter, float threshold = 0.f)
            : IAnimatorCondition(AnimatorConditionSpec::Less, std::move(parameter), threshold)
        {
        }

        bool Evaluate(const AnimatorParameterValue& value) const override;
    };
}
