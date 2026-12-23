#pragma once
#include <pch.h>
#include <Systems/Animation/StateMachine/Condition/IAnimatorCondition.hpp>
#include <vector>

namespace CoreEngine
{
    class AnimatorController;

    // An arrow of the state machine: from its state (or from Any State) to TargetState. It fires when all its
    // conditions pass and, with HasExitTime, once the source state has played up to ExitTime; the two clips are
    // then crossfaded over Duration seconds. A transition with neither conditions nor exit time never fires.
    class CORE_API AnimatorTransition
    {
    public:
        explicit AnimatorTransition(size_t targetState = 0)
            : TargetState(targetState)
        {
        }

        AnimatorTransition(AnimatorTransition&&) = default;
        AnimatorTransition& operator=(AnimatorTransition&&) = default;

        size_t TargetState;     // Index in AnimatorController::GetStates()
        size_t Id = 0;          // Unique in its controller, kept when other transitions are removed
        float Duration = 0.25f; // Crossfade length in seconds; 0 switches at once
        bool HasExitTime = false;
        float ExitTime = 1.f; // Normalized time of the source state (1 = end of its clip). Looping clips: a
                              // value below 1 is reached once per loop, from 1 up only once

        // --- Conditions (all must pass) ---
        IAnimatorCondition* AddCondition(AnimatorConditionSpec spec, std::string parameter, float threshold = 0.f);
        // Replaces condition index (e.g. with another spec); ignored when out of range.
        void SetCondition(size_t index, Unique<IAnimatorCondition> condition);
        void RemoveCondition(size_t index);
        CORE_FORCE_INLINE const std::vector<Unique<IAnimatorCondition>>& GetConditions() const { return mConditions; }

        CORE_FORCE_INLINE bool IsValid() const { return HasExitTime || !mConditions.empty(); }

        // True when the transition may fire this step. parameters are the animator's values, in the order of
        // controller.GetParameters(); the source state went from previousNormalizedTime to normalizedTime
        // (clip time / clip duration, growing past 1 while it loops).
        bool CanFire(const AnimatorController& controller, const std::vector<AnimatorParameterValue>& parameters, float previousNormalizedTime, float normalizedTime, bool looping) const;

    private:
        bool IsExitTimeReached(float previousNormalizedTime, float normalizedTime, bool looping) const;

    private:
        std::vector<Unique<IAnimatorCondition>> mConditions;
    };
}
