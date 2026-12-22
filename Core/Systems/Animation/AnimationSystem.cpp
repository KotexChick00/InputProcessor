#include <Systems/Animation/AnimationSystem.hpp>
#include <Systems/Animation/AnimatorComponent.hpp>
#include <ECS/ComponentManager.hpp>
#include <Time/Time.hpp>

namespace CoreEngine
{
    AnimationSystem::AnimationSystem()
        : ISystem(ECS::ESystemPriority::Medium)
    {
    }

    void AnimationSystem::OnFixedUpdate(float fixedDeltaTime)
    {
        for (AnimatorComponent& animator : ECS::ComponentManager::GetInstance().GetEnabledComponents<AnimatorComponent>())
        {
            animator.FixedStep(fixedDeltaTime);
        }
    }

    void AnimationSystem::OnUpdate(float)
    {
        // The fixed steps already played the rest of the frame: only what is left after them is missing.
        const float remainder = Time::GetInstance()->GetFixedRemainder();
        for (AnimatorComponent& animator : ECS::ComponentManager::GetInstance().GetEnabledComponents<AnimatorComponent>())
        {
            animator.SampleFrame(remainder);
        }
    }
}
