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

        std::string Name;
        Shared<AnimationClip> Clip;
        float Speed = 1.f;
        std::vector<AnimatorTransition> Transitions; // Checked in order
    };
}
