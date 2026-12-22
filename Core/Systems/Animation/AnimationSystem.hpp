#pragma once
#include <pch.h>
#include <ECS/ISystem.hpp>

namespace CoreEngine
{
    // Plays the enabled AnimatorComponents. Each fixed step advances their state machines (state time,
    // transitions, crossfades), so the logic is deterministic; each frame samples the clips at that time plus
    // Time::GetFixedRemainder() (what is left of the frame after the fixed steps), so the motion stays smooth. The
    // real time of the frame, given to OnUpdate, is not used: the fixed steps already played most of it.
    // Registered by the Application after the ScriptSystem (scripts set the parameters first) and before the
    // RendererSystem draws.
    class CORE_API AnimationSystem : public ECS::ISystem
    {
    public:
        AnimationSystem();

        void OnFixedUpdate(float fixedDeltaTime) override;
        void OnUpdate(float deltaTime) override;
    };
}
