#include <Systems/Animation/StateMachine/Condition/AnimatorConditionFactory.hpp>
#include <Systems/Animation/StateMachine/Condition/GreaterCondition.hpp>
#include <Systems/Animation/StateMachine/Condition/LessCondition.hpp>
#include <Systems/Animation/StateMachine/Condition/EqualsCondition.hpp>
#include <Systems/Animation/StateMachine/Condition/NotEqualCondition.hpp>
#include <Systems/Animation/StateMachine/Condition/IfCondition.hpp>
#include <Systems/Animation/StateMachine/Condition/IfNotCondition.hpp>

namespace CoreEngine
{
    Unique<IAnimatorCondition> AnimatorConditionFactory::Create(AnimatorConditionSpec spec, std::string parameter, float threshold)
    {
        switch (spec)
        {
        case AnimatorConditionSpec::Greater:
            return std::make_unique<GreaterCondition>(std::move(parameter), threshold);
        case AnimatorConditionSpec::Less:
            return std::make_unique<LessCondition>(std::move(parameter), threshold);
        case AnimatorConditionSpec::Equals:
            return std::make_unique<EqualsCondition>(std::move(parameter), threshold);
        case AnimatorConditionSpec::NotEqual:
            return std::make_unique<NotEqualCondition>(std::move(parameter), threshold);
        case AnimatorConditionSpec::If:
            return std::make_unique<IfCondition>(std::move(parameter), threshold);
        case AnimatorConditionSpec::IfNot:
            return std::make_unique<IfNotCondition>(std::move(parameter), threshold);
        }
        return std::make_unique<IfCondition>(std::move(parameter), threshold);
    }
}
