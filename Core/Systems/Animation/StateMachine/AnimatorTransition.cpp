#include <Systems/Animation/StateMachine/AnimatorTransition.hpp>
#include <Systems/Animation/StateMachine/AnimatorController.hpp>
#include <Systems/Animation/StateMachine/Condition/AnimatorConditionFactory.hpp>
#include <cmath>

namespace CoreEngine
{
    IAnimatorCondition* AnimatorTransition::AddCondition(AnimatorConditionSpec spec, std::string parameter, float threshold)
    {
        mConditions.push_back(AnimatorConditionFactory::Create(spec, std::move(parameter), threshold));
        return mConditions.back().get();
    }

    void AnimatorTransition::SetCondition(size_t index, Unique<IAnimatorCondition> condition)
    {
        if (index < mConditions.size() && condition != nullptr)
        {
            mConditions[index] = std::move(condition);
        }
    }

    void AnimatorTransition::RemoveCondition(size_t index)
    {
        if (index < mConditions.size())
        {
            mConditions.erase(mConditions.begin() + static_cast<std::ptrdiff_t>(index));
        }
    }

    bool AnimatorTransition::CanFire(const AnimatorController& controller, const std::vector<AnimatorParameterValue>& parameters, float previousNormalizedTime, float normalizedTime, bool looping) const
    {
        if (!IsValid())
        {
            return false;
        }
        if (HasExitTime && !IsExitTimeReached(previousNormalizedTime, normalizedTime, looping))
        {
            return false;
        }

        for (const Unique<IAnimatorCondition>& condition : mConditions)
        {
            const size_t index = controller.FindParameter(condition->GetParameter());
            if (index >= parameters.size() || !condition->Evaluate(parameters[index]))
            {
                return false;
            }
        }
        return true;
    }

    bool AnimatorTransition::IsExitTimeReached(float previousNormalizedTime, float normalizedTime, bool looping) const
    {
        if (!looping)
        {
            return normalizedTime >= ExitTime;
        }
        if (ExitTime >= 1.f)
        {
            return previousNormalizedTime < ExitTime && normalizedTime >= ExitTime;
        }
        // Once per loop: crossed k + ExitTime for some whole k during this step.
        return std::floor(normalizedTime - ExitTime) > std::floor(previousNormalizedTime - ExitTime);
    }
}
