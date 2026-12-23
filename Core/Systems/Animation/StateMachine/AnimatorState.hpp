#pragma once
#include <pch.h>
#include <Systems/Animation/AnimationClip.hpp>
#include <Systems/Animation/StateMachine/AnimatorTransition.hpp>
#include <string>
#include <vector>

namespace CoreEngine
{
    // A state of an AnimatorController: plays Clip (nothing when null) at Speed, and leaves through the first of
    // its Transitions that can fire. Add transitions with AnimatorController::AddTransition.
    struct CORE_API AnimatorState
    {
        AnimatorState() = default;
        AnimatorState(AnimatorState&&) = default;
        AnimatorState& operator=(AnimatorState&&) = default;

        // Identifies the state in its controller for as long as it exists (its index shifts when a state before it is
        // removed). Given by AnimatorController::AddState and never used again after the state is removed.
        size_t Id = 0;
        std::string Name;
        Shared<AnimationClip> Clip;
        float Speed = 1.f;
        std::vector<AnimatorTransition> Transitions; // Checked in order
    };
}
