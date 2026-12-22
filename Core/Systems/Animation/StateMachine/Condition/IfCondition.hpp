#pragma once
#include <Systems/Animation/StateMachine/Condition/IAnimatorCondition.hpp>

namespace CoreEngine
{
    // AnimatorConditionSpec::If: the Bool/Trigger parameter is true (the threshold is unused).
    class CORE_API IfCondition : public IAnimatorCondition
    {
    public:
        IfCondition(std::string parameter, float threshold = 0.f)
            : IAnimatorCondition(AnimatorConditionSpec::If, std::move(parameter), threshold)
        {
        }

        bool Evaluate(const AnimatorParameterValue& value) const override;
    };
}
