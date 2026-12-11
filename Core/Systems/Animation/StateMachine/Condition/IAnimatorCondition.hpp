#pragma once
#include <pch.h>
#include <Systems/Animation/StateMachine/AnimatorParameter.hpp>
#include <Systems/Animation/StateMachine/Condition/AnimatorConditionSpec.hpp>
#include <string>

namespace CoreEngine
{
    // Strategy testing the value of one parameter for an AnimatorTransition; a transition fires when all its
    // conditions pass. The spec, parameter name and threshold are plain data (read by the Editor); the only hook
    // is Evaluate. Create conditions with AnimatorConditionFactory::Create.
    class CORE_API IAnimatorCondition
    {
    public:
        virtual ~IAnimatorCondition() = default;

        CORE_FORCE_INLINE AnimatorConditionSpec GetSpec() const { return mSpec; }
        CORE_FORCE_INLINE const std::string& GetParameter() const { return mParameter; }
        CORE_FORCE_INLINE void SetParameter(std::string parameter) { mParameter = std::move(parameter); }
        CORE_FORCE_INLINE float GetThreshold() const { return mThreshold; }
        CORE_FORCE_INLINE void SetThreshold(float threshold) { mThreshold = threshold; }

        // True when value (of the parameter) passes the test.
        virtual bool Evaluate(const AnimatorParameterValue& value) const = 0;

    protected:
        IAnimatorCondition(AnimatorConditionSpec spec, std::string parameter, float threshold)
            : mSpec(spec)
            , mParameter(std::move(parameter))
            , mThreshold(threshold)
        {
        }

    private:
        AnimatorConditionSpec mSpec;
        std::string mParameter;
        float mThreshold;
    };
}
