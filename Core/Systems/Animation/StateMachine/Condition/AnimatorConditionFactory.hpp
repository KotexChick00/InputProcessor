#pragma once
#include <Systems/Animation/StateMachine/Condition/IAnimatorCondition.hpp>

namespace CoreEngine
{
    // Creates the IAnimatorCondition strategy of a spec. A new kind of condition is a new class plus a case here.
    class CORE_API AnimatorConditionFactory
    {
    public:
        static Unique<IAnimatorCondition> Create(AnimatorConditionSpec spec, std::string parameter, float threshold = 0.f);
    };
}
