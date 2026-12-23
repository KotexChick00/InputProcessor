#pragma once
#include <Systems/Animation/StateMachine/Condition/IAnimatorCondition.hpp>

namespace CoreEngine
{
    // AnimatorConditionSpec::Equals: the Float/Int parameter equals the threshold (an Int exactly, a
    // Float within 1e-5).
    class CORE_API EqualsCondition : public IAnimatorCondition
    {
    public:
        EqualsCondition(std::string parameter, float threshold = 0.f)
            : IAnimatorCondition(AnimatorConditionSpec::Equals, std::move(parameter), threshold)
        {
        }

        bool Evaluate(const AnimatorParameterValue& value) const override;
    };
}
