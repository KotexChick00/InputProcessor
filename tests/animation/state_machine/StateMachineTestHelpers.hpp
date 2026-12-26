#pragma once
#include "../AnimationTestHelpers.hpp"

using namespace CoreEngine;

namespace StateMachineTestHelpers
{
inline void StepAnimatorSystem(AnimationSystem& system, int count)
{
    for (int i = 0; i < count; ++i)
    {
        system.OnFixedUpdate(0.02f);
    }
    system.OnUpdate(0.f);
}
}
